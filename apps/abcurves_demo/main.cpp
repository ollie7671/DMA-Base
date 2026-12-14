#include "baseline/motion/abcurves_motion.hpp"
#include "json.hpp"
#include <iostream>

int main(int argc,char** argv) {
    if(argc!=2) { std::cerr<<"Usage: abcurves_demo path/to/renderer_global_h80.bin\n"; return 2; }
    try {
        auto model=baseline::AbcurvesModel::load(argv[1]);
        baseline::AbcurvesMotion motion(model);
        std::vector<baseline::MouseReport> history;
        for(int i=0;i<256;++i) history.push_back({static_cast<std::int16_t>(i%4==0?2:0),static_cast<std::int16_t>(i%8==0?1:0)});
        motion.prepare(history); motion.begin(7);
        baseline::DryRunMouse mouse; mouse.connect("");
        nlohmann::json reports=nlohmann::json::array(); long x=0,y=0;
        // An artificial intent stream to exercise the native renderer.
        // This is not ABCurves' learned target-following Planner.
        for(int tick=0;tick<256;++tick) {
            const double envelope=std::sin((tick+.5)*3.141592653589793/256);
            auto r=motion.step_and_send(mouse,{.5*envelope,.125*envelope});
            x+=r.dx; y+=r.dy;
            reports.push_back({{"tick_ms",tick},{"dx",r.dx},{"dy",r.dy}});
        }
        motion.stop(); mouse.disconnect();
        nlohmann::json output={{"mode","dry-run; no hardware"},{"history","synthetic fixture, not a physical sample"},
            {"planner","artificial sinusoidal intent; no learned target planner"},
            {"tick_ms",1},{"wall_clock_paced",false},{"sum_dx",x},{"sum_dy",y},{"reports",reports}};
        std::cout<<output.dump(2)<<'\n'; return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
