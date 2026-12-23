#include "baseline/aim/simulation.hpp"
#include "baseline/aim/presets.hpp"
#include <iostream>
#include <limits>
#define CHECK(x) do{if(!(x))throw std::runtime_error(#x);}while(false)
template<class F>void rejects(F f){bool caught=false;try{f();}catch(const std::exception&){caught=true;}CHECK(caught);}
using namespace baseline::aim;
Target target(std::uint64_t id,Vec3 p){Target t;t.id=id;t.bones={p,Vec3{p.x,p.y-.6,p.z},Vec3{p.x,p.y-1,p.z}};return t;}
int main(){try{
    Config c;c.enabled=true;Scene s;s.targets={target(1,{3,1.8,30})};Controller controller;
    CHECK(std::abs(calibration(c,false).yaw_per_count-.028575)<1e-10);
    CHECK(calibration(c,true).yaw_per_count<calibration(c,false).yaw_per_count);
    CHECK(measure(s.camera,{3,1.8,30})->yaw_error>0);CHECK(measure(s.camera,{3,1.8,30})->pitch_error>0);
    CHECK(!measure(s.camera,{0,1,-10}));CHECK(!measure(s.camera,{100,1,1}));
    auto wrapped=s.camera;wrapped.yaw=179;CHECK(std::abs(measure(wrapped,{-std::sin(rad(1))*30,1.6,-std::cos(rad(1))*30})->yaw_error-2)<1e-8);
    auto o=controller.step(s,c,.016,true,true,false);CHECK(o.target==1&&o.dx>0&&o.dy<=0);
    c.bone=Bone::Pelvis;o=controller.step(s,c,.016,true,true,false);CHECK(o.target==1&&o.dy>=0);
    s.targets[0].bones[3]=Vec3{1,1.6,30};c.bone=Bone::Closest;o=controller.step(s,c,.016,true,true,false);CHECK(o.bone==Bone::Neck);c.bone=Bone::Pelvis;
    s.targets[0].bones[2].reset();CHECK(controller.step(s,c,.016,true,true,false).status==Status::NoTarget);
    c.bone=Bone::Head;s.targets={target(2,{4,1.6,30}),target(1,{2,1.6,30})};controller.reset();CHECK(controller.step(s,c,.016,true,true,false).target==1);
    s.targets[1].bones[0]=Vec3{8,1.6,30};CHECK(controller.step(s,c,.016,true,true,false).target==1); // retained outside acquire, inside release
    s.targets[1].bones[0]=Vec3{12,1.6,30};CHECK(controller.step(s,c,.016,true,true,false).target==2);
    c.lock_target=false;c.priority=Priority::Distance;s.targets={target(1,{1,1.6,60}),target(2,{2,1.6,30})};CHECK(controller.step(s,c,.016,true,true,false).target==2);
    s.targets[1].friendly=true;CHECK(controller.step(s,c,.016,true,true,false).target==1);
    s.targets[0].visible=false;CHECK(controller.step(s,c,.016,true,true,false).status==Status::NoTarget);
    c.require_visible=false;CHECK(controller.step(s,c,.016,true,true,false).target==1);
    s.targets[0].alive=false;CHECK(controller.step(s,c,.016,true,true,false).status==Status::NoTarget);
    s.targets={target(1,{3,1.8,30})};c=Config{};c.enabled=true;
    for(auto state:{Status::Inactive,Status::Unfocused,Status::Stale}){
        s.age_ms=state==Status::Stale?1000:0;
        o=controller.step(s,c,.016,state!=Status::Inactive,state!=Status::Unfocused,false);CHECK(o.status==state&&o.dx==0&&o.dy==0);
    }
    s.age_ms=0;CHECK(controller.step(s,c,.5,true,true,false).status==Status::Invalid);
    c.strength=0;CHECK(controller.step(s,c,.016,true,true,false).status==Status::ZeroStrength);c.strength=1;
    s.targets.push_back(s.targets[0]);CHECK(controller.step(s,c,.016,true,true,false).status==Status::Invalid);s.targets.pop_back();
    c.max_counts=1;for(int i=0;i<300;++i){o=controller.step(s,c,.001,true,true,false);CHECK(std::abs(o.dx)<=1&&std::abs(o.dy)<=1);}
    controller.step(s,c,.001,false,true,false);Controller fresh;auto a=controller.step(s,c,.001,true,true,false),b=fresh.step(s,c,.001,true,true,false);CHECK(a.dx==b.dx&&a.dy==b.dy);
    // The same reset applies to generation, calibration and selected-bone changes.
    ++s.generation;a=controller.step(s,c,.001,true,true,true);fresh.reset();b=fresh.step(s,c,.001,true,true,true);CHECK(a.dx==b.dx&&a.dy==b.dy);
    c=Config{};c.enabled=true;Simulation sim;sim.moving=false;
    for(int i=0;i<3000;++i)sim.tick(c,true,true,false);
    CHECK(sim.output.target==1);CHECK(sim.output.error.angle<.08);CHECK(sim.camera.yaw>0);
    sim.reset();c.invert_y=true;for(int i=0;i<3000;++i)sim.tick(c,true,true,false);CHECK(sim.output.error.angle<.08);
    sim.reset();sim.advance(500,c,true,true,false);CHECK(sim.frame_ticks==50&&sim.dropped_ms==450);sim.advance(0,c,true,true,false);CHECK(sim.frame_ticks==0);
    Simulation one,two;for(int i=0;i<100;++i)one.advance(10,c,true,true,false);for(int i=0;i<200;++i)two.advance(5,c,true,true,false);CHECK(one.camera.yaw==two.camera.yaw&&one.camera.pitch==two.camera.pitch);
    one.advance(16,c,true,false,false);CHECK(one.frame_ticks==0&&one.output.status==Status::Unfocused);
    c=Config{};c.enabled=true;c.acquire_deg=30;c.release_deg=40;c.half_life_ms=0;c.half_life_y_ms=0;c.max_speed_deg_s=1;c.max_accel_deg_s2=50000;c.max_counts=512;
    s.targets={target(1,{3,7,30})};controller.reset();o=controller.step(s,c,.05,true,true,false);CHECK(std::abs(o.dx)<=2&&std::abs(o.dy)>50);
    int fast_y=std::abs(o.dy);c.half_life_y_ms=1000;o=controller.step(s,c,.05,true,true,false);CHECK(std::abs(o.dy)<fast_y&&std::abs(o.dx)<=2);
    c.max_speed_y_deg_s=1;o=controller.step(s,c,.05,true,true,false);CHECK(std::abs(o.dy)<=2);
    LabConfig lab;auto j=encode(lab);CHECK(encode(decode(j))==j);
    CHECK(lab.abc_link_strength&&lab.aim.predict&&lab.aim.predict_ms==40&&lab.aim.predict_smoothing==0.5);
    {auto old=j;old.erase("predict");old.erase("predict_ms");old.erase("predict_smoothing");old.erase("abc_link_strength");auto d=decode(old);CHECK(d.aim.predict&&d.aim.predict_ms==40&&d.aim.predict_smoothing==0.5&&d.abc_link_strength);}
    rejects([&]{auto bad=j;bad["predict_ms"]=300;decode(bad);});rejects([&]{auto bad=j;bad["predict_smoothing"]=1.5;decode(bad);});
    // Prediction improves steady-state tracking of a moving target vs the unpredicted controller.
    {Simulation on,off;Config ca=Config{};ca.enabled=true;ca.acquire_deg=30;ca.release_deg=40;ca.predict=false;Config cb=ca;cb.predict=true;
     double err_on=0,err_off=0;for(int i=0;i<1500;++i){on.tick(cb,true,true,false);off.tick(ca,true,true,false);}
     for(int i=0;i<500;++i){on.tick(cb,true,true,false);off.tick(ca,true,true,false);err_on+=on.output.error.angle;err_off+=off.output.error.angle;}
     CHECK(on.output.target!=0&&off.output.target!=0&&err_on<err_off);}
    // Default activation key is Mouse 1 (VK_LBUTTON = 1) now that keys are VK codes. Old presets
    // (no key_vk flag) with 0..3 map to Space / Left Shift / Left Alt / V.
    CHECK(lab.key==1&&decode(j).key==1);
    {auto old=j;old.erase("key_vk");old["key"]=1;CHECK(decode(old).key==0xA0);old["key"]=0;CHECK(decode(old).key==0x20);}
    {auto mouse=j;mouse["key"]=2;CHECK(decode(mouse).key==2);mouse["key"]=0;rejects([&]{decode(mouse);});}
    rejects([&]{auto bad=j;bad["dpi"]=800.5;decode(bad);});rejects([&]{auto bad=j;bad["bone"]=7;decode(bad);});rejects([&]{auto bad=j;bad["release_deg"]=1;decode(bad);});rejects([&]{auto bad=j;bad["vertical_ratio"]=nullptr;decode(bad);});
    rejects([&]{auto bad=c;bad.strength=std::numeric_limits<double>::quiet_NaN();validate(bad);});
    // ref aimbot parity: ignore_downed, ignore_fast (max_target_speed), reaction_ms, switch_delay_ms.
    { Config x=Config{}; x.enabled=true; x.ignore_downed=true; Scene sx; Target d=target(1,{3,1.8,30}); d.downed=true; sx.targets={d,target(2,{-3,1.8,30})};
      Controller cx; CHECK(cx.step(sx,x,.016,true,true,false).target==2);
      x.ignore_downed=false; cx.reset(); CHECK(cx.step(sx,x,.016,true,true,false).target==1);
      Config f=Config{}; f.enabled=true; f.ignore_fast=true; f.max_target_speed=10; Scene sf; Target fast=target(1,{3,1.8,30}); fast.speed=15; sf.targets={fast,target(2,{-3,1.8,30})};
      Controller cf; CHECK(cf.step(sf,f,.016,true,true,false).target==2);
      Config r=Config{}; r.enabled=true; r.reaction_ms=85; Scene sr; sr.targets={target(1,{3,1.8,30})}; Controller cr;
      int zero=0; for(int i=0;i<6;++i){auto oi=cr.step(sr,r,.016,true,true,false); CHECK(oi.target==1); if(oi.dx==0&&oi.dy==0)++zero;}
      CHECK(zero==6); auto om=cr.step(sr,r,.016,true,true,false); CHECK(om.dx!=0||om.dy!=0);
      Config sw=Config{}; sw.enabled=true; sw.switch_delay_ms=389; sw.acquire_deg=30; sw.release_deg=40; sw.half_life_ms=0; sw.half_life_y_ms=0;
      Scene sws; sws.targets={target(1,{2,1.8,30}),target(2,{-3,1.8,30})}; Controller csw;
      CHECK(csw.step(sws,sw,.016,true,true,false).target==1); // 1 is closer
      sws.targets[0].bones[0]=Vec3{5,1.8,30}; sws.targets[1].bones[0]=Vec3{-1,1.8,30}; // 2 now closer, 1 still inside release
      CHECK(csw.step(sws,sw,.016,true,true,false).target==1); // switch delayed
      int first_switch = -1; for(int i=0;i<30;++i) { auto oo=csw.step(sws,sw,.016,true,true,false); if (oo.target != 1 && first_switch < 0) first_switch = i; }
      // first switch at clock 0.400 s >= 0.389 s (loop i = 23); not before (i = 22 -> 0.384 s)
      CHECK(first_switch == 23 && csw.step(sws,sw,.016,true,true,false).target == 2); }
    { LabConfig xl; xl.aim.reaction_ms=85; xl.aim.switch_delay_ms=389; xl.aim.ignore_downed=true; xl.aim.ignore_fast=true; xl.aim.max_target_speed=13.9645;
      auto jx=encode(xl); auto dx=decode(jx); CHECK(encode(dx)==jx && dx.aim.reaction_ms==85 && dx.aim.switch_delay_ms==389 && dx.aim.ignore_downed && dx.aim.ignore_fast && dx.aim.max_target_speed==13.9645);
      auto jold=j; jold.erase("reaction_ms"); jold.erase("switch_delay_ms"); jold.erase("ignore_downed"); jold.erase("ignore_fast"); jold.erase("max_target_speed");
      auto dold=decode(jold); CHECK(dold.aim.reaction_ms==0 && dold.aim.switch_delay_ms==0 && !dold.aim.ignore_downed && !dold.aim.ignore_fast && dold.aim.max_target_speed==14.0);
      rejects([&]{ auto b=jx; b["reaction_ms"]=5000; decode(b); }); rejects([&]{ auto b=jx; b["switch_delay_ms"]=-1; decode(b); }); rejects([&]{ auto b=jx; b["max_target_speed"]=999; decode(b); }); }
    std::cout<<"PASS: virtual targeting, selected bones, filtering, lock hysteresis, calibration, cancellation, bounded simulation and presets\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
