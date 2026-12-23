#include "baseline/ui/settings.hpp"
#include <iostream>
#include <limits>
#define CHECK(x) do { if(!(x)) throw std::runtime_error(#x); } while(false)
template<class F> void rejects(F fn) { bool caught=false; try { fn(); } catch(const std::exception&) { caught=true; } CHECK(caught); }
int main() {
    auto root=std::filesystem::temp_directory_path()/("dma-base-settings-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try {
        using namespace baseline::ui;
        Settings s; s.monitor_device="\\\\.\\DISPLAY2"; s.box_color={.1f,.2f,.3f,.4f};
        s.skeletons=false;s.evolved=true;s.corner_boxes=false;s.filled=true;s.box_thickness=3;
        auto j=encode(s); CHECK(encode(decode(j))==j);
        auto old_visuals=j;old_visuals["visuals"].erase("skeletons");CHECK(decode(old_visuals).skeletons);
        auto legacy=j;legacy.erase("visuals");CHECK(decode(legacy).box_thickness==2);
        // ref fps_cap_enabled / fps_cap parity: default cap on, limit up to 360 (ref default cap 248), old configs default on.
        CHECK(s.fps_cap_enabled); { Settings f; f.fps_cap_enabled=false; f.fps_limit=248; auto jf=encode(f); auto df=decode(jf); CHECK(encode(df)==jf && !df.fps_cap_enabled && df.fps_limit==248); }
        { Settings f; f.fps_limit=360; CHECK(encode(decode(encode(f)))["fps_limit"]==360); f.fps_limit=361; rejects([&]{ encode(f); }); }
        { auto jold=j; jold.erase("fps_cap_enabled"); CHECK(decode(jold).fps_cap_enabled); }
        rejects([&]{auto bad=j;bad["visuals"]["box_thickness"]=20;decode(bad);});
        rejects([&]{auto bad=j; bad["fps_limit"]=1e50;decode(bad);});
        rejects([&]{auto bad=j; bad["fps_limit"]=120.5;decode(bad);});
        rejects([&]{auto bad=j; bad["keys"]["menu"]=s.esp_key;decode(bad);});
        rejects([&]{auto bad=j; bad["box_color"]={1,2,3};decode(bad);});
        rejects([&]{auto bad=j; bad["box_color"][0]=9;decode(bad);});
        rejects([&]{auto bad=j; bad["schema_version"]=2;decode(bad);});
        // ref hide_ui_out_of_game parity: default off, round-trip, old config default off.
        { CHECK(!s.hide_ui_out_of_game); Settings hu; hu.hide_ui_out_of_game = true; auto ju = encode(hu); auto du = decode(ju);
          CHECK(encode(du) == ju && du.hide_ui_out_of_game); auto old = ju; old.erase("hide_ui_out_of_game"); CHECK(!decode(old).hide_ui_out_of_game); }
        // ref hide_mouse parity: default off, delay 3 s; round-trip and bounds.
        { CHECK(!s.hide_mouse_enabled && s.hide_mouse_delay == 3); Settings hm; hm.hide_mouse_enabled = true; hm.hide_mouse_delay = 10;
          auto jm = encode(hm); auto dm = decode(jm); CHECK(encode(dm) == jm && dm.hide_mouse_enabled && dm.hide_mouse_delay == 10);
          { auto old = jm; old.erase("hide_mouse_enabled"); old.erase("hide_mouse_delay"); auto dmo = decode(old); CHECK(!dmo.hide_mouse_enabled && dmo.hide_mouse_delay == 3); }
          rejects([&]{ auto b = hm; b.hide_mouse_delay = 61; encode(b); }); rejects([&]{ auto b = hm; b.hide_mouse_delay = -1; encode(b); }); }
        // ref performance widget (dmaperf_*) parity: defaults off, top-right, bg on, ref scale 0.722838.
        { CHECK(!s.perf_widget && s.perf_widget_bg && s.perf_widget_pos == 1 && s.perf_widget_scale == 0.722838f);
          Settings pw; pw.perf_widget = true; pw.perf_widget_pos = 3; pw.perf_widget_bg = false; pw.perf_widget_scale = 1.25f;
          auto jp = encode(pw); auto dp = decode(jp); CHECK(encode(dp) == jp && dp.perf_widget && dp.perf_widget_pos == 3 && !dp.perf_widget_bg && dp.perf_widget_scale == 1.25f);
          { auto old = jp; old.erase("perf_widget"); old.erase("perf_widget_scale"); auto dpo = decode(old); CHECK(!dpo.perf_widget && dpo.perf_widget_scale == 0.722838f && dpo.perf_widget_pos == 3); }
          rejects([&]{ auto b = pw; b.perf_widget_pos = 4; encode(b); }); rejects([&]{ auto b = pw; b.perf_widget_scale = 5.f; encode(b); }); }
        rejects([&]{auto bad=s; bad.font_px=std::numeric_limits<float>::quiet_NaN();validate(bad);});
        CHECK(!valid_name("../escape")); CHECK(!valid_name("CON")); CHECK(!valid_name("Lpt1")); CHECK(!valid_name("trailing "));
        CHECK(valid_name("1440p 120Hz"));
        Presets store(root); store.save("default",s); CHECK(encode(store.load("default"))==j);
        s.font_px=22; store.save("default",s); CHECK(store.load("default").font_px==22);
        store.save("second",s); CHECK(store.list().size()==2);
        auto invalid=s; invalid.fps_limit=999;
        rejects([&]{store.save("default",invalid);}); CHECK(store.load("default").fps_limit==120);
        rejects([&]{store.save("../escape",s);});
        {std::ofstream f(root/"broken.json"); f<<"invalid json";}
        rejects([&]{store.load("broken");});
        {std::ofstream f(root/"large.json"); f<<std::string(70000,'x');}
        rejects([&]{store.load("large");});
        std::filesystem::remove_all(root);
        std::cout<<"PASS: settings validation, key conflicts, profile roundtrip, path bounds, safe replacement, malformed files\n";
        return 0;
    } catch(const std::exception& e) { std::error_code ignored;std::filesystem::remove_all(root,ignored);std::cerr<<e.what()<<'\n';return 1; }
}
