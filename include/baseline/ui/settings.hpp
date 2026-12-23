#pragma once
#include "json.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace baseline::ui {
using Json=nlohmann::json;
struct Settings {
    bool vsync=true, fps_cap_enabled=true, boxes=true, labels=true, fullscreen=false; // fps_cap_enabled: ref fps_cap_enabled
    bool filled=false,health_bars=true,corner_boxes=true,evolved=false,skeletons=true;
    bool box_color_custom=false,text_color_custom=false;
    float box_thickness=2.f;
    int fps_limit=120, stale_ms=1500;
    float font_px=18.f;
    std::array<float,4> box_color{.15f,.77f,1.f,1.f},text_color{.9f,.95f,1.f,1.f};
    int menu_key=0x2d,fullscreen_key=0x7a,esp_key=0x77;
    int width=1920, height=1080; // fuser display resolution
    // ref performance widget (dmaperf_* / performance_widget): live HUD overlay, ref dmaperf_scale=0.722838,
    // dmaperf_bg=true; position GojiWare mapping 0 top-left / 1 top-right / 2 bottom-left / 3 bottom-right.
    bool perf_widget=false, perf_widget_bg=true;
    int perf_widget_pos=1;
    float perf_widget_scale=0.722838f;
    // ref hide_mouse_enabled=false / hide_mouse_delay=3: blank the cursor after N seconds of no
    // mouse movement while the menu is open; restored on the next movement.
    bool hide_mouse_enabled=false;
    int hide_mouse_delay=3;
    // Optional ref MVIS visibility map (*.vis) for aimbot vischeck (ref aimbot_vischeck=true default).
    // Empty = vischeck off (all targets visible).  Path is limited to 260 chars.
    std::string vis_map;
    // ref hide_ui_out_of_game=false: hide the GojiWare menu while the game process is not connected.
    bool hide_ui_out_of_game=false;
    std::string monitor_device;
};
// Hotkeys are Windows virtual-key codes captured by the UI (letters, digits, F1-F24, Space, arrows,
// Insert/Home/End/PgUp/PgDn, numpad, punctuation ...). Mouse buttons (VK 1..6) are not accepted here.
inline bool valid_key(int key) { return key>=0x08 && key<=0xFE; }
inline void validate(const Settings& s) {
    if(s.fps_limit<30||s.fps_limit>360||s.stale_ms<50||s.stale_ms>5000||!std::isfinite(s.font_px)||s.font_px<10||s.font_px>40)
        throw std::invalid_argument("Settings outside supported range");
    if(s.width<320||s.width>7680||s.height<200||s.height>4320)
        throw std::invalid_argument("Resolution outside supported range");
    if(!std::isfinite(s.box_thickness)||s.box_thickness<1||s.box_thickness>5)throw std::invalid_argument("Invalid box thickness");
    for(const auto& color:{s.box_color,s.text_color}) for(float v:color)
        if(!std::isfinite(v)||v<0||v>1) throw std::invalid_argument("Color channels must be 0..1");
    if(s.perf_widget_pos<0||s.perf_widget_pos>3||!std::isfinite(s.perf_widget_scale)||s.perf_widget_scale<0.4f||s.perf_widget_scale>2.f)throw std::invalid_argument("Invalid performance widget settings");
    if(s.hide_mouse_delay<0||s.hide_mouse_delay>60)throw std::invalid_argument("Invalid hide mouse delay");
    if(s.vis_map.size()>260||s.vis_map.find('\0')!=std::string::npos)throw std::invalid_argument("Invalid vischeck map path");
    if(!valid_key(s.menu_key)||!valid_key(s.fullscreen_key)||!valid_key(s.esp_key)||s.menu_key==s.fullscreen_key||s.menu_key==s.esp_key||s.fullscreen_key==s.esp_key)
        throw std::invalid_argument("Choose three different supported hotkeys");
    if(s.monitor_device.size()>128 || s.monitor_device.find('\0')!=std::string::npos)
        throw std::invalid_argument("Invalid display identity");
}
inline Json encode(const Settings& s) {
    validate(s);
    return {{"schema_version",1},{"vsync",s.vsync},{"fps_cap_enabled",s.fps_cap_enabled},{"fps_limit",s.fps_limit},{"stale_ms",s.stale_ms},{"width",s.width},{"height",s.height},
      {"font_px",s.font_px},{"boxes",s.boxes},{"labels",s.labels},{"fullscreen",s.fullscreen},
      {"box_color",s.box_color},{"text_color",s.text_color},{"monitor_device",s.monitor_device},
      {"visuals",{{"skeletons",s.skeletons},{"filled",s.filled},{"health_bars",s.health_bars},{"corner_boxes",s.corner_boxes},{"evolved",s.evolved},{"box_thickness",s.box_thickness},{"box_color_custom",s.box_color_custom},{"text_color_custom",s.text_color_custom}}},
      {"perf_widget",s.perf_widget},{"perf_widget_bg",s.perf_widget_bg},{"perf_widget_pos",s.perf_widget_pos},{"perf_widget_scale",s.perf_widget_scale},
      {"hide_mouse_enabled",s.hide_mouse_enabled},{"hide_mouse_delay",s.hide_mouse_delay},{"vis_map",s.vis_map},{"hide_ui_out_of_game",s.hide_ui_out_of_game},
      {"keys",{{"menu",s.menu_key},{"fullscreen",s.fullscreen_key},{"esp",s.esp_key}}}};
}
inline Settings decode(const Json& j) {
    if(!j.is_object()||j.at("schema_version")!=1) throw std::invalid_argument("Unsupported settings schema");
    Settings s;
    s.vsync=j.at("vsync").get<bool>(); s.fps_cap_enabled=j.value("fps_cap_enabled",true); s.boxes=j.at("boxes").get<bool>(); s.labels=j.at("labels").get<bool>();
    s.fullscreen=j.at("fullscreen").get<bool>(); s.font_px=j.at("font_px").get<float>();
    auto integer=[](const Json& x) {
        if(!x.is_number_integer()) throw std::invalid_argument("Expected integer setting");
        double v=x.get<double>(); if(v<0||v>10000) throw std::invalid_argument("Integer setting outside range");
        return x.get<int>();
    };
    s.fps_limit=integer(j.at("fps_limit")); s.stale_ms=integer(j.at("stale_ms"));
    s.width=j.value("width",1920); s.height=j.value("height",1080);
    auto color=[](const Json& a) {
        if(!a.is_array()||a.size()!=4) throw std::invalid_argument("Expected four color channels");
        return a.get<std::array<float,4>>();
    };
    s.box_color=color(j.at("box_color")); s.text_color=color(j.at("text_color"));
    s.monitor_device=j.at("monitor_device").get<std::string>();
    s.perf_widget=j.value("perf_widget",false);s.perf_widget_bg=j.value("perf_widget_bg",true);s.perf_widget_pos=j.value("perf_widget_pos",1);s.perf_widget_scale=j.value("perf_widget_scale",0.722838f);
    s.hide_mouse_enabled=j.value("hide_mouse_enabled",false);s.hide_mouse_delay=j.value("hide_mouse_delay",3);
    s.vis_map=j.value("vis_map",std::string{});s.hide_ui_out_of_game=j.value("hide_ui_out_of_game",false);
    s.menu_key=integer(j.at("keys").at("menu")); s.fullscreen_key=integer(j.at("keys").at("fullscreen")); s.esp_key=integer(j.at("keys").at("esp"));
    if(j.contains("visuals")){const auto& v=j.at("visuals");s.skeletons=v.value("skeletons",true);s.filled=v.at("filled").get<bool>();s.health_bars=v.at("health_bars").get<bool>();s.corner_boxes=v.at("corner_boxes").get<bool>();s.evolved=v.at("evolved").get<bool>();s.box_thickness=v.at("box_thickness").get<float>();s.box_color_custom=v.value("box_color_custom",false);s.text_color_custom=v.value("text_color_custom",false);}
    validate(s); return s; // caller applies only after the entire document validates.
}
inline bool valid_name(const std::string& name) {
    if(name.empty()||name.size()>48||name.front()==' '||name.back()==' ') return false;
    for(unsigned char c:name) if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c==' '||c=='_'||c=='-')) return false;
    std::string upper=name; for(char& c:upper) if(c>='a'&&c<='z') c=static_cast<char>(c-'a'+'A');
    if(upper=="CON"||upper=="PRN"||upper=="AUX"||upper=="NUL") return false;
    if(upper.size()==4 && (upper.substr(0,3)=="COM"||upper.substr(0,3)=="LPT") && upper[3]>='0' && upper[3]<='9') return false;
    return true;
}
class Presets {
    std::filesystem::path root_;
    std::filesystem::path path(const std::string& name) const {
        if(!valid_name(name)) throw std::invalid_argument("Preset name: 1..48 letters, digits, spaces, - or _; no reserved names");
        return root_/(name+".json");
    }
public:
    explicit Presets(std::filesystem::path root):root_(std::move(root)) { std::filesystem::create_directories(root_); }
    const std::filesystem::path& root() const { return root_; }
    std::vector<std::string> list() const {
        std::vector<std::string> names;
        for(const auto& e:std::filesystem::directory_iterator(root_))
            if(e.is_regular_file()&&e.path().extension()==".json"&&valid_name(e.path().stem().string())) names.push_back(e.path().stem().string());
        std::sort(names.begin(),names.end()); return names;
    }
    Settings load(const std::string& name) const {
        auto p=path(name); if(std::filesystem::file_size(p)>65536) throw std::runtime_error("Preset exceeds 64 KiB");
        std::ifstream in(p); if(!in) throw std::runtime_error("Cannot open preset");
        Json j; in>>j; return decode(j);
    }
    void save(const std::string& name,const Settings& settings) const {
        const auto target=path(name); const auto text=encode(settings).dump(2)+"\n";
        auto temp=target; temp+=".tmp-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        try {
            { std::ofstream out(temp,std::ios::binary|std::ios::trunc); if(!out) throw std::runtime_error("Cannot write preset temporary file");
              out<<text; out.flush(); if(!out) throw std::runtime_error("Preset write failed"); }
#ifdef _WIN32
            if(!MoveFileExW(temp.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) throw std::runtime_error("Preset replacement failed: "+std::to_string(GetLastError()));
#else
            std::filesystem::rename(temp,target);
#endif
        } catch(...) { std::error_code ignored; std::filesystem::remove(temp,ignored); throw; }
    }
};
}
