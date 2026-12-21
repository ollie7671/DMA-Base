#pragma once
#include "baseline/visuals/model.hpp"
#include "baseline/diagnostics/files.hpp"
namespace baseline::visuals {
using Json=nlohmann::json;
inline void validate(const Settings& s){
    for(const auto* a:{&s.players,&s.team,&s.ai}){
        if(!std::isfinite(a->box_thickness)||a->box_thickness<1||a->box_thickness>5||!std::isfinite(a->skeleton_thickness)||a->skeleton_thickness<1||a->skeleton_thickness>5)throw std::invalid_argument("Invalid visual thickness");
        if(!std::isfinite(a->label_size)||a->label_size<8||a->label_size>40)throw std::invalid_argument("Invalid label size");
        for(float v:a->color)if(!std::isfinite(v)||v<0||v>1)throw std::invalid_argument("Invalid visual color");
        for(float v:a->skeleton_color)if(!std::isfinite(v)||v<0||v>1)throw std::invalid_argument("Invalid skeleton color");
    }
    if(s.min_rarity<0||s.min_rarity>4||s.loot_type<0||s.loot_type>4||!std::isfinite(s.radar_range)||s.radar_range<5||s.radar_range>1000)throw std::invalid_argument("Invalid world filter");
}
inline Json encode(const ActorStyle& a){return {{"enabled",a.enabled},{"box",a.box},{"corner",a.corner},{"fill",a.fill},{"name",a.name},{"distance",a.distance},{"health",a.health},{"shield",a.shield},{"skeleton",a.skeleton},{"shell_icons",a.shell_icons},{"shell_names",a.shell_names},{"backpack",a.backpack},{"custom_color",a.custom_color},{"custom_skeleton_color",a.custom_skeleton_color},{"skeleton_color",a.skeleton_color},{"box_thickness",a.box_thickness},{"skeleton_thickness",a.skeleton_thickness},{"label_size",a.label_size},{"color",a.color}};}
inline Json encode(const Settings& s){validate(s);return {{"format","gojiware-visual-features"},{"version",1},{"players",encode(s.players)},{"team",encode(s.team)},{"ai",encode(s.ai)},{"player_list",s.player_list},{"loot",s.loot},{"radar",s.radar},{"servers",s.servers},{"loot_distance",s.loot_distance},{"virtual_passthrough",s.virtual_passthrough},{"min_rarity",s.min_rarity},{"loot_type",s.loot_type},{"radar_range",s.radar_range},{"radar_labels",s.radar_labels},{"radar_fov",s.radar_fov}};}
inline ActorStyle actor_style(const Json& j){ActorStyle a;
    a.enabled=j.at("enabled").get<bool>();a.box=j.at("box").get<bool>();a.corner=j.at("corner").get<bool>();a.fill=j.value("fill",false);a.name=j.at("name").get<bool>();a.distance=j.at("distance").get<bool>();a.health=j.at("health").get<bool>();a.shield=j.at("shield").get<bool>();a.skeleton=j.at("skeleton").get<bool>();a.shell_icons=j.at("shell_icons").get<bool>();a.shell_names=j.at("shell_names").get<bool>();a.backpack=j.at("backpack").get<bool>();a.custom_color=j.value("custom_color",false);a.custom_skeleton_color=j.value("custom_skeleton_color",false);if(j.contains("skeleton_color")&&j.at("skeleton_color").is_array()&&j.at("skeleton_color").size()==4)a.skeleton_color=j.at("skeleton_color").get<std::array<float,4>>();a.box_thickness=j.at("box_thickness").get<float>();a.skeleton_thickness=j.at("skeleton_thickness").get<float>();a.label_size=j.value("label_size",14.f);
    if(!j.at("color").is_array()||j.at("color").size()!=4)throw std::invalid_argument("Expected four color channels");
    a.color=j.at("color").get<std::array<float,4>>();return a;
}
inline Settings decode(const Json& j){diagnostics::schema(j,"gojiware-visual-features");Settings s;s.players=actor_style(j.at("players"));s.ai=actor_style(j.at("ai"));s.team=j.contains("team")?actor_style(j.at("team")):s.players;s.player_list=j.value("player_list",true);s.loot=j.at("loot").get<bool>();s.radar=j.at("radar").get<bool>();s.servers=j.at("servers").get<bool>();s.loot_distance=j.value("loot_distance",true);s.virtual_passthrough=j.at("virtual_passthrough").get<bool>();
    auto integer=[&](const char* key){const auto& n=j.at(key);if(!n.is_number_integer()||n.get<double>()<0||n.get<double>()>4)throw std::invalid_argument("Invalid filter");return n.get<int>();};s.min_rarity=integer("min_rarity");s.loot_type=integer("loot_type");s.radar_range=j.at("radar_range").get<double>();s.radar_labels=j.value("radar_labels",true);s.radar_fov=j.value("radar_fov",true);validate(s);return s;}
}
