#include "baseline/visuals/settings.hpp"
#include <iostream>
#define CHECK(x) do{if(!(x))throw std::runtime_error(#x);}while(false)
template<class F>void rejects(F f){bool caught=false;try{f();}catch(const std::exception&){caught=true;}CHECK(caught);}
int main(){try{using namespace baseline::visuals;Settings s;auto f=fixture(0,1280,720);CHECK(f.actors.size()==3&&f.loot.size()==4&&f.servers.size()==2);CHECK(f.actors[0].shell_name&&f.actors[0].shield&&f.actors[0].skeleton.size()==10);CHECK(!f.actors[2].shell_name&&f.actors[2].kind==Kind::AI);Actor live;CHECK(!live.shield&&!live.shell_name&&!live.backpack&&live.skeleton.empty());
    s.min_rarity=2;CHECK(accepts(f.loot[0],s)&&!accepts(f.loot[1],s));s.loot_type=2;CHECK(!accepts(f.loot[0],s)&&accepts(f.loot[2],s));s.loot=false;CHECK(!accepts(f.loot[2],s));
    auto j=encode(s);CHECK(encode(decode(j))==j);rejects([&]{auto b=j;b["loot_type"]=2.5;decode(b);});rejects([&]{auto b=j;b["players"]["color"]={1,1};decode(b);});rejects([&]{auto b=j;b["radar_range"]=-1;decode(b);});
    CHECK(virtual_relay({10,-20,3},false,true).dx==0);CHECK(virtual_relay({10,-20,3},true,false).buttons==0);auto out=virtual_relay({1000,-1000,255},true,true);CHECK(out.dx==512&&out.dy==-512&&out.buttons==31);
    std::cout<<"PASS: fixture fields, missing data, loot filters, feature settings, virtual relay gating and bounds\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
