#pragma once
#include "baseline/core/snapshot.hpp"

namespace baseline {
// Explicit camera convention used by the live adapter and camera diagnostic:
// row-vector world * view * projection, rigid affine view with rotation
// determinant +1, perspective looking down camera -Z, clip depth 0..1.
// Both matrices are kept in memory order (row-major).
struct CameraMatrices {
    std::array<double,16> view{},projection{};
    Vec3 origin{},forward{};
};
inline CameraMatrices decode_camera_matrices(const std::uint8_t* bytes,std::size_t size) {
    if(!bytes||size!=128) throw std::invalid_argument("A complete 128-byte view/projection sample is required");
    CameraMatrices c;
    for(unsigned i=0;i<32;++i) {
        float v; std::memcpy(&v,bytes+i*4,4);
        if(!std::isfinite(v)) throw std::invalid_argument("Non-finite camera matrix");
        (i<16?c.view[i]:c.projection[i-16])=v;
    }
    const auto& v=c.view; const auto& p=c.projection;
    if(std::abs(v[3])+std::abs(v[7])+std::abs(v[11])+std::abs(v[15]-1)>.001)
        throw std::invalid_argument("View does not match the selected affine convention");
    for(unsigned i=0;i<3;++i) for(unsigned j=0;j<3;++j) {
        double dot=0;
        for(unsigned k=0;k<3;++k) dot+=v[i*4+k]*v[j*4+k];
        if(std::abs(dot-(i==j?1.:0.))>.01) throw std::invalid_argument("View rotation is not orthonormal");
    }
    const double det=v[0]*(v[5]*v[10]-v[6]*v[9])-v[1]*(v[4]*v[10]-v[6]*v[8])+v[2]*(v[4]*v[9]-v[5]*v[8]);
    if(std::abs(det-1)>.01) throw std::invalid_argument("View rotation handedness mismatch");
    if(p[0]<=0||p[5]<=0||std::abs(p[11]+1)>.001||std::abs(p[15])>.001||p[14]>=0||p[10]>=0||
       std::abs(p[1])+std::abs(p[2])+std::abs(p[3])+std::abs(p[4])+std::abs(p[6])+std::abs(p[7])+std::abs(p[12])+std::abs(p[13])>.001)
        throw std::invalid_argument("Projection does not match the selected perspective convention");
    c.origin={-(v[12]*v[0]+v[13]*v[1]+v[14]*v[2]),-(v[12]*v[4]+v[13]*v[5]+v[14]*v[6]),-(v[12]*v[8]+v[13]*v[9]+v[14]*v[10])};
    c.forward={-v[2],-v[6],-v[10]};
    return c;
}
// Convert the row-vector view/projection pair into Snapshot::view_projection,
// whose project() uses the column-vector convention clip = M * [x,y,z,1].
// Algebraically M = transpose(view * projection) in row-major memory order.
inline Matrix column_view_projection(const CameraMatrices& c) {
    Matrix m;
    for(unsigned i=0;i<4;++i) for(unsigned j=0;j<4;++j) {
        double sum=0;
        for(unsigned k=0;k<4;++k) sum+=c.view[j*4+k]*c.projection[k*4+i];
        m.m[i*4+j]=static_cast<float>(sum);
    }
    return m;
}
}
