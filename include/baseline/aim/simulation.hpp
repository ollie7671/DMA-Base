#pragma once
#include "baseline/aim/controller.hpp"
namespace baseline::aim {
// Deliberately owns its own fixtures and camera. No external snapshot/device input.
class Simulation {
    Controller controller_;
    double time_{},accumulator_{};
public:
    Camera camera;
    Output output;
    bool moving=true,occluded=false,missing_bone=false,stale=false;
    std::uint64_t generation=1,ticks{};
    int frame_dx{},frame_dy{},frame_ticks{};
    double dropped_ms{};
    Scene scene(const Config& cfg)const{
        Scene s;s.camera=camera;s.generation=generation;s.age_ms=stale?cfg.stale_ms+1:0;
        const double motion=moving?std::sin(time_*.7)*3:0;
        const std::array<Vec3,4> roots={Vec3{3+motion,0,30},Vec3{-5-motion*.5,0,42},Vec3{1,0,22},Vec3{12+motion,0,38}};
        for(std::size_t i=0;i<roots.size();++i){
            Target t;t.id=i+1;t.friendly=i==2;t.visible=!(occluded&&i==0);
            for(unsigned b=0;b<bone_count;++b)t.bones[b]=Vec3{roots[i].x+(b==4?.3:b==5?-.3:0),roots[i].y+std::array<double,6>{1.8,1.2,.8,1.55,1.45,1.45}[b],roots[i].z};
            if(missing_bone){if(cfg.bone==Bone::Closest)for(auto& bone:t.bones)bone.reset();else t.bones[static_cast<unsigned>(cfg.bone)].reset();}
            s.targets.push_back(t);
        }return s;
    }
    void suspend(){controller_.reset();accumulator_=0;frame_dx=frame_dy=frame_ticks=0;output={};output.status=Status::Inactive;}
    void reset(){suspend();camera.yaw=camera.pitch=0;time_=0;ticks=0;dropped_ms=0;++generation;}
    void tick(const Config& cfg,bool active,bool focused,bool ads){
        output=controller_.step(scene(cfg),cfg,.001,active,focused,ads);
        camera.yaw=wrap(camera.yaw+output.dx*output.scale.yaw_per_count);
        camera.pitch=std::clamp(camera.pitch-output.dy*output.scale.pitch_per_count*(cfg.invert_y?-1:1),-89.0,89.0);
        frame_dx+=output.dx;frame_dy+=output.dy;++frame_ticks;++ticks;time_+=.001;
    }
    void advance(double ms,const Config& cfg,bool active,bool focused,bool ads){
        frame_dx=frame_dy=frame_ticks=0;
        if(!std::isfinite(ms)||ms<0){suspend();return;}
        if(!focused){suspend();output.status=Status::Unfocused;return;}
        const double admitted=std::min(ms,50.0);dropped_ms+=ms-admitted;accumulator_+=admitted;
        while(accumulator_>=1&&frame_ticks<50){tick(cfg,active,focused,ads);accumulator_-=1;}
    }
};
}
