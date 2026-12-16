#include "baseline/platform/memprocfs.hpp"
#include "baseline/games/adapter.hpp"
#include "baseline/core/report.hpp"
#include <iostream>

int main(int argc,char** argv) {
    if(argc!=3) { std::cerr<<"Usage: dma_probe.exe profile.json C:\\MemProcFS\n"; return 2; }
    try {
        auto profile=baseline::load_profile(argv[1]);
        if(!profile.ready||profile.fixture) throw std::runtime_error("Live probe requires a configured, non-fixture profile");
        auto driver=std::make_unique<baseline::MemProcDriver>(argv[2],profile.process,profile.module);
        const auto base=driver->module_base(); const auto pid=driver->pid();
        baseline::Backend backend(std::move(driver)); auto adapter=baseline::make_adapter(profile);
        auto snapshot=adapter->sample(backend,base);
        auto output=baseline::report(snapshot); output["pid"]=pid; output["module_base"]=base;
        output["build_label"]=profile.build; output["build_verified"]=false;
        std::cout<<output.dump(2)<<'\n'; return snapshot.world_ready?0:1;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
