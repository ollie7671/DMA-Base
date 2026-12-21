#pragma once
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
};
struct Settings {
    ActorStyle players,team,ai;
    LootStyle loot_style;
    bool loot=true,radar=true,servers=true,loot_distance=true,virtual_passthrough=false,player_list=true;
    int min_rarity=0,loot_type=0; // legacy synthetic-fixture loot filters (kept for preset compatibility)
    double radar_range=30;
    // Live snapshot radar (Visuals > World): labels/distance per entity and camera FOV wedge.
    bool radar_labels=true,radar_fov=true;
};
inline bool accepts(const Loot& item,const Settings& s){return s.loot&&static_cast<int>(item.rarity)>=s.min_rarity&&(s.loot_type==0||static_cast<int>(item.type)+1==s.loot_type);}
struct InputReport {int dx{},dy{};unsigned buttons{};};
inline InputReport virtual_relay(InputReport r,bool enabled,bool focused){if(!enabled||!focused)return {};return {std::clamp(r.dx,-512,512),std::clamp(r.dy,-512,512),r.buttons&31u};}
}
