#pragma once
#include "baseline/core/snapshot.hpp"
#include "baseline/diagnostics/inspection.hpp"

namespace baseline::diagnostics {
// Explicit diagnostic convention: row-vector world * view * projection,
// rigid affine view, perspective looking down camera -Z, depth 0..1.
struct CameraPair {
    std::array<double,16> view{},projection{};
    Vec3 origin{},forward{};
};
inline CameraPair camera_pair(const Inspection& sample) {
    if(sample.candidate.type!=ValueType::CameraPairF32||!sample.read_ok||!sample.value_ok||sample.bytes.size()!=128)
        throw std::invalid_argument("A complete 128-byte view/projection sample is required");
    CameraPair c;
    for(unsigned i=0;i<32;++i){float v;std::memcpy(&v,sample.bytes.data()+i*4,4);
        if(!std::isfinite(v))throw std::invalid_argument("Non-finite camera matrix");
        (i<16?c.view[i]:c.projection[i-16])=v;
    }
    const auto& v=c.view;const auto& p=c.projection;
    if(std::abs(v[3])+std::abs(v[7])+std::abs(v[11])+std::abs(v[15]-1)>.001)
        throw std::invalid_argument("View does not match the selected affine convention");
    for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j){double dot=0;
        for(unsigned k=0;k<3;++k)dot+=v[i*4+k]*v[j*4+k];
        if(std::abs(dot-(i==j?1.:0.))>.01)throw std::invalid_argument("View rotation is not orthonormal");
    }
    const double det=v[0]*(v[5]*v[10]-v[6]*v[9])-v[1]*(v[4]*v[10]-v[6]*v[8])+v[2]*(v[4]*v[9]-v[5]*v[8]);
    if(std::abs(det-1)>.01)throw std::invalid_argument("View rotation handedness mismatch");
    if(p[0]<=0||p[5]<=0||std::abs(p[11]+1)>.001||std::abs(p[15])>.001||p[14]>=0||p[10]>=0||
       std::abs(p[1])+std::abs(p[2])+std::abs(p[3])+std::abs(p[4])+std::abs(p[6])+std::abs(p[7])+std::abs(p[12])+std::abs(p[13])>.001)
        throw std::invalid_argument("Projection does not match the selected perspective convention");
    c.origin={-(v[12]*v[0]+v[13]*v[1]+v[14]*v[2]),-(v[12]*v[4]+v[13]*v[5]+v[14]*v[6]),-(v[12]*v[8]+v[13]*v[9]+v[14]*v[10])};
    c.forward={-v[2],-v[6],-v[10]};return c;
}
inline std::optional<Point> project_anchor(const CameraPair& c,Vec3 world,double width,double height){
    if(!finite(world)||!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0)return {};
    const double input[4]={world.x,world.y,world.z,1};double eye[4]{},clip[4]{};
    for(unsigned j=0;j<4;++j)for(unsigned k=0;k<4;++k)eye[j]+=input[k]*c.view[k*4+j];
    for(unsigned j=0;j<4;++j)for(unsigned k=0;k<4;++k)clip[j]+=eye[k]*c.projection[k*4+j];
    for(double n:clip)if(!std::isfinite(n))return {};
    if(clip[3]<=1e-5)return {};
    const double x=clip[0]/clip[3],y=clip[1]/clip[3],z=clip[2]/clip[3];
    if(std::abs(x)>1||std::abs(y)>1||z<0||z>1)return {};
    return Point{(x+1)*width*.5,(1-y)*height*.5};
}
inline Vec3 ray_anchor(const CameraPair& c,double distance){
    if(!std::isfinite(distance)||distance<=0||distance>1000000)throw std::invalid_argument("Choose a positive marker distance up to 1000000 game units");
    // Account for any off-axis projection shift: the center ray is not always -Z.
    const Vec3 eye{c.projection[8]/c.projection[0]*distance,c.projection[9]/c.projection[5]*distance,-distance};
    return {c.origin.x+eye.x*c.view[0]+eye.y*c.view[1]+eye.z*c.view[2],
            c.origin.y+eye.x*c.view[4]+eye.y*c.view[5]+eye.z*c.view[6],
            c.origin.z+eye.x*c.view[8]+eye.y*c.view[9]+eye.z*c.view[10]};
}
inline bool camera_fresh(const Inspection& s,std::chrono::steady_clock::time_point now){
    return s.read_ok&&s.value_ok&&now>=s.sampled_at&&now-s.sampled_at<std::chrono::milliseconds(250);
}
}
