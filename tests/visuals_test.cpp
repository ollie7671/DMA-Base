#include "baseline/visuals/settings.hpp"
#include "baseline/ui/ref_settings_catalog.hpp"
#include "baseline/games/ref_container_tags.hpp"
#include "baseline/games/ref_icons.hpp"
#include "baseline/ui/ref_overrides.hpp"
#include "baseline/ui/ref_apply.hpp"
#include "baseline/games/loot_tables.hpp"
#include <iostream>
#define CHECK(x) do{if(!(x))throw std::runtime_error(#x);}while(false)
template<class F>void rejects(F f){bool caught=false;try{f();}catch(const std::exception&){caught=true;}CHECK(caught);}
int main(){try{using namespace baseline::visuals;Settings s;auto f=fixture(0,1280,720);CHECK(f.actors.size()==3&&f.loot.size()==4&&f.servers.size()==2);CHECK(f.actors[0].shell_name&&f.actors[0].shield&&f.actors[0].skeleton.size()==10);CHECK(!f.actors[2].shell_name&&f.actors[2].kind==Kind::AI);Actor live;CHECK(!live.shield&&!live.shell_name&&!live.backpack&&live.skeleton.empty());
    s.min_rarity=2;CHECK(accepts(f.loot[0],s)&&!accepts(f.loot[1],s));s.loot_type=2;CHECK(!accepts(f.loot[0],s)&&accepts(f.loot[2],s));s.loot=false;CHECK(!accepts(f.loot[2],s));
    auto j=encode(s);CHECK(encode(decode(j))==j);rejects([&]{auto b=j;b["loot_type"]=2.5;decode(b);});rejects([&]{auto b=j;b["players"]["color"]={1,1};decode(b);});rejects([&]{auto b=j;b["radar_range"]=-1;decode(b);});
    CHECK(virtual_relay({10,-20,3},false,true).dx==0);CHECK(virtual_relay({10,-20,3},true,false).buttons==0);auto out=virtual_relay({1000,-1000,255},true,true);CHECK(out.dx==512&&out.dy==-512&&out.buttons==31);
    {
        const auto *d = baseline::loot::find_def(0x80AA5303u); CHECK(d && std::string(d->name) == "Abandoned Gear" && d->category == 2 && d->tier == 4);
        const auto *d2 = baseline::loot::find_def(0x80B39E13u); CHECK(d2 && std::string(d2->name) == "UESC Drone Salvage" && d2->category == 1 && d2->tier == 2);
        const auto *it = baseline::loot::find_item(2022); CHECK(it && std::string(it->name) == "Anti-Virus Pack" && it->category == 3 && it->tier == 1);
        const auto *it2 = baseline::loot::find_item(2026); CHECK(it2 && std::string(it2->name) == "Data Card [40 EB]" && it2->category == 2 && it2->tier == 0);
        CHECK(!baseline::loot::find_def(0x12345678u) && !baseline::loot::find_item(60000));
        s.loot_style.items = false; s.loot_style.category_on[2] = false; s.loot_style.min_tier = 3; s.loot_style.category_colors[1] = {0.1f, 0.2f, 0.3f, 1.f};
        auto j2 = encode(s); CHECK(encode(decode(j2)) == j2); auto d3 = decode(j2); CHECK(!d3.loot_style.items && !d3.loot_style.category_on[2] && d3.loot_style.min_tier == 3 && d3.loot_style.category_colors[1][2] == 0.3f);
        rejects([&]{auto b2 = j2; b2["loot_style"]["max_distance"] = 1; decode(b2);});
        // Per-entry on/off overrides + favourites with custom colour / size / style round-trip.
        { const std::uint64_t k_item = baseline::loot::item_key(2022), k_def = baseline::loot::def_key(0x80AA5303u);
          s.loot_style.set_on(k_item, false); s.loot_style.set_on(k_def, true);
          CHECK(!s.loot_style.is_on(k_item, true) && !s.loot_style.is_on(k_item, false));
          CHECK(s.loot_style.is_on(k_def, false) && s.loot_style.is_on(12345, true) && !s.loot_style.is_on(12345, false));
          s.loot_style.set_on(k_item, true); CHECK(s.loot_style.is_on(k_item, false) && !baseline::visuals::LootStyle::has_key(s.loot_style.off, k_item));
          s.loot_style.toggle_fav(k_item, {1.f, 0.f, 0.f, 1.f}); CHECK(s.loot_style.in_fav(k_item));
          s.loot_style.favs[0].color = {0.2f, 0.9f, 0.4f, 1.f}; s.loot_style.favs[0].size = 2.f; s.loot_style.favs[0].style = 2;
          auto j3 = encode(s); auto d4 = decode(j3); CHECK(encode(d4) == j3);
          const auto *fv = d4.loot_style.find_fav(k_item); CHECK(fv && fv->color[1] == 0.9f && fv->size == 2.f && fv->style == 2);
          CHECK(d4.loot_style.in_fav(baseline::loot::def_key(0x80AA5303u)) == false);
          rejects([&]{auto b3 = j3; b3["loot_style"]["favs"][0]["size"] = 9; decode(b3);});
          d4.loot_style.toggle_fav(k_item, {1.f, 1.f, 1.f, 1.f}); CHECK(!d4.loot_style.in_fav(k_item)); }
    }
    CHECK(baseline::ui::x8cfg::entry_count == 2869 && baseline::ui::x8cfg::group_count == 51);
    CHECK(baseline::ui::x8cfg::count_group("wpn") == 2068 && baseline::ui::x8cfg::count_group("aimbot") > 20);
    CHECK(baseline::reftags::count == 351);
    {
        const auto *a = baseline::reftags::find(0x80A82A15u); CHECK(a && std::string(a->name) == "Fire Equipment Cabinet" && a->category == 4 && a->tier == 0);
        const auto *b = baseline::reftags::find(0x80AEE7BDu); CHECK(b && std::string(b->name) == "Munitions Crate" && b->category == 0 && b->tier == 1);
        const auto *c = baseline::reftags::find(0x80B06546u); CHECK(c && std::string(c->name) == "Firestorm Arms Locker" && c->category == 1 && c->tier == 2);
        const auto *d = baseline::reftags::find(0x80B72EC9u); CHECK(d && std::string(d->name) == "UESC T3 Lockbox" && d->category == 2 && d->tier == 3);
        const auto *e = baseline::reftags::find(0x80B7291Eu); CHECK(e && std::string(e->name) == "Trunk" && e->category == 3 && e->tier == 1);
        CHECK(baseline::reftags::find(0x12345678u) == nullptr && baseline::reftags::find(0x80B0B5F8u) == nullptr);
    }
    // ref radar style parity: defaults match ref Marathon.ini (shape 2 square, rotation 0 camera,
    // grid 0, rings 3, max entities 32, show_ai false, show_team true, edge clamp true).
    { Settings r; CHECK(r.radar_shape == 2 && r.radar_rotation == 0 && r.radar_grid == 0 && r.radar_grid_rings == 3 && r.radar_max_entities == 32);
      CHECK(!r.radar_show_ai && r.radar_show_team && r.radar_edge_clamp);
      r.radar_shape = 0; r.radar_rotation = 1; r.radar_grid = 1; r.radar_grid_rings = 5; r.radar_max_entities = 16; r.radar_show_ai = true; r.radar_show_team = false; r.radar_edge_clamp = false; r.radar_enemy_color = {.9f, .1f, .2f, 1.f};
      auto jr = encode(r); auto dr = decode(jr);
      CHECK(dr.radar_shape == 0 && dr.radar_rotation == 1 && dr.radar_grid == 1 && dr.radar_grid_rings == 5 && dr.radar_max_entities == 16);
      CHECK(dr.radar_show_ai && !dr.radar_show_team && !dr.radar_edge_clamp && dr.radar_enemy_color[0] == .9f && encode(dr) == jr);
      rejects([&]{ auto b = r; b.radar_grid_rings = 9; encode(b); }); rejects([&]{ auto b = r; b.radar_bg[0] = 2.f; encode(b); }); rejects([&]{ auto b = r; b.radar_shape = -1; encode(b); });
      auto jold = jr; jold.erase("radar_shape"); jold.erase("radar_enemy_color"); auto dold = decode(jold);
      CHECK(dold.radar_shape == 2 && dold.radar_rotation == 1 && dold.radar_enemy_color[0] == 1.f && dold.radar_enemy_color[1] == .015f); }
    // ref crosshair overlay parity: defaults from ref Marathon.ini (off, classic style 1, size 16.5,
    // gap 9.4964, thickness 2.71583, opacity 1, center dot on, outline off, outline width 1).
    { Settings c; CHECK(!c.crosshair_enabled && c.crosshair_style == 1 && c.crosshair_center_dot && !c.crosshair_outline);
      CHECK(c.crosshair_size == 16.5f && c.crosshair_gap == 9.4964f && c.crosshair_thickness == 2.71583f && c.crosshair_opacity == 1.f && c.crosshair_outline_width == 1.f);
      c.crosshair_enabled = true; c.crosshair_style = 2; c.crosshair_size = 24.f; c.crosshair_gap = 4.f; c.crosshair_outline = true; c.crosshair_opacity = .5f;
      auto jc = encode(c); auto dc = decode(jc);
      CHECK(dc.crosshair_enabled && dc.crosshair_style == 2 && dc.crosshair_size == 24.f && dc.crosshair_gap == 4.f && dc.crosshair_outline && dc.crosshair_opacity == .5f && encode(dc) == jc);
      rejects([&]{ auto b = c; b.crosshair_style = 3; encode(b); }); rejects([&]{ auto b = c; b.crosshair_size = 200.f; encode(b); }); rejects([&]{ auto b = c; b.crosshair_opacity = 1.5f; encode(b); });
      auto jold = jc; jold.erase("crosshair_style"); jold.erase("crosshair_size"); auto dold = decode(jold); CHECK(dold.crosshair_style == 1 && dold.crosshair_size == 16.5f && dold.crosshair_enabled); }
    // ref combat hides (defaults false): round-trip + old configs default off.
    { Settings ch; CHECK(!ch.combat_hide_players && !ch.combat_hide_team && !ch.combat_hide_ai && !ch.combat_hide_loot && !ch.combat_hide_radar);
      ch.combat_hide_players = true; ch.combat_hide_ai = true; ch.combat_hide_loot = true;
      auto jh = encode(ch); auto dh = decode(jh);
      CHECK(dh.combat_hide_players && !dh.combat_hide_team && dh.combat_hide_ai && dh.combat_hide_loot && !dh.combat_hide_radar && encode(dh) == jh);
      auto jold = jh; jold.erase("combat_hide_players"); jold.erase("combat_hide_radar"); auto dold = decode(jold); CHECK(!dold.combat_hide_players && !dold.combat_hide_radar && dold.combat_hide_ai); }
    // ref ESP outline parity: defaults from ref Marathon.ini (on, px 2.51774, box 3, skel 0, dark colour).
    { Settings eo; CHECK(eo.esp_outline && eo.esp_outline_px == 2.51774f && eo.esp_box_outline_px == 3.f && eo.esp_skel_outline_px == 0.f && eo.esp_outline_color[3] == 1.f);
      eo.esp_skel_outline_px = 2.f; eo.esp_outline_px = 4.f; eo.esp_outline_color = {.1f, .1f, .1f, 1.f};
      auto jo = encode(eo); auto d_o = decode(jo); CHECK(encode(d_o) == jo && d_o.esp_skel_outline_px == 2.f && d_o.esp_outline_px == 4.f && d_o.esp_outline_color[0] == .1f);
      rejects([&]{ auto b = eo; b.esp_outline_px = 20.f; encode(b); }); rejects([&]{ auto b = eo; b.esp_outline_color[0] = 2.f; encode(b); });
      auto jold = jo; jold.erase("esp_outline"); jold.erase("esp_outline_px"); auto dold = decode(jold); CHECK(dold.esp_outline && dold.esp_outline_px == 2.51774f && dold.esp_skel_outline_px == 2.f); }
    // ref facing line: default off, length 1 m; round-trip and bounds.
    { Settings f; CHECK(!f.facing_enabled && f.facing_length == 1.f); f.facing_enabled = true; f.facing_length = 2.5f;
      auto jf = encode(f); auto df = decode(jf); CHECK(encode(df) == jf && df.facing_enabled && df.facing_length == 2.5f);
      rejects([&]{ auto b = f; b.facing_length = 0.1f; encode(b); }); rejects([&]{ auto b = f; b.facing_length = 9.f; encode(b); });
      auto jold = jf; jold.erase("facing_enabled"); jold.erase("facing_length"); auto dold = decode(jold); CHECK(!dold.facing_enabled && dold.facing_length == 1.f); }
    // ref native ESP icon pack names + ai_icons / interp / world marker defaults.
    CHECK(baseline::reficons::count == 65 && baseline::reficons::has("loot_weapon") && baseline::reficons::has("weapon_rifle") && baseline::reficons::has("monster_human") && baseline::reficons::has("world_extraction") && !baseline::reficons::has("nope"));
    { Settings x; CHECK(x.ai_icons && x.ai_icon_style == 0 && x.ai_icon_size == 18.4324f && !x.hide_team_esp);
      CHECK(x.esp_interp_enabled && x.esp_smooth_extra_ms == 0.f);
      CHECK(x.world_turret.enabled && x.world_turret.range == 61.f && !x.world_turret.distance && x.world_turret.names && x.world_turret.dot);
      CHECK(x.world_mine.enabled && x.world_mine.range == 28.f && x.world_mine.distance);
      CHECK(!x.world_bird.enabled && !x.world_bird.dot && x.world_bird.names && x.world_bird.range == 150.f);
      CHECK(x.world_exfil.enabled && x.world_exfil.range == 0.f && x.world_exfil.color[1] == .95f);
      CHECK(x.world_throwable.enabled && x.world_throwable.range == 80.f && x.world_throwable.radius && x.world_throwable.fuse);
      x.world_turret.enabled = false; x.world_turret.range = 120.f; x.ai_icon_size = 24.f; x.esp_smooth_extra_ms = 40.f;
      auto jx = encode(x); auto dx = decode(jx); CHECK(encode(dx) == jx && !dx.world_turret.enabled && dx.world_turret.range == 120.f && dx.ai_icon_size == 24.f && dx.esp_smooth_extra_ms == 40.f);
      rejects([&]{ auto b = x; b.ai_icon_size = 4.f; encode(b); }); rejects([&]{ auto b = x; b.world_mine.range = 5000.f; encode(b); }); rejects([&]{ auto b = x; b.world_bird.color[0] = 2.f; encode(b); });
      auto jold = jx; jold.erase("world_turret"); jold.erase("ai_icons"); jold.erase("esp_interp_enabled"); auto dold = decode(jold);
      CHECK(dold.world_turret.enabled && dold.world_turret.range == 61.f && dold.ai_icons && dold.esp_interp_enabled); }
    // Editable ref settings mirror: catalog-validated overrides, default fallback, JSON round-trip.
    { baseline::ui::REFOverrides ov; CHECK(ov.get("fps_cap") == "248" && ov.get("radar_shape") == "2" && !ov.overridden("fps_cap"));
      CHECK(ov.set("fps_cap", "200") && ov.overridden("fps_cap") && ov.get("fps_cap") == "200" && ov.values.size() == 1);
      CHECK(!ov.set("no_such_key", "1") && !ov.set("fps_cap", std::string(401, 'x')));
      CHECK(ov.set("radar_shape", "0")); auto jo = ov.save(); baseline::ui::REFOverrides ov2; ov2.load(jo);
      CHECK(ov2.values == ov.values && ov2.get("radar_shape") == "0" && ov2.get("fps_cap") == "200");
      CHECK(ov.set("fps_cap", "") && !ov.overridden("fps_cap") && ov.get("fps_cap") == "248");
      baseline::ui::REFOverrides bad; baseline::ui::REFOverrides::find("radar_shape"); auto jb = nlohmann::json::parse("{\"radar_shape\":\"1\",\"bogus\":\"2\",\"fps_cap\":5}"); bad.load(jb);
      CHECK(bad.values.size() == 1 && bad.get("radar_shape") == "1"); }
    // Editable mirror applied to UI/visual settings: valid overrides land, invalid/out-of-range ignored.
    { baseline::ui::Settings us; Settings vs; baseline::ui::REFOverrides ov;
      CHECK(ov.set("crosshair_enabled", "true") && ov.set("crosshair_size", "24") && ov.set("radar_shape", "0") && ov.set("radar_show_ai", "true"));
      CHECK(ov.set("fps_cap_enabled", "false") && ov.set("fps_cap", "200") && ov.set("combat_hide_ai", "true") && ov.set("combat_hide_friendly", "true"));
      CHECK(ov.set("esp_outline_enabled", "false") && ov.set("facing_enabled", "true") && ov.set("world_turret_range", "120") && ov.set("esp_behind_ui", "false"));
      CHECK(ov.set("radar_range", "abc") && ov.set("fps_cap", "abc") && ov.set("crosshair_size", "999")); // unparsable / out of range tolerated by set; apply ignores
      ov.set("fps_cap", "200"); ov.set("crosshair_size", "24");
      baseline::ui::apply_ref_overrides(ov, us, vs);
      CHECK(vs.crosshair_enabled && vs.crosshair_size == 24.f && vs.radar_shape == 0 && vs.radar_show_ai);
      CHECK(!us.fps_cap_enabled && us.fps_limit == 200 && vs.combat_hide_ai && vs.combat_hide_team && !vs.combat_hide_players);
      CHECK(!vs.esp_outline && vs.facing_enabled && vs.world_turret.range == 120.f && !vs.esp_behind_ui);
      CHECK(vs.radar_show_team && vs.radar_range == 30.0);
      CHECK(vs.esp_behind_ui == false); { Settings z; CHECK(z.esp_behind_ui); }
      auto jz = encode(Settings{}); auto dz = decode(jz); CHECK(dz.esp_behind_ui); }
    std::cout<<"PASS: fixture fields, missing data, loot filters, feature settings, virtual relay gating and bounds\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
