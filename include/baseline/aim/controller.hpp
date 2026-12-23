#pragma once
// Pure virtual controller: no OS input, memory backend or device dependency.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <tuple>
#include <vector>

namespace baseline::aim {
constexpr double pi=3.14159265358979323846;
inline double rad(double degrees){return degrees*pi/180.0;}
inline double deg(double radians){return radians*180.0/pi;}
inline double wrap(double degrees){return std::remainder(degrees,360.0);}
struct Vec3 {double x{},y{},z{};}; // +X right, +Y up, +Z forward
inline bool finite(Vec3 v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
enum class Bone {Head,Chest,Pelvis,Neck,RightShoulder,LeftShoulder,Closest};
inline constexpr unsigned bone_count=6;
inline const char* bone_name(Bone b){constexpr const char* names[]={"Head","Chest","Pelvis","Neck","Right shoulder","Left shoulder","Closest"};auto i=static_cast<unsigned>(b);return i<7?names[i]:"Invalid";}
enum class Priority {Crosshair,Distance};
struct Config {
    bool enabled=false,lock_target=true,require_visible=true,skip_friendly=true,invert_y=false;
    Bone bone=Bone::Head;
    Priority priority=Priority::Crosshair;
    double acquire_deg=12,release_deg=18,deadzone_deg=.04,max_distance=200,stale_ms=250;
    double half_life_ms=90,half_life_y_ms=90,strength=1,max_speed_deg_s=120,max_speed_y_deg_s=120,max_accel_deg_s2=1500;
    int dpi=800,max_counts=128;
    double hip_cm360=40,ads_cm360=60,vertical_ratio=1;
    // Target motion prediction: extrapolate each bone by its estimated velocity for predict_ms
    // (plus snapshot age).  predict_smoothing 0..1 filters the velocity estimate (10..110 ms).
    bool predict=true;
    double predict_ms=40,predict_smoothing=0.5;
    // ref aimbot parity (defaults preserve the original controller behaviour):
    //   ignore_downed = ref aimbot_ignore_downed; reaction_ms = ref aimbot_reaction_delay (85 ms
    //   when reaction is enabled; 0 disables); switch_delay_ms = ref aimbot_switch_delay (389 ms;
    //   0 disables); ignore_fast + max_target_speed = ref aimbot_ignore_fast / aimbot_max_target_speed
    //   (13.9645 m/s; Target::speed is filled by the scene adapter when a velocity is known).
    bool ignore_downed=false,ignore_fast=false;
    double reaction_ms=0,switch_delay_ms=0,max_target_speed=14;
    auto values()const{return std::tie(enabled,lock_target,require_visible,skip_friendly,invert_y,bone,priority,acquire_deg,release_deg,deadzone_deg,max_distance,stale_ms,half_life_ms,half_life_y_ms,strength,max_speed_deg_s,max_speed_y_deg_s,max_accel_deg_s2,dpi,max_counts,hip_cm360,ads_cm360,vertical_ratio,predict,predict_ms,predict_smoothing,ignore_downed,ignore_fast,reaction_ms,switch_delay_ms,max_target_speed);}
    bool operator==(const Config& b)const{return values()==b.values();}
};
inline void validate(const Config& c){
    auto in=[](double v,double lo,double hi){return std::isfinite(v)&&v>=lo&&v<=hi;};
    if(static_cast<int>(c.bone)<0||static_cast<int>(c.bone)>6||static_cast<int>(c.priority)<0||static_cast<int>(c.priority)>1||
       !in(c.acquire_deg,.1,45)||!in(c.release_deg,c.acquire_deg,60)||!in(c.deadzone_deg,0,c.acquire_deg)||
       !in(c.max_distance,1,10000)||!in(c.stale_ms,1,5000)||!in(c.half_life_ms,0,2000)||!in(c.half_life_y_ms,0,2000)||!in(c.strength,0,1)||
       !in(c.max_speed_deg_s,.1,2000)||!in(c.max_speed_y_deg_s,.1,2000)||!in(c.max_accel_deg_s2,1,50000)||c.dpi<50||c.dpi>64000||c.max_counts<1||c.max_counts>32767||
       !in(c.hip_cm360,1,1000)||!in(c.ads_cm360,1,1000)||!in(c.vertical_ratio,.1,10)||!in(c.predict_ms,0,250)||!in(c.predict_smoothing,0,1)||
       !in(c.reaction_ms,0,2000)||!in(c.switch_delay_ms,0,5000)||!in(c.max_target_speed,0,200))throw std::invalid_argument("Virtual aim setting outside supported range");
}
struct Calibration {double yaw_per_count{},pitch_per_count{};};
inline Calibration calibration(const Config& c,bool ads){
    validate(c);const double yaw=360.0/((ads?c.ads_cm360:c.hip_cm360)*c.dpi/2.54);
    return {yaw,yaw*c.vertical_ratio};
}
struct Camera {Vec3 eye{0,1.6,0};double yaw{},pitch{},horizontal_fov=90,width=2560,height=1440;};
inline bool valid(const Camera& c){return finite(c.eye)&&std::isfinite(c.yaw)&&std::abs(c.yaw)<1e9&&std::isfinite(c.pitch)&&std::abs(c.pitch)<=89&&std::isfinite(c.horizontal_fov)&&c.horizontal_fov>=10&&c.horizontal_fov<=150&&std::isfinite(c.width)&&c.width>=1&&c.width<=16384&&std::isfinite(c.height)&&c.height>=1&&c.height<=16384;}
struct Target {std::uint64_t id{};std::array<std::optional<Vec3>,bone_count> bones;bool alive=true,visible=true,friendly=false,downed=false;double speed=0;
    // Optional world-space bone positions (same bone indices as `bones`, which are camera-space).
    // The live scene adapter fills these so motion prediction measures target velocity in the
    // world instead of the rotating camera frame.
    std::array<std::optional<Vec3>,bone_count> world;};
struct Scene {Camera camera;std::vector<Target> targets;std::uint64_t generation=1;double age_ms{};
    // World -> camera-space linear map for displacement vectors (filled by the live adapter):
    //   dcam = { w2c[0] . dw, w2c[1] . dw, w2c[2] . dw }  (matches the bone to_cam projection).
    bool world_basis=false;std::array<std::array<double,3>,3> w2c{};};
struct Measurement {double yaw_error{},pitch_error{},angle{},distance{},x{},y{};};
inline std::optional<Measurement> measure(const Camera& c,Vec3 point){
    if(!valid(c)||!finite(point))return {};
    Vec3 d{point.x-c.eye.x,point.y-c.eye.y,point.z-c.eye.z};
    double distance=std::hypot(d.x,d.y,d.z);if(!std::isfinite(distance)||distance<1e-8)return {};
    double sy=std::sin(rad(c.yaw)),cy=std::cos(rad(c.yaw)),sp=std::sin(rad(c.pitch)),cp=std::cos(rad(c.pitch));
    double right=cy*d.x-sy*d.z,up=-sp*sy*d.x+cp*d.y-sp*cy*d.z,forward=cp*sy*d.x+sp*d.y+cp*cy*d.z;
    if(!std::isfinite(forward)||forward<=1e-8)return {};
    double focal=c.width/(2*std::tan(rad(c.horizontal_fov)/2));
    Measurement m{wrap(deg(std::atan2(d.x,d.z))-c.yaw),deg(std::atan2(d.y,std::hypot(d.x,d.z)))-c.pitch,
        deg(std::acos(std::clamp(forward/distance,-1.0,1.0))),distance,c.width*.5+focal*right/forward,c.height*.5-focal*up/forward};
    if(!std::isfinite(m.x)||!std::isfinite(m.y)||m.x<0||m.x>c.width||m.y<0||m.y>c.height)return {};
    return m;
}
inline double ring_radius(const Camera& c,double angle){return c.width/(2*std::tan(rad(c.horizontal_fov)/2))*std::tan(rad(angle));}
enum class Status {Disabled,Inactive,Unfocused,Stale,Invalid,NoTarget,Tracking,Deadzone,ZeroStrength};
inline const char* status_name(Status s){switch(s){case Status::Disabled:return "disabled";case Status::Inactive:return "activation released";case Status::Unfocused:return "focus lost";case Status::Stale:return "stale scene";case Status::Invalid:return "invalid input/settings";case Status::NoTarget:return "no eligible selected bone";case Status::Tracking:return "tracking (virtual)";case Status::Deadzone:return "within dead zone";case Status::ZeroStrength:return "zero strength";}return "invalid";}
struct Output {int dx{},dy{};std::uint64_t target{};Bone bone=Bone::Head;Status status=Status::Disabled;Measurement error;Calibration scale;};
class Controller {
    std::uint64_t locked_{},generation_{};
    double vx_{},vy_{},residual_x_{},residual_y_{};
    bool ads_{};
    double clock_{},locked_at_{},last_switch_{}; // ref reaction / switch delay timing
    Bone previous_bone_=Bone::Head;
    std::optional<Config> config_;
    void clear_motion(){vx_=vy_=residual_x_=residual_y_=0;}
    static void limit(double& x,double& y,double maximum){double n=std::hypot(x,y);if(n>maximum){x*=maximum/n;y*=maximum/n;}}
    static int quantize(double intent,double error_counts,double& residual,int maximum){
        if(intent*residual<0)residual=0;
        double total=intent+residual;
        double bound=std::min(static_cast<double>(maximum),std::floor(std::abs(error_counts)+1e-9));
        double integral=std::trunc(total);residual=bound>=1?total-integral:0;
        // Drop saturated whole counts: never queue a movement backlog.
        return static_cast<int>(std::clamp(integral,-bound,bound));
    }
public:
    void reset(){locked_=0;clear_motion();config_.reset();generation_=0;clock_=locked_at_=last_switch_=0;}
    Output step(const Scene& scene,const Config& cfg,double dt,bool active,bool focused,bool ads){
        Output out;out.bone=cfg.bone;
        auto stop=[&](Status status){locked_=0;clear_motion();out.status=status;return out;};
        try{validate(cfg);}catch(const std::exception&){reset();return stop(Status::Invalid);}
        if(!config_||!(*config_==cfg)||generation_!=scene.generation||ads_!=ads){locked_=0;clear_motion();clock_=locked_at_=last_switch_=0;}
        config_=cfg;generation_=scene.generation;ads_=ads;out.scale=calibration(cfg,ads);
        if(!cfg.enabled)return stop(Status::Disabled);
        if(!focused)return stop(Status::Unfocused);
        if(!active)return stop(Status::Inactive);
        if(!valid(scene.camera)||!std::isfinite(dt)||dt<=0||dt>.05||!std::isfinite(scene.age_ms)||scene.age_ms<0||scene.targets.size()>256)return stop(Status::Invalid);
        if(scene.age_ms>cfg.stale_ms)return stop(Status::Stale);
        clock_+=dt;
        struct Choice {std::uint64_t id;Measurement m;Bone bone;};
        std::optional<Choice> best,retained;std::array<std::uint64_t,256> seen{};std::size_t count=0;
        for(const auto& target:scene.targets){
            if(target.id==0||std::find(seen.begin(),seen.begin()+static_cast<std::ptrdiff_t>(count),target.id)!=seen.begin()+static_cast<std::ptrdiff_t>(count))return stop(Status::Invalid);
            seen[count++]=target.id;
            if(!target.alive||(cfg.require_visible&&!target.visible)||(cfg.skip_friendly&&target.friendly))continue;
            if(cfg.ignore_downed&&target.downed)continue;
            if(cfg.ignore_fast&&target.speed>cfg.max_target_speed)continue;
            std::optional<Measurement> m;Bone selected=cfg.bone;
            for(unsigned index=0;index<bone_count;++index){
                if(cfg.bone!=Bone::Closest&&index!=static_cast<unsigned>(cfg.bone))continue;
                if(!target.bones[index])continue;
                auto candidate=measure(scene.camera,*target.bones[index]);
                if(candidate&&candidate->distance<=cfg.max_distance&&(!m||candidate->angle<m->angle)){m=candidate;selected=static_cast<Bone>(index);}
            }
            if(!m)continue;
            if(cfg.lock_target&&target.id==locked_&&m->angle<=cfg.release_deg)retained=Choice{target.id,*m,selected};
            if(m->angle>cfg.acquire_deg)continue;
            double score=cfg.priority==Priority::Crosshair?m->angle:m->distance;
            double old=best?(cfg.priority==Priority::Crosshair?best->m.angle:best->m.distance):0;
            if(!best||score<old||(score==old&&target.id<best->id))best=Choice{target.id,*m,selected};
        }
        // ref switch_delay: with switch_delay_ms > 0 a better target is only switched to after the
        // delay elapsed since the last lock/switch; before that the retained target is kept.
        // switch_delay_ms == 0 keeps the original hysteresis (retained wins while inside release).
        std::optional<Choice> choice;
        if(cfg.switch_delay_ms>0&&retained&&best&&best->id!=retained->id)
            choice=((clock_-last_switch_)*1000.0>=cfg.switch_delay_ms)?best:retained;
        else
            choice=retained?retained:best;
        if(!choice)return stop(Status::NoTarget);
        if(locked_!=choice->id){locked_at_=clock_;last_switch_=clock_;}
        if(locked_!=choice->id||previous_bone_!=choice->bone)clear_motion();
        previous_bone_=choice->bone;out.bone=choice->bone;
        locked_=choice->id;out.target=locked_;out.error=choice->m;
        if(cfg.strength==0){clear_motion();out.status=Status::ZeroStrength;return out;}
        // ref reaction delay: hold fire for reaction_ms after acquiring a new target.
        if(cfg.reaction_ms>0&&(clock_-locked_at_)*1000.0<cfg.reaction_ms){clear_motion();out.status=Status::Tracking;return out;}
        if(out.error.angle<=cfg.deadzone_deg){clear_motion();out.status=Status::Deadzone;return out;}
        double ex=out.error.yaw_error,ey=out.error.pitch_error;
        auto alpha=[&](double half_life){return half_life==0?1:-std::expm1(-std::log(2.0)*dt/(half_life/1000.0));};
        double desired_x=std::clamp(ex*alpha(cfg.half_life_ms)*cfg.strength/dt,-cfg.max_speed_deg_s,cfg.max_speed_deg_s);
        double desired_y=std::clamp(ey*alpha(cfg.half_life_y_ms)*cfg.strength/dt,-cfg.max_speed_y_deg_s,cfg.max_speed_y_deg_s);
        double braking=std::sqrt(2*cfg.max_accel_deg_s2*std::max(0.0,std::hypot(ex,ey)-cfg.deadzone_deg));
        limit(desired_x,desired_y,braking);
        double change_x=desired_x-vx_,change_y=desired_y-vy_;limit(change_x,change_y,cfg.max_accel_deg_s2*dt);vx_+=change_x;vy_+=change_y;
        auto toward=[](double step,double error){return step*error<=0?0:std::copysign(std::min(std::abs(step),std::abs(error)),error);};
        double sx=toward(vx_*dt,ex),sy=toward(vy_*dt,ey);vx_=sx/dt;vy_=sy/dt;
        double sign=cfg.invert_y?1.0:-1.0;
        out.dx=quantize(sx/out.scale.yaw_per_count,ex/out.scale.yaw_per_count,residual_x_,cfg.max_counts);
        out.dy=quantize(sign*sy/out.scale.pitch_per_count,sign*ey/out.scale.pitch_per_count,residual_y_,cfg.max_counts);
        out.status=Status::Tracking;return out;
    }
};
}
