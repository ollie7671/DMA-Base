#pragma once
#include "baseline/aim/controller.hpp"
#include "baseline/aim/trigger.hpp"
#include "baseline/diagnostics/files.hpp"
#include <cstdio>
namespace baseline::aim {
using Json=nlohmann::json;
// Key codes are Windows virtual-key codes (VK_*): the activation key can be any real key (or mouse
// button) captured in the UI. Older presets stored 0..3 (Space/Left Shift/Left Alt/V); those are
// mapped to their VK codes on decode.
inline constexpr int vk_lbutton=0x01, vk_rbutton=0x02, vk_mbutton=0x04, vk_xbutton1=0x05, vk_xbutton2=0x06;
inline constexpr int vk_space=0x20, vk_lshift=0xA0, vk_lalt=0xA4, vk_v=0x56;
inline bool valid_keycode(int vk){return vk>=1&&vk<=254;}
inline int legacy_key_to_vk(int k){switch(k){case 0:return vk_space;case 1:return vk_lshift;case 2:return vk_lalt;case 3:return vk_v;}return k;}
inline const char* vk_name(int vk){
    static thread_local char buf[16];
    if(vk>='A'&&vk<='Z'){buf[0]=char(vk);buf[1]=0;return buf;}
    if(vk>='0'&&vk<='9'){buf[0]=char(vk);buf[1]=0;return buf;}
    if(vk>=0x70&&vk<=0x87){std::snprintf(buf,sizeof buf,"F%d",vk-0x70+1);return buf;}
    if(vk>=0x60&&vk<=0x69){std::snprintf(buf,sizeof buf,"Num %d",vk-0x60);return buf;}
    switch(vk){
    case 0x01:return "Mouse 1";case 0x02:return "Mouse 2";case 0x04:return "Mouse 3";case 0x05:return "Mouse 4";case 0x06:return "Mouse 5";
    case 0x08:return "Backspace";case 0x09:return "Tab";case 0x0D:return "Enter";case 0x10:return "Shift";case 0x11:return "Ctrl";
    case 0x12:return "Alt";case 0x13:return "Pause";case 0x14:return "CapsLock";case 0x1B:return "Escape";case vk_space:return "Space";
    case 0x21:return "Page Up";case 0x22:return "Page Down";case 0x23:return "End";case 0x24:return "Home";case 0x25:return "Left";
    case 0x26:return "Up";case 0x27:return "Right";case 0x28:return "Down";case 0x2C:return "Print Screen";case 0x2D:return "Insert";
    case 0x2E:return "Delete";case 0x5B:return "Left Win";case 0x5C:return "Right Win";case 0x5D:return "Menu";case 0x90:return "NumLock";
    case 0x91:return "ScrollLock";case 0xBA:return "Semicolon";case 0xBB:return "Equals";case 0xBC:return "Comma";case 0xBD:return "Minus";
    case 0xBE:return "Period";case 0xBF:return "Slash";case 0xC0:return "Tilde";case 0xDB:return "Left Bracket";case 0xDC:return "Backslash";
    case 0xDD:return "Right Bracket";case 0xDE:return "Quote";case 0xA0:return "Left Shift";case 0xA1:return "Right Shift";case 0xA2:return "Left Ctrl";
    case 0xA3:return "Right Ctrl";case 0xA4:return "Left Alt";case 0xA5:return "Right Alt";case 0x2A:return "Print Screen";case 0x6A:return "Num *";
    case 0x6B:return "Num +";case 0x6D:return "Num -";case 0x6E:return "Num .";case 0x6F:return "Num /";
    default:std::snprintf(buf,sizeof buf,"VK 0x%02X",vk);return buf;
    }
}
struct LabConfig {
    Config aim;
    TriggerConfig trigger; // ref trigger_* parity (see trigger.hpp)
    int activation=0,key=vk_lbutton; // hold/toggle/always; VK code of the activation key (default Mouse 1 = left click)
    double hip_fov=90,ads_fov=55;
    bool snaplines=true,fov_circle=true;
    // Aim at the live snapshot's 14-joint skeleton entity instead of the synthetic fixture scene.
    bool live_aim=false;
    // ABCurves movement shaping (customizable per preset): 0 = raw linear move.
    bool abc_enabled=false;
    double abc_curve=1.0;      // path curvature 0..1 (ABCurves arc amount)
    double abc_smoothing=0.35; // speed profile smoothing 0..1
    double abc_strength=1.0;   // overall movement scale 0.05..3 (used when abc_link_strength is off)
    double abc_jitter=0.0;     // micro variation 0..1
    // ABCurves shaping strength follows the aim Response strength (0..1) when linked.
    bool abc_link_strength=true;
};
inline void validate(const LabConfig& c){validate(c.aim);validate(c.trigger);if(c.activation<0||c.activation>2||!valid_keycode(c.key)||!std::isfinite(c.hip_fov)||c.hip_fov<30||c.hip_fov>140||!std::isfinite(c.ads_fov)||c.ads_fov<10||c.ads_fov>140)throw std::invalid_argument("Invalid lab setting");if(!std::isfinite(c.abc_curve)||c.abc_curve<0||c.abc_curve>1||!std::isfinite(c.abc_smoothing)||c.abc_smoothing<0||c.abc_smoothing>1||!std::isfinite(c.abc_strength)||c.abc_strength<0.05||c.abc_strength>3||!std::isfinite(c.abc_jitter)||c.abc_jitter<0||c.abc_jitter>1)throw std::invalid_argument("Invalid ABCurves setting");}
inline Json encode(const LabConfig& l){
    validate(l);const auto& c=l.aim;
    return {{"format","gojiware-virtual-aim"},{"version",1},{"activation",l.activation},{"key",l.key},{"key_vk",true},{"hip_fov",l.hip_fov},{"ads_fov",l.ads_fov},
      {"snaplines",l.snaplines},{"fov_circle",l.fov_circle},{"half_life_y_ms",c.half_life_y_ms},{"max_speed_y_deg_s",c.max_speed_y_deg_s},
      {"enabled",c.enabled},{"lock",c.lock_target},{"visible",c.require_visible},{"skip_friendly",c.skip_friendly},{"invert_y",c.invert_y},
      {"bone",static_cast<int>(c.bone)},{"priority",static_cast<int>(c.priority)},
      {"acquire_deg",c.acquire_deg},{"release_deg",c.release_deg},{"deadzone_deg",c.deadzone_deg},{"max_distance",c.max_distance},{"stale_ms",c.stale_ms},
      {"half_life_ms",c.half_life_ms},{"strength",c.strength},{"max_speed_deg_s",c.max_speed_deg_s},{"max_accel_deg_s2",c.max_accel_deg_s2},
      {"dpi",c.dpi},{"max_counts",c.max_counts},{"hip_cm360",c.hip_cm360},{"ads_cm360",c.ads_cm360},{"vertical_ratio",c.vertical_ratio},
      {"live_aim",l.live_aim},{"abc_enabled",l.abc_enabled},{"abc_curve",l.abc_curve},{"abc_smoothing",l.abc_smoothing},{"abc_strength",l.abc_strength},{"abc_jitter",l.abc_jitter},{"abc_link_strength",l.abc_link_strength},{"predict",c.predict},{"predict_ms",c.predict_ms},{"predict_smoothing",c.predict_smoothing},{"ignore_downed",c.ignore_downed},{"reaction_ms",c.reaction_ms},{"switch_delay_ms",c.switch_delay_ms},{"ignore_fast",c.ignore_fast},{"max_target_speed",c.max_target_speed},{"trigger",{{"enabled",l.trigger.enabled},{"key",l.trigger.key},{"second_key",l.trigger.second_key},{"always_on",l.trigger.always_on},{"continuous_fire",l.trigger.continuous_fire},{"prediction",l.trigger.prediction},{"hit_radius_px",l.trigger.hit_radius_px},{"max_distance",l.trigger.max_distance},{"reaction_time_s",l.trigger.reaction_time_s},{"fire_delay_s",l.trigger.fire_delay_s},{"use_fov",l.trigger.use_fov},{"fov_deg",l.trigger.fov_deg},{"zoom_fov",l.trigger.zoom_fov},{"bone",l.trigger.bone}}}};
}
inline LabConfig decode(const Json& j){
    diagnostics::schema(j,"gojiware-virtual-aim");LabConfig l;auto& c=l.aim;
    auto integer=[&](const char* name){const auto& v=j.at(name);if(!v.is_number_integer()||v.get<double>()<0||v.get<double>()>64000)throw std::invalid_argument("Invalid integer setting");return v.get<int>();};
    auto number=[&](const char* name){const auto& v=j.at(name);if(!v.is_number())throw std::invalid_argument("Expected numeric setting");return v.get<double>();};
    l.activation=integer("activation");
    // key_vk=true: the value is already a Windows VK code (VK 1..6 = mouse buttons). Older presets
    // without the flag stored 0..3 (Space / Left Shift / Left Alt / V).
    {const int raw=integer("key");l.key=j.value("key_vk",false)?raw:legacy_key_to_vk(raw);}
    l.hip_fov=number("hip_fov");l.ads_fov=number("ads_fov");
    l.snaplines=j.value("snaplines",true);l.fov_circle=j.value("fov_circle",true);
    c.half_life_y_ms=j.contains("half_life_y_ms")?number("half_life_y_ms"):number("half_life_ms");c.max_speed_y_deg_s=j.contains("max_speed_y_deg_s")?number("max_speed_y_deg_s"):number("max_speed_deg_s");
    c.enabled=j.at("enabled").get<bool>();c.lock_target=j.at("lock").get<bool>();c.require_visible=j.at("visible").get<bool>();c.skip_friendly=j.at("skip_friendly").get<bool>();c.invert_y=j.at("invert_y").get<bool>();
    c.bone=static_cast<Bone>(integer("bone"));c.priority=static_cast<Priority>(integer("priority"));
    c.acquire_deg=number("acquire_deg");c.release_deg=number("release_deg");c.deadzone_deg=number("deadzone_deg");c.max_distance=number("max_distance");c.stale_ms=number("stale_ms");
    c.half_life_ms=number("half_life_ms");c.strength=number("strength");c.max_speed_deg_s=number("max_speed_deg_s");c.max_accel_deg_s2=number("max_accel_deg_s2");
    c.dpi=integer("dpi");c.max_counts=integer("max_counts");c.hip_cm360=number("hip_cm360");c.ads_cm360=number("ads_cm360");c.vertical_ratio=number("vertical_ratio");
    l.live_aim=j.value("live_aim",false);l.abc_enabled=j.value("abc_enabled",false);l.abc_curve=j.value("abc_curve",1.0);l.abc_smoothing=j.value("abc_smoothing",0.35);l.abc_strength=j.value("abc_strength",1.0);l.abc_jitter=j.value("abc_jitter",0.0);l.abc_link_strength=j.value("abc_link_strength",true);
    c.predict=j.value("predict",true);c.predict_ms=j.value("predict_ms",40.0);c.predict_smoothing=j.value("predict_smoothing",0.5);
    c.ignore_downed=j.value("ignore_downed",false);c.reaction_ms=j.value("reaction_ms",0.0);c.switch_delay_ms=j.value("switch_delay_ms",0.0);c.ignore_fast=j.value("ignore_fast",false);c.max_target_speed=j.value("max_target_speed",14.0);
    if(j.contains("trigger")&&j.at("trigger").is_object()){const auto&t=j.at("trigger");auto& g=l.trigger;
        g.enabled=t.value("enabled",false);g.key=t.value("key",6);g.second_key=t.value("second_key",0);g.always_on=t.value("always_on",false);g.continuous_fire=t.value("continuous_fire",true);g.prediction=t.value("prediction",false);
        g.hit_radius_px=t.value("hit_radius_px",5.0);g.max_distance=t.value("max_distance",186.0);g.reaction_time_s=t.value("reaction_time_s",0.027);g.fire_delay_s=t.value("fire_delay_s",0.003);
        g.use_fov=t.value("use_fov",true);g.fov_deg=t.value("fov_deg",50.0);g.zoom_fov=t.value("zoom_fov",true);g.bone=t.value("bone",5);}
    validate(l);return l;
}
}
