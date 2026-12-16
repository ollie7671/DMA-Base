#include "baseline/games/fixture.hpp"
#include "baseline/games/adapter.hpp"
#include "baseline/devices/input.hpp"
#include "baseline/core/report.hpp"
#include <iostream>

int main(int argc,char** argv) {
    try {
        const auto profile=baseline::load_profile(argc>1?argv[1]:"profiles/demo.json");
        if(!profile.fixture) throw std::runtime_error("Demo requires a fixture profile");
        auto driver=std::make_unique<baseline::FixtureDriver>(); auto* fixture=driver.get();
        baseline::seed_demo(*fixture);
        baseline::Backend backend(std::move(driver));
        auto adapter=baseline::make_adapter(profile);
        baseline::Mailbox mailbox;
        for(int i=0;i<3;++i) {
            baseline::seed_demo(*fixture,i*.1);
            auto snapshot=adapter->sample(backend,0x100000);
            snapshot.status="DEMO synthetic memory: "+snapshot.status;
            mailbox.publish(std::move(snapshot));
        }
        baseline::DryRunMouse mouse;
        mouse.connect(""); mouse.move(10,0); mouse.down(baseline::Button::Left); mouse.up(baseline::Button::Left); mouse.disconnect();
        auto output=baseline::report(*mailbox.latest()); output["input_mode"]="dry-run"; output["input_events"]=mouse.events;
        std::cout<<output.dump(2)<<'\n';
        return mailbox.latest()->world_ready?0:1;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
