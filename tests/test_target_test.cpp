#include "baseline/games/test_target.hpp"
#include "baseline/games/fixture.hpp"
#include <iostream>
#define CHECK(x) do{if(!(x))throw std::runtime_error(#x);}while(false)
int main(){try{
    using namespace baseline;test_target::State state;
    auto driver=std::make_unique<FixtureDriver>();auto* fixture=driver.get();Backend backend(std::move(driver));
    const Address base=0x100000,root_address=0x200000,records_address=0x300000,rva=0x140;
    auto p=parse_profile(test_target::profile(rva));CHECK(p.ready&&!p.fixture);FlatRecordAdapter adapter(p);
    auto sample=[&]{test_target::Root root;root.data=records_address;root.count=state.count;root.camera=state.camera();fixture->put(base+rva,root_address);fixture->put(root_address,root);fixture->put(records_address,state.records());return adapter.sample(backend,base);};
    auto s=sample();CHECK(s.world_ready&&s.entities.size()==3&&s.entities[0].health==100&&s.entities[0].feet.x==-4&&s.entities[2].feet.x==4);
    auto left=project(s.entities[0].feet,s.view_projection,1000,600);CHECK(left&&left->x<500);
    state.advance(1);CHECK(state.time==0);state.key('H');s=sample();CHECK(s.entities[0].health==25);
    state.key('C');s=sample();auto right=project(s.entities[0].feet,s.view_projection,1000,600);CHECK(right&&right->x>500);
    state.key('0');CHECK(sample().entities.empty());state.key('1');CHECK(sample().entities.size()==1);state.key('3');CHECK(sample().entities.size()==3);
    state.key('P');state.advance(.02);CHECK(sample().entities[0].feet.x!=-4);state.key('P');auto t=state.time;state.advance(.03);CHECK(state.time==t);
    state.key('R');s=sample();CHECK(s.entities.size()==3&&s.entities[0].health==100&&s.entities[0].feet.x==-4);
    std::cout<<"PASS: controlled publisher layout through real flat-record decoder, health/count/camera/motion controls\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
