#include "baseline/diagnostics/recording.hpp"
#include "baseline/games/fixture.hpp"
#include <iostream>
#include <limits>
#define CHECK(x) do{if(!(x))throw std::runtime_error(#x);}while(false)
template<class F> void rejects(F f){bool caught=false;try{f();}catch(const std::exception&){caught=true;}CHECK(caught);}
int main(){
    using namespace baseline;using namespace baseline::diagnostics;
    auto root=std::filesystem::temp_directory_path()/("dma-diagnostics-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try{
        std::filesystem::create_directories(root);
        CHECK(hex_address("0xffffFFFFFFFFffff")==UINT64_MAX);CHECK(hex_address("10")==16);CHECK(hex_address("0")==0);
        for(const auto& value:{"-1","0x","xyz","10000000000000000","0x100 garbage"})rejects([&]{hex_address(value);});
        rejects([]{checked_address_add(UINT64_MAX,1);});rejects([]{parse_offsets("0 0 0 0 0 0 0 0 0");});
        auto driver=std::make_unique<FixtureDriver>();auto* fixture=driver.get();seed_demo(*fixture);
        Backend backend(std::move(driver));Candidate c;c.name="position";c.start=0x100;c.offsets={0,0};c.type=ValueType::Vec3F64;
        auto sample=inspect(backend,0x100000,c);CHECK(sample.read_ok&&sample.value_ok&&sample.resolved==0x300000&&sample.bytes.size()==24);CHECK(sample.dereferenced_at==std::vector<Address>({0x100100,0x200000}));
        CHECK(backend.telemetry().phases[static_cast<unsigned>(Phase::Diagnostics)].batches==3);CHECK(fixture->opens==1);
        auto broken=c;broken.offsets={0x555};auto failed=inspect(backend,0x100000,broken);CHECK(!failed.read_ok&&!failed.value_ok&&failed.bytes.empty());
        broken=c;broken.start=UINT64_MAX;CHECK(!inspect(backend,0x100000,broken).value_ok);
        broken=c;broken.start=0x300018;broken.module_relative=false;broken.offsets={};broken.type=ValueType::F32;CHECK(inspect(backend,0,broken).value=="100");
        fixture->put<float>(0x300018,std::numeric_limits<float>::quiet_NaN());auto nan=inspect(backend,0,broken);CHECK(nan.read_ok&&!nan.value_ok&&!nan.bytes.empty());
        broken.start=0x30005c;broken.type=ValueType::Vec3F64;auto partial=inspect(backend,0,broken);CHECK(!partial.read_ok&&!partial.value_ok&&partial.bytes.empty()&&partial.received==4);
        auto pointer=c;pointer.offsets={};pointer.type=ValueType::Pointer;CHECK(inspect(backend,0x100000,pointer).value=="0x200000");
        fixture->put<Address>(0x100100,0);CHECK(!inspect(backend,0x100000,c).value_ok);seed_demo(*fixture);
        // A non-symmetric matrix detects accidental transpose or component truncation.
        Candidate matrix;matrix.name="matrix";matrix.module_relative=false;matrix.start=0x800000;matrix.type=ValueType::Mat4F32;
        std::array<float,16> matrix_data{};for(unsigned i=0;i<16;++i)matrix_data[i]=static_cast<float>(i+1);
        fixture->put(matrix.start,matrix_data);
        auto matrix_sample=inspect(backend,0,matrix);
        CHECK(matrix_sample.read_ok&&matrix_sample.value_ok&&matrix_sample.requested==64&&matrix_sample.received==64);
        CHECK(matrix_sample.value=="1, 2, 3, 4\n5, 6, 7, 8\n9, 10, 11, 12\n13, 14, 15, 16");
        CHECK(std::memcmp(matrix_sample.bytes.data(),matrix_data.data(),64)==0);
        CHECK(candidate(encode(matrix)).type==ValueType::Mat4F32);
        Recording matrix_capture;CHECK(matrix_capture.append(matrix_sample));CHECK(Recording::decode(matrix_capture.document()).document()==matrix_capture.document());
        matrix_data[15]=std::numeric_limits<float>::infinity();fixture->put(matrix.start,matrix_data);
        auto invalid_matrix=inspect(backend,0,matrix);CHECK(invalid_matrix.read_ok&&!invalid_matrix.value_ok&&invalid_matrix.bytes.size()==64&&invalid_matrix.value.empty());
        matrix.start=0x900000;std::array<std::uint8_t,63> short_matrix{};fixture->put(matrix.start,short_matrix);
        auto short_sample=inspect(backend,0,matrix);CHECK(!short_sample.read_ok&&!short_sample.value_ok&&short_sample.received==63&&short_sample.bytes.empty());
        InspectionChannel channel;CHECK(channel.submit(c));CHECK(!channel.submit(c));auto request=channel.take();CHECK(request&&channel.busy());channel.reset();channel.complete(*request,sample);CHECK(!channel.latest()&&!channel.busy());
        CHECK(channel.submit(c));request=channel.take();channel.complete(*request,sample);CHECK(channel.latest()->session==request->session&&!channel.busy());
        auto old_request=*request;CHECK(channel.submit(c));auto newer=channel.take();channel.complete(old_request,sample);CHECK(channel.busy());channel.complete(*newer,sample);CHECK(channel.latest()->request==newer->id&&!channel.busy());
        c.notes="Moved left then right";c.build="fixture";save_candidates(root/"candidates.json",{c});auto journal=load_candidates(root/"candidates.json");CHECK(journal.size()==1&&encode(journal[0])==encode(c));
        auto unproven=c;unproven.state="validated";rejects([&]{save_candidates(root/"candidates.json",{unproven});});CHECK(load_candidates(root/"candidates.json")[0].state=="suspected");
        unproven.evidence="Controlled movement and restart observations";validate(unproven);rejects([&]{save_candidates(root/"candidates.json",{c,c});});
        Snapshot s;s.process_connected=s.world_ready=true;s.generation=1;s.sequence=1;s.status="fixture";s.view_projection.m[0]=s.view_projection.m[5]=s.view_projection.m[10]=s.view_projection.m[15]=1;s.entities.push_back({UINT64_MAX,{0,0,0},{0,1,0},"entity",100,{}});
        Recording recording;CHECK(recording.append(s,0,5));CHECK(recording.append(s,10,5));CHECK(recording.frames().size()==1);s.sequence=2;s.entities[0].feet.x=.5;CHECK(recording.append(s,100,7));CHECK(recording.append(sample));
        write_document(root/"recording.json",recording.document());auto restored=Recording::decode(read_document(root/"recording.json"));CHECK(restored.frames().size()==2&&restored.inspections().size()==1);CHECK(restored.document()==recording.document());
        Replay replay(restored);CHECK(!replay.playing()&&replay.index()==0);replay.advance(500,1);CHECK(replay.index()==0);replay.play(true);replay.advance(49,2);CHECK(replay.index()==0);replay.advance(1,2);CHECK(replay.index()==1&&!replay.playing());
        CHECK(!replay.display_snapshot().process_connected&&replay.display_snapshot().status.find("REPLAY")==0);CHECK(replay.frame().source_age_ms==7);{auto age_snapshot=replay.display_snapshot();CHECK(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-age_snapshot.captured).count()>=7);}replay.seek(0);CHECK(replay.index()==0);rejects([&]{replay.seek(2);});rejects([&]{replay.advance(-1,1);});rejects([&]{replay.advance(1,99);});
        auto bad=recording.document();bad["frames"][1]["elapsed_ms"]=-1;rejects([&]{Recording::decode(bad);});bad=recording.document();bad["frames"][1]["elapsed_ms"]=0.5;rejects([&]{Recording::decode(bad);});
        bad=recording.document();bad["frames"][0]["elapsed_ms"]=200;rejects([&]{Recording::decode(bad);});bad=recording.document();bad["frames"][0]["matrix"][0]=1e100;rejects([&]{Recording::decode(bad);});
        bad=recording.document();bad["frames"][0]["entities"][0]["health"]=nullptr;rejects([&]{Recording::decode(bad);});bad=recording.document();bad["frames"][0]["world_ready"]=false;rejects([&]{Recording::decode(bad);});
        Recording empty;rejects([&]{Replay x(empty);});
        Recording capped;Snapshot empty_snapshot;empty_snapshot.generation=1;for(std::size_t i=0;i<max_frames;++i){empty_snapshot.sequence=i+1;CHECK(capped.append(empty_snapshot,i,0));}empty_snapshot.sequence++;CHECK(!capped.append(empty_snapshot,max_frames,0));
        Recording entities_capped;Snapshot many=s;many.entities.resize(max_frame_entities,s.entities[0]);for(unsigned i=0;i<64;++i){many.sequence=i;CHECK(entities_capped.append(many,i,0));}many.sequence++;CHECK(!entities_capped.append(many,65,0));
        {std::ofstream f(root/"truncated.json");f<<"{\"format\":";}rejects([&]{read_document(root/"truncated.json");});
        {std::ofstream f(root/"deep.json");f<<std::string(40,'[')<<"0"<<std::string(40,']');}rejects([&]{read_document(root/"deep.json");});rejects([&]{read_document(root/"recording.json",10);});
        std::filesystem::remove_all(root);std::cout<<"PASS: typed reads, pointer chains, failure visibility, channel session invalidation, candidate evidence, bounded recording, replay timing and malformed files\n";return 0;
    }catch(const std::exception& e){std::error_code ignored;std::filesystem::remove_all(root,ignored);std::cerr<<e.what()<<'\n';return 1;}
}
