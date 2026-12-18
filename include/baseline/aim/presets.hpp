#pragma once
#include "baseline/aim/controller.hpp"
#include "baseline/diagnostics/files.hpp"
namespace baseline::aim {
using Json=nlohmann::json;
struct LabConfig {
    Config aim;
    int activation=0,key=0; // hold/toggle/always; Space/Shift/Alt/V
    double hip_fov=90,ads_fov=55;
    bool snaplines=true,fov_circle=true;
    // Aim at the live snapshot's 14-joint skeleton entity instead of the synthetic fixture scene.
    bool live_aim=false;
    // ABCurves movement shaping (customizable per preset): 0 = raw linear move.
    bool abc_enabled=false;
    double abc_curve=1.0;      // path curvature 0..1 (ABCurves arc amount)
    double abc_smoothing=0.35; // speed profile smoothing 0..1
    double abc_strength=1.0;   // overall movement scale 0.05..3
    double abc_jitter=0.0;     // micro variation 0..1
};
inline void validate(const LabConfig& c){validate(c.aim);if(c.activation<0||c.activation>2||c.key<0||c.key>3||!std::isfinite(c.hip_fov)||c.hip_fov<30||c.hip_fov>140||!std::isfinite(c.ads_fov)||c.ads_fov<10||c.ads_fov>140)throw std::invalid_argument("Invalid lab setting");if(!std::isfinite(c.abc_curve)||c.abc_curve<0||c.abc_curve>1||!std::isfinite(c.abc_smoothing)||c.abc_smoothing<0||c.abc_smoothing>1||!std::isfinite(c.abc_strength)||c.abc_strength<0.05||c.abc_strength>3||!std::isfinite(c.abc_jitter)||c.abc_jitter<0||c.abc_jitter>1)throw std::invalid_argument("Invalid ABCurves setting");}
inline Json encode(const LabConfig& l){
    validate(l);const auto& c=l.aim;
    return {{"format","gojiware-virtual-aim"},{"version",1},{"activation",l.activation},{"key",l.key},{"hip_fov",l.hip_fov},{"ads_fov",l.ads_fov},
      {"snaplines",l.snaplines},{"fov_circle",l.fov_circle},{"half_life_y_ms",c.half_life_y_ms},{"max_speed_y_deg_s",c.max_speed_y_deg_s},
      {"enabled",c.enabled},{"lock",c.lock_target},{"visible",c.require_visible},{"skip_friendly",c.skip_friendly},{"invert_y",c.invert_y},
      {"bone",static_cast<int>(c.bone)},{"priority",static_cast<int>(c.priority)},
      {"acquire_deg",c.acquire_deg},{"release_deg",c.release_deg},{"deadzone_deg",c.deadzone_deg},{"max_distance",c.max_distance},{"stale_ms",c.stale_ms},
      {"half_life_ms",c.half_life_ms},{"strength",c.strength},{"max_speed_deg_s",c.max_speed_deg_s},{"max_accel_deg_s2",c.max_accel_deg_s2},
      {"dpi",c.dpi},{"max_counts",c.max_counts},{"hip_cm360",c.hip_cm360},{"ads_cm360",c.ads_cm360},{"vertical_ratio",c.vertical_ratio},
      {"live_aim",l.live_aim},{"abc_enabled",l.abc_enabled},{"abc_curve",l.abc_curve},{"abc_smoothing",l.abc_smoothing},{"abc_strength",l.abc_strength},{"abc_jitter",l.abc_jitter}};
}
inline LabConfig decode(const Json& j){
    diagnostics::schema(j,"gojiware-virtual-aim");LabConfig l;auto& c=l.aim;
    auto integer=[&](const char* name){const auto& v=j.at(name);if(!v.is_number_integer()||v.get<double>()<0||v.get<double>()>64000)throw std::invalid_argument("Invalid integer setting");return v.get<int>();};
    auto number=[&](const char* name){const auto& v=j.at(name);if(!v.is_number())throw std::invalid_argument("Expected numeric setting");return v.get<double>();};
    l.activation=integer("activation");l.key=integer("key");l.hip_fov=number("hip_fov");l.ads_fov=number("ads_fov");
    l.snaplines=j.value("snaplines",true);l.fov_circle=j.value("fov_circle",true);
    c.half_life_y_ms=j.contains("half_life_y_ms")?number("half_life_y_ms"):number("half_life_ms");c.max_speed_y_deg_s=j.contains("max_speed_y_deg_s")?number("max_speed_y_deg_s"):number("max_speed_deg_s");
    c.enabled=j.at("enabled").get<bool>();c.lock_target=j.at("lock").get<bool>();c.require_visible=j.at("visible").get<bool>();c.skip_friendly=j.at("skip_friendly").get<bool>();c.invert_y=j.at("invert_y").get<bool>();
    c.bone=static_cast<Bone>(integer("bone"));c.priority=static_cast<Priority>(integer("priority"));
    c.acquire_deg=number("acquire_deg");c.release_deg=number("release_deg");c.deadzone_deg=number("deadzone_deg");c.max_distance=number("max_distance");c.stale_ms=number("stale_ms");
    c.half_life_ms=number("half_life_ms");c.strength=number("strength");c.max_speed_deg_s=number("max_speed_deg_s");c.max_accel_deg_s2=number("max_accel_deg_s2");
    c.dpi=integer("dpi");c.max_counts=integer("max_counts");c.hip_cm360=number("hip_cm360");c.ads_cm360=number("ads_cm360");c.vertical_ratio=number("vertical_ratio");
    l.live_aim=j.value("live_aim",false);l.abc_enabled=j.value("abc_enabled",false);l.abc_curve=j.value("abc_curve",1.0);l.abc_smoothing=j.value("abc_smoothing",0.35);l.abc_strength=j.value("abc_strength",1.0);l.abc_jitter=j.value("abc_jitter",0.0);validate(l);return l;
}
}
