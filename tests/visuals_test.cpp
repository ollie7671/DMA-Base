#include "baseline/visuals/settings.hpp"
#include "baseline/games/loot_tables.hpp"
#include <iostream>
#define CHECK(x) do{if(!(x))throw std::runtime_error(#x);}while(false)
template<class F>void rejects(F f){bool caught=false;try{f();}catch(const std::exception&){caught=true;}CHECK(caught);}
int main(){try{using namespace baseline::visuals;Settings s;auto f=fixture(0,1280,720);CHECK(f.actors.size()==3&&f.loot.size()==4&&f.servers.size()==2);CHECK(f.actors[0].shell_name&&f.actors[0].shield&&f.actors[0].skeleton.size()==10);CHECK(!f.actors[2].shell_name&&f.actors[2].kind==Kind::AI);Actor live;CHECK(!live.shield&&!live.shell_name&&!live.backpack&&live.skeleton.empty());
    s.min_rarity=2;CHECK(accepts(f.loot[0],s)&&!accepts(f.loot[1],s));s.loot_type=2;CHECK(!accepts(f.loot[0],s)&&accepts(f.loot[2],s));s.loot=false;CHECK(!accepts(f.loot[2],s));
    auto j=encode(s);CHECK(encode(decode(j))==j);rejects([&]{auto b=j;b["loot_type"]=2.5;decode(b);});rejects([&]{auto b=j;b["players"]["color"]={1,1};decode(b);});rejects([&]{auto b=j;b["radar_range"]=-1;decode(b);});
    CHECK(virtual_relay({10,-20,3},false,true).dx==0);CHECK(virtual_relay({10,-20,3},true,false).buttons==0);auto out=virtual_relay({1000,-1000,255},true,true);CHECK(out.dx==512&&out.dy==-512&&out.buttons==31);
    {
        const auto *d = baseline::loot::find_def(0x80AA5303u); CHECK(d && std::string(d->name) == "Abandoned Gear" && d->category == 2 && d->tier == 4);
        const auto *d2 = baseline::loot::find_def(0x80B39E13u); CHECK(d2 && std::string(d2->name) == "UESC Drone Salvage" && d2->category == 1 && d2->tier == 2);
        const auto *it = baseline::loot::find_item(2022); CHECK(it && std::string(it->name) == "Anti-Virus Pack" && it->category == 3 && it->tier == 1);
        const auto *it2 = baseline::loot::find_item(2026); CHECK(it2 && std::string(it2->name) == "Data Card [40 EB]" && it2->category == 2 && it2->tier == 0);
        CHECK(!baseline::loot::find_def(0x12345678u) && !baseline::loot::find_item(60000));
        s.loot_style.items = false; s.loot_style.category_on[2] = false; s.loot_style.min_tier = 3; s.loot_style.category_colors[1] = {0.1f, 0.2f, 0.3f, 1.f};
        auto j2 = encode(s); CHECK(encode(decode(j2)) == j2); auto d3 = decode(j2); CHECK(!d3.loot_style.items && !d3.loot_style.category_on[2] && d3.loot_style.min_tier == 3 && d3.loot_style.category_colors[1][2] == 0.3f);
        rejects([&]{auto b2 = j2; b2["loot_style"]["max_distance"] = 1; decode(b2);});
    }
    std::cout<<"PASS: fixture fields, missing data, loot filters, feature settings, virtual relay gating and bounds\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
