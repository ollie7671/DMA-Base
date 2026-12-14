#include "baseline/games/test_target.hpp"
#include "baseline/games/fixture.hpp"
#include <iostream>
#include "baseline/diagnostics/recording.hpp"
#include "baseline/core/report.hpp"
#define CHECK(x) do{if(!(x))throw std::runtime_error(#x);}while(false)
int main(){try{
    using namespace baseline;test_target::State state;
    auto driver=std::make_unique<FixtureDriver>();auto* fixture=driver.get();Backend backend(std::move(driver));
    const Address base=0x100000,root_address=0x200000,records_address=0x300000,rva=0x140;
    auto p=parse_profile(test_target::profile(rva));CHECK(p.ready&&!p.fixture);FlatRecordAdapter adapter(p);
    auto sample=[&]{test_target::Root root;root.data=records_address;root.count=state.count;root.camera=state.camera();fixture->put(base+rva,root_address);fixture->put(root_address,root);auto rows=state.records();for(std::size_t i=0;i<rows.size();++i)fixture->put(records_address+i*sizeof(test_target::Record),rows[i]);return adapter.sample(backend,base);};
    auto s=sample();CHECK(s.world_ready&&s.entities.size()==3&&s.entities[0].health==100&&s.entities[0].feet.x==-4&&s.entities[2].feet.x==4);
    auto left=project(s.entities[0].feet,s.view_projection,1000,600);CHECK(left&&left->x<500);
    state.advance(1);CHECK(state.time==0);state.key('H');s=sample();CHECK(s.entities[0].health==25);
    state.key('C');s=sample();auto right=project(s.entities[0].feet,s.view_projection,1000,600);CHECK(right&&right->x>500);
    state.key('0');CHECK(sample().entities.empty());state.key('1');CHECK(sample().entities.size()==1);state.key('3');CHECK(sample().entities.size()==3);
    state.key('P');state.advance(.02);CHECK(sample().entities[0].feet.x!=-4);state.key('P');auto t=state.time;state.advance(.03);CHECK(state.time==t);
    state.key('R');s=sample();CHECK(s.entities.size()==3&&s.entities[0].health==100&&s.entities[0].feet.x==-4);
    CHECK(s.entities[0].bones.size()==14&&s.entities[0].head.z==s.entities[0].bones[3].z);
    auto hand=s.entities[0].bones[6];state.key('B');state.advance(.03);auto animated=sample();
    CHECK(animated.entities[0].feet.x==s.entities[0].feet.x&&animated.entities[0].bones[6].z!=hand.z);
    state.key('B');auto bone_time=state.bone_time;state.advance(.03);CHECK(state.bone_time==bone_time);
    for(auto key:{'4','5','6'}){
        state.key(key);s=sample();CHECK(s.world_ready&&s.entities.size()==static_cast<unsigned>(state.count));
        for(const auto& e:s.entities){CHECK(e.bones.size()==14);for(auto b:e.bones)CHECK(project(b,s.view_projection,2560,1440));}
        CHECK(report(s)["bone_points"]==state.count*14);CHECK(s.sample_ms>=0);
    }
    CHECK(sample().telemetry.handles_opened==1);
    diagnostics::Recording capture("owned skeletal target");CHECK(capture.append(s,0,0));
    auto restored=diagnostics::Recording::decode(capture.document());CHECK(restored.frames()[0].snapshot.entities[511].bones[13].z==s.entities[511].bones[13].z);
    auto invalid=capture.document();invalid["frames"][0]["entities"][0]["bones"].erase(0);bool rejected=false;
    try{diagnostics::Recording::decode(invalid);}catch(const std::exception&){rejected=true;}CHECK(rejected);
    auto legacy=capture.document();for(auto& e:legacy["frames"][0]["entities"])e.erase("bones");CHECK(diagnostics::Recording::decode(legacy).frames()[0].snapshot.entities[0].bones.empty());
    diagnostics::Recording bounded("skeletal capacity test");unsigned frames=0;
    for(unsigned i=0;i<64;++i){s.sequence=i+1;if(!bounded.append(s,i*16,0))break;++frames;}
    CHECK(frames>0&&frames<64);CHECK(bounded.document().dump().size()<16*1024*1024);
    CHECK(diagnostics::Recording::decode(bounded.document()).frames().size()==frames);
    // Non-finite skeletal data is suppressed without inventing replacement bones.
    fixture->put(records_address+offsetof(test_target::Record,bones),Vec3{std::numeric_limits<double>::quiet_NaN(),0,0});
    auto bad=adapter.sample(backend,base);CHECK(bad.world_ready&&bad.entities[0].bones.empty()&&bad.rejected_skeletons==1&&bad.entities[1].bones.size()==14);
    fixture->fail_prepare_at=records_address;bad=adapter.sample(backend,base);CHECK(!bad.world_ready&&bad.entities.empty());fixture->fail_prepare_at=0;
    fixture->put(root_address+offsetof(test_target::Root,count),std::int32_t{513});CHECK(!adapter.sample(backend,base).world_ready);
    for(auto offset:{std::uint64_t{367},std::numeric_limits<std::uint64_t>::max()}){auto doc=test_target::profile(rva);doc["members"]["record.bones_f64x3"]=offset;rejected=false;try{parse_profile(doc);}catch(const std::exception&){rejected=true;}CHECK(rejected);}
    std::cout<<"PASS: 0..512 entities, generated skeletal layout, animation/pause, projection, malformed/failed reads and replay bones\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
