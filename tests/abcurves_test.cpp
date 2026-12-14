#include "baseline/motion/abcurves_motion.hpp"
#include <iostream>
#include <type_traits>

#define CHECK(x) do { if(!(x)) throw std::runtime_error(std::string("Check failed: ")+ #x); } while(false)
template<class F> void rejects(F fn) { bool caught=false; try { fn(); } catch(const std::exception&) { caught=true; } CHECK(caught); }
class RejectMouse final : public baseline::Mouse {
public:
    bool connect(const std::string&) override { return true; }
    bool connected() const override { return true; }
    bool move(int,int) override { return false; }
    bool down(baseline::Button) override { return false; }
    bool up(baseline::Button) override { return false; }
    bool state(baseline::Button,bool&) override { return false; }
    void disconnect() noexcept override {}
    std::string error() const override { return "fixture rejection"; }
};
int main(int argc,char** argv) {
    try {
        CHECK(argc==2);
        static_assert(!std::is_copy_constructible_v<baseline::AbcurvesModel>);
        static_assert(!std::is_move_constructible_v<baseline::AbcurvesModel>);
        auto model=baseline::AbcurvesModel::load(argv[1]);
        baseline::AbcurvesMotion first(model),second(model);
        model.reset(); // streams must retain model/blob ownership.
        rejects([&]{ first.begin(7); }); rejects([&]{ first.step({1,0}); });
        std::vector<baseline::MouseReport> history;
        for(int i=0;i<256;++i) history.push_back({static_cast<std::int16_t>(i%4==0?2:0),static_cast<std::int16_t>(i%8==0?1:0)});
        rejects([&]{ first.prepare(std::vector<baseline::MouseReport>(255)); });
        rejects([&]{ first.prepare(std::vector<baseline::MouseReport>(257)); });
        first.prepare(history); second.prepare(history); first.begin(77); second.begin(77);
        rejects([&]{ first.prepare(history); }); rejects([&]{ first.begin(0); });
        unsigned nonzero=0;
        for(unsigned i=0;i<128;++i) {
            auto a=first.step({.75,.25}),b=second.step({.75,.25});
            CHECK(a.dx==b.dx && a.dy==b.dy); if(a.dx||a.dy) ++nonzero;
            CHECK(a.dx>=-32767 && a.dy>=-32767);
        }
        CHECK(nonzero>0);
        first.stop(); rejects([&]{ first.step({1,0}); });
        first.begin(77); second.stop(); second.begin(77);
        auto a=first.step({.75,.25}),b=second.step({.75,.25}); CHECK(a.dx==b.dx && a.dy==b.dy);
        CHECK(baseline::AbcurvesMotion::q16(.5)==32768);
        CHECK(baseline::AbcurvesMotion::q16(-.5)==-32768);
        rejects([&]{ first.step({std::numeric_limits<double>::quiet_NaN(),0}); }); CHECK(!first.active());
        rejects([]{ baseline::AbcurvesMotion::q16(1e100); });
        rejects([]{ baseline::AbcurvesMotion::q16(32768); });
        first.begin(1); baseline::DryRunMouse dry;
        rejects([&]{ first.step_and_send(dry,{1,0}); }); CHECK(!first.active());
        dry.connect(""); first.begin(2);
        for(int i=0;i<64;++i) first.step_and_send(dry,{1,0});
        CHECK(dry.events.size()>1); first.stop(); first.begin(3);
        RejectMouse reject; bool transport_rejected=false;
        for(int i=0;i<64 && first.active();++i) {
            try { first.step_and_send(reject,{4,0}); } catch(const std::exception&) { transport_rejected=true; }
        }
        CHECK(transport_rejected && !first.active());
        std::ifstream f(argv[1],std::ios::binary);
        std::vector<std::uint8_t> blob((std::istreambuf_iterator<char>(f)),{});
        CHECK(blob.size()==ABC_ONLINE_BLOB_BYTES);
        auto corrupted=blob; corrupted[1024]^=0x80;
        rejects([&]{ baseline::AbcurvesModel invalid(corrupted); });
        blob.pop_back(); rejects([&]{ baseline::AbcurvesModel invalid(blob); });
        std::cout<<"PASS: ABCurves real model, history contract, deterministic streams, ownership, cancellation, Q16 limits, dry-run transport, corrupt models\n";
        return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
