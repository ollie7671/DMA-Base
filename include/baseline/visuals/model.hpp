#pragma once
#include <algorithm>
#include <cstdint>
#include "baseline/aim/controller.hpp"
#include <string>
namespace baseline::visuals {
using Vec3=aim::Vec3;
enum class Kind {Player,AI};
enum class Rarity {Common,Uncommon,Rare,Epic,Legendary};
enum class LootType {Weapon,Armor,Medical,Material};
inline const char* rarity_name(Rarity r){constexpr const char* names[]={"Common","Uncommon","Rare","Epic","Legendary"};auto i=static_cast<unsigned>(r);return i<5?names[i]:"Unknown";}
struct Segment {Vec3 a,b;};
struct Actor {
    std::uint64_t id{};Kind kind=Kind::Player;std::string name;
    Vec3 head,feet;std::optional<double> distance,health,shield;
    std::optional<std::string> shell_name,shell_icon;
    std::optional<Rarity> backpack;
    std::vector<Segment> skeleton; // Explicit adapter-provided endpoints, never guessed by renderer.
};
struct Loot {std::uint64_t id{};Vec3 position;std::string name;Rarity rarity=Rarity::Common;LootType type=LootType::Weapon;};
struct Server {std::string name,region;unsigned population{},capacity{},ping_ms{};};
struct Frame {
    aim::Camera camera;std::vector<Actor> actors;std::vector<Loot> loot;std::vector<Server> servers;
    std::optional<Vec3> radar_origin;
    std::string source="Unavailable";
};
// A deliberately synthetic provider. These values do not come from memory or a server query.
inline Frame fixture(double time,double width,double height){
    Frame f;f.source="SYNTHETIC FEATURE LAB";f.camera.width=width;f.camera.height=height;f.camera.horizontal_fov=60;f.radar_origin=Vec3{0,0,0};
    for(unsigned i=0;i<3;++i){Actor a;a.id=i+1;a.kind=i==2?Kind::AI:Kind::Player;a.name=i==2?"Training AI":"Player "+std::to_string(i+1);
        double x=(static_cast<int>(i)-1)*3+std::sin(time*.4+i)*.6,z=10+i*3;
        a.feet={x,0,z};a.head={x,1.8,z};a.distance=std::hypot(x,z);a.health=100-i*20;a.shield=80-i*20;
        if(a.kind==Kind::Player){a.shell_name=i==0?"Demo shell A":"Demo shell B";a.shell_icon=i==0?"A":"B";a.backpack=i==0?Rarity::Epic:Rarity::Rare;}
        auto p=[&](double dx,double y){return Vec3{x+dx,y,z};};
        a.skeleton={{p(0,1.8),p(0,1.5)},{p(0,1.5),p(0,1.0)},{p(0,1.5),p(-.35,1.4)},{p(0,1.5),p(.35,1.4)},
            {p(-.35,1.4),p(-.5,.95)},{p(.35,1.4),p(.5,.95)},{p(0,1),p(-.2,.55)},{p(0,1),p(.2,.55)},{p(-.2,.55),p(-.22,0)},{p(.2,.55),p(.22,0)}};
        f.actors.push_back(std::move(a));
    }
    f.loot={{101,{-2,.2,8},"Demo rifle",Rarity::Rare,LootType::Weapon},{102,{1,.2,9},"Med kit",Rarity::Common,LootType::Medical},{103,{3,.2,8},"Armor",Rarity::Epic,LootType::Armor},{104,{-4,.2,12},"Alloy",Rarity::Uncommon,LootType::Material}};
    f.servers={{"Fixture Alpha","TEST-US",8,24,22},{"Fixture Beta","TEST-EU",12,24,88}};return f;
}
struct ActorStyle {
    bool enabled=true,box=true,corner=true,fill=false,name=true,distance=true,health=true,shield=true,skeleton=true,shell_icons=true,shell_names=true,backpack=true,custom_color=false;
    float box_thickness=2,skeleton_thickness=1.5,label_size=14;
    std::array<float,4> color{.15f,.77f,1.f,1.f};
    bool custom_skeleton_color=false;
    std::array<float,4> skeleton_color{.85f,.89f,.97f,1.f};
};
// Loot / container ESP style (Visuals > Loot tab): per-category enables + colours, item vs
// container/object toggles, distance/tier filters, hide-opened.
struct LootStyle {
    bool enabled=true,items=true,containers=true,objects=true;
    bool hide_opened=true;
    bool marker=true,label=true,distance=true;
    std::uint8_t min_tier=0; // 0..5
    double max_distance=75;  // metres
    bool color_by_category=true;
    std::array<std::array<float,4>,5> category_colors={{{{1.f,.72f,.30f,1.f}},{{1.f,.42f,.42f,1.f}},{{.86f,.55f,1.f,1.f}},{{.45f,.90f,.62f,1.f}},{{.40f,.86f,1.f,1.f}}}};
    std::array<float,4> color{.15f,.77f,1.f,1.f};
    std::array<bool,5> category_on{{true,true,true,true,true}};
    // Per-item catalogue overrides (keys: loot::item_key(id) for loose items, loot::def_key(def)
    // for containers/objects; 0 = unresolved).  Explicit on/off beats the category/tier rules.
    std::vector<std::uint64_t> on, off;
    // Favourites: always drawn with their own colour/size/style; listed first in the catalogue.
    struct FavStyle { std::uint64_t key{}; std::array<float,4> color{1.f,.86f,.35f,1.f}; float size=1.f; int style=0; };
    std::vector<FavStyle> favs;
    const FavStyle* find_fav(std::uint64_t k) const { for (const auto &f : favs) if (f.key == k) return &f; return nullptr; }
    static bool has_key(const std::vector<std::uint64_t> &v, std::uint64_t k) { for (auto x : v) if (x == k) return true; return false; }
    bool in_fav(std::uint64_t k) const { return find_fav(k) != nullptr; }
    bool is_on(std::uint64_t k, bool fallback) const { if (!k) return fallback; if (has_key(on, k)) return true; if (has_key(off, k)) return false; return fallback; }
    void set_on(std::uint64_t k, bool value) {
        if (!k) return;
        auto &a = value ? off : on, &b = value ? on : off;
        a.erase(std::remove(a.begin(), a.end(), k), a.end());
        if (!has_key(b, k)) b.push_back(k);
    }
    void toggle_fav(std::uint64_t k, const std::array<float,4> &init_color) {
        for (auto it = favs.begin(); it != favs.end(); ++it) if (it->key == k) { favs.erase(it); return; }
        FavStyle f; f.key = k; f.color = init_color; favs.push_back(f);
    }
};
struct Settings {
    ActorStyle players,team,ai;
    LootStyle loot_style;
    bool loot=true,radar=true,servers=true,loot_distance=true,virtual_passthrough=false,player_list=true;
    int min_rarity=0,loot_type=0; // legacy synthetic-fixture loot filters (kept for preset compatibility)
    double radar_range=30;
    // Live snapshot radar (Visuals > World): labels/distance per entity and camera FOV wedge.
    bool radar_labels=true,radar_fov=true;
    // ref radar parity (defaults from docs/ref-ini-defaults.json): shape 0 circle / 1 rounded / 2 square
    // (ref radar_shape=2), rotation 0 camera forward / 1 world north (+Y up, +X right) (radar_rotation),
    // grid 0 rings+cross / 1 rings / 2 off (radar_grid_mode), rings 1..6 (radar_grid_rings),
    // max entities (radar_max_entities=32), show_ai / show_team (false/true), edge clamp (true),
    // category colours + grid + background (radar_enemy/team/ai/grid/bg_rgba).
    int radar_shape=2,radar_rotation=0,radar_grid=0,radar_grid_rings=3,radar_max_entities=32;
    bool radar_show_ai=false,radar_show_team=true,radar_edge_clamp=true;
    std::array<float,4> radar_enemy_color{1.f,.015f,0.f,1.f},radar_team_color{.216f,.839f,1.f,1.f},radar_ai_color{1.f,.69f,.18f,1.f};
    std::array<float,4> radar_grid_color{.471f,.51f,.627f,.55f},radar_bg{.019f,.022f,.030f,.90f};
    // ref crosshair overlay (defaults from ref Marathon.ini): style GojiWare mapping 0 cross / 1 classic
    // + with gap (ref default) / 2 dot; size, gap, thickness, opacity, outline, outline width, dot.
    bool crosshair_enabled=false,crosshair_center_dot=true,crosshair_outline=false;
    int crosshair_style=1;
    float crosshair_size=16.5f,crosshair_gap=9.4964f,crosshair_thickness=2.71583f,crosshair_opacity=1.f,crosshair_outline_width=1.f;
    // ref combat hides (defaults all false): while the combat/aim key is held, hide these ESP layers.
    bool combat_hide_players=false,combat_hide_team=false,combat_hide_ai=false,combat_hide_loot=false,combat_hide_radar=false;
    // ref ESP outline (esp_outline_enabled=true, esp_outline_px=2.51774, esp_box_outline_px=3,
    // esp_skel_outline_px=0, col_esp_outline #0A0A0A alpha 255): dark outline behind box/skeleton lines.
    bool esp_outline=true;
    // ref esp_behind_ui=true: ESP drawn behind the menu (background list); false = over the UI.
    bool esp_behind_ui=true;
    float esp_outline_px=2.51774f,esp_box_outline_px=3.f,esp_skel_outline_px=0.f;
    std::array<float,4> esp_outline_color{.0378788f,.0378788f,.0378788f,1.f};
    // ref facing indicator (facing_enabled=false, facing_length=1): horizontal facing line
    // derived from the skeleton shoulder joints (l_sh -> r_sh x world up).
    bool facing_enabled=false;
    float facing_length=1.f;
    // ref AI / team icon options: ai_icons=true, ai_icon_style=0, ai_icon_size=18.4324, hide_team_esp=false.
    bool ai_icons=true, hide_team_esp=false;
    int ai_icon_style=0;
    float ai_icon_size=18.4324f;
    // ref ESP interpolation: esp_interp_enabled=true, esp_smooth_extra_ms=0 (world position smoothing).
    bool esp_interp_enabled=true;
    float esp_smooth_extra_ms=0.f;
    // ref world marker groups (world_turret/mine/bird/exfil/throwable_*): enabled / dot / names /
    // distance / range / colour; throwable adds radius + fuse.  Object readers are live-pending.
    struct WorldMarker { bool enabled=false, dot=true, names=true, distance=true, radius=true, fuse=true; float range=0; std::array<float,4> color{1.f,0.f,0.f,1.f}; };
    WorldMarker world_turret{true,true,true,false,true,true,61.f,{0.992424f,0.f,0.f,1.f}};
    WorldMarker world_mine{true,true,true,true,true,true,28.f,{0.992157f,0.f,0.f,1.f}};
    WorldMarker world_bird{false,false,true,true,true,true,150.f,{0.992157f,0.f,0.f,1.f}};
    WorldMarker world_exfil{true,true,true,true,true,true,0.f,{0.3f,0.95f,0.55f,1.f}};
    WorldMarker world_throwable{true,true,true,true,true,true,80.f,{1.f,0.3f,0.22f,1.f}};
};
inline bool accepts(const Loot& item,const Settings& s){return s.loot&&static_cast<int>(item.rarity)>=s.min_rarity&&(s.loot_type==0||static_cast<int>(item.type)+1==s.loot_type);}
struct InputReport {int dx{},dy{};unsigned buttons{};};
inline InputReport virtual_relay(InputReport r,bool enabled,bool focused){if(!enabled||!focused)return {};return {std::clamp(r.dx,-512,512),std::clamp(r.dy,-512,512),r.buttons&31u};}
}
