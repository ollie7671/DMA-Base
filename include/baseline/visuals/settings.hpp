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
    if(s.radar_shape<0||s.radar_shape>2||s.radar_rotation<0||s.radar_rotation>1||s.radar_grid<0||s.radar_grid>2||s.radar_grid_rings<1||s.radar_grid_rings>6||s.radar_max_entities<1||s.radar_max_entities>64)throw std::invalid_argument("Invalid radar style");
    for(const auto* c:{&s.radar_enemy_color,&s.radar_team_color,&s.radar_ai_color,&s.radar_grid_color,&s.radar_bg})for(float v:*c)if(!std::isfinite(v)||v<0||v>1)throw std::invalid_argument("Invalid radar color");
    if(!std::isfinite(s.esp_outline_px)||s.esp_outline_px<0||s.esp_outline_px>10||!std::isfinite(s.esp_box_outline_px)||s.esp_box_outline_px<0||s.esp_box_outline_px>10||!std::isfinite(s.esp_skel_outline_px)||s.esp_skel_outline_px<0||s.esp_skel_outline_px>10)throw std::invalid_argument("Invalid esp outline");
    for(float v:s.esp_outline_color)if(!std::isfinite(v)||v<0||v>1)throw std::invalid_argument("Invalid esp outline color");
    if(s.crosshair_style<0||s.crosshair_style>2||!std::isfinite(s.crosshair_size)||s.crosshair_size<2||s.crosshair_size>100||!std::isfinite(s.crosshair_gap)||s.crosshair_gap<0||s.crosshair_gap>50||!std::isfinite(s.crosshair_thickness)||s.crosshair_thickness<0.5f||s.crosshair_thickness>10||!std::isfinite(s.crosshair_opacity)||s.crosshair_opacity<0||s.crosshair_opacity>1||!std::isfinite(s.crosshair_outline_width)||s.crosshair_outline_width<0.5f||s.crosshair_outline_width>5)throw std::invalid_argument("Invalid crosshair");
    {const auto&l=s.loot_style;if(l.min_tier>5||!std::isfinite(l.max_distance)||l.max_distance<5||l.max_distance>500)throw std::invalid_argument("Invalid loot filter");
     for(float v:l.color)if(!std::isfinite(v)||v<0||v>1)throw std::invalid_argument("Invalid loot color");
     for(const auto&c:l.category_colors)for(float v:c)if(!std::isfinite(v)||v<0||v>1)throw std::invalid_argument("Invalid loot category color");
     for(const auto&f:l.favs){for(float v:f.color)if(!std::isfinite(v)||v<0||v>1)throw std::invalid_argument("Invalid loot favourite color");if(!std::isfinite(f.size)||f.size<0.5f||f.size>3.f||f.style<0||f.style>2)throw std::invalid_argument("Invalid loot favourite style");}}
}
inline Json encode(const ActorStyle& a){return {{"enabled",a.enabled},{"box",a.box},{"corner",a.corner},{"fill",a.fill},{"name",a.name},{"distance",a.distance},{"health",a.health},{"shield",a.shield},{"skeleton",a.skeleton},{"shell_icons",a.shell_icons},{"shell_names",a.shell_names},{"backpack",a.backpack},{"custom_color",a.custom_color},{"custom_skeleton_color",a.custom_skeleton_color},{"skeleton_color",a.skeleton_color},{"box_thickness",a.box_thickness},{"skeleton_thickness",a.skeleton_thickness},{"label_size",a.label_size},{"color",a.color}};}
inline Json encode(const LootStyle& l){
    Json favs = Json::array();
    for(const auto&f:l.favs) favs.push_back({{"key",f.key},{"color",f.color},{"size",f.size},{"style",f.style}});
    return {{"enabled",l.enabled},{"items",l.items},{"containers",l.containers},{"objects",l.objects},{"hide_opened",l.hide_opened},{"marker",l.marker},{"label",l.label},{"distance",l.distance},{"min_tier",l.min_tier},{"max_distance",l.max_distance},{"color_by_category",l.color_by_category},{"category_colors",l.category_colors},{"color",l.color},{"category_on",l.category_on},{"on",l.on},{"off",l.off},{"favs",favs}};
}
inline LootStyle loot_style(const Json& j){
    LootStyle l;
    l.enabled=j.value("enabled",true);l.items=j.value("items",true);l.containers=j.value("containers",true);l.objects=j.value("objects",true);
    l.hide_opened=j.value("hide_opened",true);l.marker=j.value("marker",true);l.label=j.value("label",true);l.distance=j.value("distance",true);
    l.min_tier=static_cast<std::uint8_t>(std::clamp(j.value("min_tier",0),0,5));l.max_distance=j.value("max_distance",75.0);l.color_by_category=j.value("color_by_category",true);
    if(j.contains("category_colors")&&j.at("category_colors").is_array()&&j.at("category_colors").size()==5)l.category_colors=j.at("category_colors").get<std::array<std::array<float,4>,5>>();
    if(j.contains("color")&&j.at("color").is_array()&&j.at("color").size()==4)l.color=j.at("color").get<std::array<float,4>>();
    if(j.contains("category_on")&&j.at("category_on").is_array()&&j.at("category_on").size()==5)l.category_on=j.at("category_on").get<std::array<bool,5>>();
    if(j.contains("on")&&j.at("on").is_array())l.on=j.at("on").get<std::vector<std::uint64_t>>();
    if(j.contains("off")&&j.at("off").is_array())l.off=j.at("off").get<std::vector<std::uint64_t>>();
    if(j.contains("favs")&&j.at("favs").is_array()){
        for(const auto&f:j.at("favs")){
            if(!f.is_object()||!f.contains("key"))continue;
            LootStyle::FavStyle fs;fs.key=f.at("key").get<std::uint64_t>();
            if(f.contains("color")&&f.at("color").is_array()&&f.at("color").size()==4)fs.color=f.at("color").get<std::array<float,4>>();
            fs.size=f.value("size",1.f);fs.style=std::clamp(f.value("style",0),0,2);
            l.favs.push_back(fs);
        }
    }
    return l;
}
inline Json encode(const Settings& s){validate(s);return {{"format","gojiware-visual-features"},{"version",1},{"players",encode(s.players)},{"team",encode(s.team)},{"ai",encode(s.ai)},{"player_list",s.player_list},{"loot",s.loot},{"loot_style",encode(s.loot_style)},{"radar",s.radar},{"servers",s.servers},{"loot_distance",s.loot_distance},{"virtual_passthrough",s.virtual_passthrough},{"min_rarity",s.min_rarity},{"loot_type",s.loot_type},{"radar_range",s.radar_range},{"radar_labels",s.radar_labels},{"radar_fov",s.radar_fov},{"radar_shape",s.radar_shape},{"radar_rotation",s.radar_rotation},{"radar_grid",s.radar_grid},{"radar_grid_rings",s.radar_grid_rings},{"radar_max_entities",s.radar_max_entities},{"radar_show_ai",s.radar_show_ai},{"radar_show_team",s.radar_show_team},{"radar_edge_clamp",s.radar_edge_clamp},{"radar_enemy_color",s.radar_enemy_color},{"radar_team_color",s.radar_team_color},{"radar_ai_color",s.radar_ai_color},{"radar_grid_color",s.radar_grid_color},{"radar_bg",s.radar_bg},{"crosshair_enabled",s.crosshair_enabled},{"crosshair_center_dot",s.crosshair_center_dot},{"crosshair_outline",s.crosshair_outline},{"crosshair_style",s.crosshair_style},{"crosshair_size",s.crosshair_size},{"crosshair_gap",s.crosshair_gap},{"crosshair_thickness",s.crosshair_thickness},{"crosshair_opacity",s.crosshair_opacity},{"crosshair_outline_width",s.crosshair_outline_width},{"combat_hide_players",s.combat_hide_players},{"combat_hide_team",s.combat_hide_team},{"combat_hide_ai",s.combat_hide_ai},{"combat_hide_loot",s.combat_hide_loot},{"combat_hide_radar",s.combat_hide_radar},{"esp_outline",s.esp_outline},{"esp_outline_px",s.esp_outline_px},{"esp_box_outline_px",s.esp_box_outline_px},{"esp_skel_outline_px",s.esp_skel_outline_px},{"esp_outline_color",s.esp_outline_color}};}
inline ActorStyle actor_style(const Json& j){ActorStyle a;
    a.enabled=j.at("enabled").get<bool>();a.box=j.at("box").get<bool>();a.corner=j.at("corner").get<bool>();a.fill=j.value("fill",false);a.name=j.at("name").get<bool>();a.distance=j.at("distance").get<bool>();a.health=j.at("health").get<bool>();a.shield=j.at("shield").get<bool>();a.skeleton=j.at("skeleton").get<bool>();a.shell_icons=j.at("shell_icons").get<bool>();a.shell_names=j.at("shell_names").get<bool>();a.backpack=j.at("backpack").get<bool>();a.custom_color=j.value("custom_color",false);a.custom_skeleton_color=j.value("custom_skeleton_color",false);if(j.contains("skeleton_color")&&j.at("skeleton_color").is_array()&&j.at("skeleton_color").size()==4)a.skeleton_color=j.at("skeleton_color").get<std::array<float,4>>();a.box_thickness=j.at("box_thickness").get<float>();a.skeleton_thickness=j.at("skeleton_thickness").get<float>();a.label_size=j.value("label_size",14.f);
    if(!j.at("color").is_array()||j.at("color").size()!=4)throw std::invalid_argument("Expected four color channels");
    a.color=j.at("color").get<std::array<float,4>>();return a;
}
inline Settings decode(const Json& j){diagnostics::schema(j,"gojiware-visual-features");Settings s;s.players=actor_style(j.at("players"));s.ai=actor_style(j.at("ai"));s.team=j.contains("team")?actor_style(j.at("team")):s.players;s.player_list=j.value("player_list",true);s.loot=j.at("loot").get<bool>();if(j.contains("loot_style"))s.loot_style=loot_style(j.at("loot_style"));s.radar=j.at("radar").get<bool>();s.servers=j.at("servers").get<bool>();s.loot_distance=j.value("loot_distance",true);s.virtual_passthrough=j.at("virtual_passthrough").get<bool>();
    auto integer=[&](const char* key){const auto& n=j.at(key);if(!n.is_number_integer()||n.get<double>()<0||n.get<double>()>4)throw std::invalid_argument("Invalid filter");return n.get<int>();};s.min_rarity=integer("min_rarity");s.loot_type=integer("loot_type");s.radar_range=j.at("radar_range").get<double>();s.radar_labels=j.value("radar_labels",true);s.radar_fov=j.value("radar_fov",true);s.radar_shape=std::clamp(j.value("radar_shape",2),0,2);s.radar_rotation=std::clamp(j.value("radar_rotation",0),0,1);s.radar_grid=std::clamp(j.value("radar_grid",0),0,2);s.radar_grid_rings=std::clamp(j.value("radar_grid_rings",3),1,6);s.radar_max_entities=std::clamp(j.value("radar_max_entities",32),1,64);s.radar_show_ai=j.value("radar_show_ai",false);s.radar_show_team=j.value("radar_show_team",true);s.radar_edge_clamp=j.value("radar_edge_clamp",true);auto rcol=[&](const char* k,std::array<float,4>& c){if(j.contains(k)&&j.at(k).is_array()&&j.at(k).size()==4)c=j.at(k).get<std::array<float,4>>();};rcol("radar_enemy_color",s.radar_enemy_color);rcol("radar_team_color",s.radar_team_color);rcol("radar_ai_color",s.radar_ai_color);rcol("radar_grid_color",s.radar_grid_color);rcol("radar_bg",s.radar_bg);s.crosshair_enabled=j.value("crosshair_enabled",false);s.crosshair_center_dot=j.value("crosshair_center_dot",true);s.crosshair_outline=j.value("crosshair_outline",false);s.crosshair_style=std::clamp(j.value("crosshair_style",1),0,2);s.crosshair_size=j.value("crosshair_size",16.5f);s.crosshair_gap=j.value("crosshair_gap",9.4964f);s.crosshair_thickness=j.value("crosshair_thickness",2.71583f);s.crosshair_opacity=j.value("crosshair_opacity",1.f);s.crosshair_outline_width=j.value("crosshair_outline_width",1.f);s.combat_hide_players=j.value("combat_hide_players",false);s.combat_hide_team=j.value("combat_hide_team",false);s.combat_hide_ai=j.value("combat_hide_ai",false);s.combat_hide_loot=j.value("combat_hide_loot",false);s.combat_hide_radar=j.value("combat_hide_radar",false);s.esp_outline=j.value("esp_outline",true);s.esp_outline_px=j.value("esp_outline_px",2.51774f);s.esp_box_outline_px=j.value("esp_box_outline_px",3.f);s.esp_skel_outline_px=j.value("esp_skel_outline_px",0.f);rcol("esp_outline_color",s.esp_outline_color);validate(s);return s;}
}
