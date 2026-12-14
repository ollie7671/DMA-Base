#include "baseline/games/fixture.hpp"
#include "baseline/devices/input.hpp"
#include <iostream>
#include <limits>
#include <thread>

#define CHECK(x) do { if(!(x)) throw std::runtime_error(std::string("Check failed: ")+ #x); } while(false)
using namespace baseline;
template<class F> void rejects(F f) { bool caught=false; try { f(); } catch(const std::exception&) { caught=true; } CHECK(caught); }
int main(int argc,char** argv) {
    try {
        CHECK(argc==2);
        const auto profile=load_profile(argv[1]);
        auto owned=std::make_unique<FixtureDriver>(); auto* fixture=owned.get(); seed_demo(*fixture);
        Backend backend(std::move(owned));
        std::vector<Read> reads{{0x100100,8},{0x200008,4},{0x7fffffff,8}};
        backend.read_many(reads,Phase::Discovery);
        CHECK(reads[0].value<Address>()==0x200000); CHECK(reads[1].value<int>()==3); CHECK(!reads[2].ok());
        CHECK(fixture->opens==1); CHECK(fixture->executions==1); CHECK(fixture->clears==1);
        rejects([&]{ reads[2].value<Address>(); });
        // Reuse across phases, even after a partial range fails.
        std::vector<Read> short_read{{0x200008,8}};
        backend.read_many(short_read,Phase::Details);
        CHECK(!short_read[0].ok()); CHECK(short_read[0].received==4);
        CHECK(short_read[0].data[0]==0); CHECK(fixture->opens==1);
        fixture->fail_execute=true; backend.read_many(reads,Phase::Position);
        for(auto& r:reads) CHECK(!r.ok());
        fixture->fail_execute=false; fixture->fail_prepare_at=0x100100;
        backend.read_many(reads,Phase::Position); CHECK(!reads[0].ok()); CHECK(reads[1].ok());
        fixture->fail_prepare_at=0;
        // Clear failure must close BEFORE buffers can die and reopen next time.
        fixture->fail_clear=true; backend.read_many(reads,Phase::Camera);
        CHECK(fixture->closes==1); CHECK(backend.telemetry().clear_failures==1);
        fixture->fail_clear=false; backend.read_many(reads,Phase::Camera); CHECK(fixture->opens==2);
        std::vector<Read> invalid{{std::numeric_limits<Address>::max(),8},{0x100000,0},{0x100000,1048577}};
        const auto executions=fixture->executions;
        backend.read_many(invalid,Phase::Details);
        CHECK(fixture->executions==executions);
        for(auto& r:invalid) CHECK(!r.ok());
        CHECK(!valid_span(0x7ffffffffffcULL,8));
        FlatRecordAdapter adapter(profile);
        auto first=adapter.sample(backend,0x100000);
        CHECK(first.world_ready); CHECK(first.entities.size()==3); CHECK(first.entities[1].health==80.f);
        seed_demo(*fixture,2); auto second=adapter.sample(backend,0x100000);
        CHECK(second.entities[0].feet.x!=first.entities[0].feet.x);
        CHECK(second.sequence==first.sequence+1);
        fixture->put<Address>(0x100100,0); auto menu=adapter.sample(backend,0x100000);
        CHECK(menu.process_connected && !menu.world_ready && menu.entities.empty());
        seed_demo(*fixture); fixture->put<std::int32_t>(0x200008,-1);
        CHECK(!adapter.sample(backend,0x100000).world_ready);
        seed_demo(*fixture); fixture->put<std::int32_t>(0x200008,static_cast<int>(profile.max_entities+1));
        CHECK(!adapter.sample(backend,0x100000).world_ready);
        adapter.reset(8); seed_demo(*fixture); auto reset=adapter.sample(backend,0x100000);
        CHECK(reset.generation==8 && reset.sequence==1);
        Matrix m; m.m[0]=m.m[5]=m.m[10]=m.m[15]=1;
        auto projected=project({0,0,0},m,2560,1440); CHECK(projected && projected->x==1280 && projected->y==720);
        CHECK(!project({2,0,0},m,2560,1440));
        m.m[15]=-1; CHECK(!project({0,0,0},m,2560,1440));
        CHECK(number("0x100")==256); CHECK(number("010")==10);
        rejects([]{number(-1);}); rejects([]{number("0x12zz");}); rejects([]{number(nullptr);});
        rejects([]{add(std::numeric_limits<Address>::max(),1);});
        Mailbox mailbox; mailbox.publish(first); auto retained=mailbox.latest();
        std::thread producer([&]{ for(int i=0;i<1000;++i) { Snapshot s; s.sequence=i; mailbox.publish(std::move(s)); } });
        for(int i=0;i<1000;++i) CHECK(mailbox.latest()!=nullptr);
        producer.join(); CHECK(retained->entities.size()==3); CHECK(mailbox.latest()->sequence==999);
        DryRunMouse mouse; CHECK(!mouse.move(1,1)); CHECK(mouse.connect("test"));
        CHECK(mouse.move(2,-3)); CHECK(!mouse.move(40000,0)); CHECK(mouse.down(Button::Left));
        bool pressed=false; CHECK(mouse.state(Button::Left,pressed)&&pressed);
        CHECK(mouse.up(Button::Left)); mouse.disconnect(); CHECK(!mouse.connected());
        CHECK(!mouse.state(Button::Left,pressed));
        auto unavailable=std::make_unique<FixtureDriver>(); unavailable->fail_open=true;
        Backend failed(std::move(unavailable)); failed.read_many(reads,Phase::Discovery);
        for(auto& r:reads) CHECK(!r.ok());
        std::cout<<"PASS: scatter lifecycle, partial failures, overflow, profile decoding, world reset, projection, publication, dry-run input\n";
        return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
