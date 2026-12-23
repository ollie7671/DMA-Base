#pragma once
// Applies the editable ref settings mirror (REFOverrides, ref-overrides.json) onto the GojiWare
// settings that already implement the matching ref feature (radar, crosshair, ESP outline, facing,
// combat hides, fps cap, hide mouse, hide UI out of game, ai icons, ESP interpolation, ESP
// behind-UI, world marker groups, radar/core ranges).  Unknown keys and unparsable or out-of-range
// values are ignored, so ref keys GojiWare does not implement yet stay harmless in the mirror.
#include "baseline/ui/settings.hpp"
#include "baseline/ui/ref_overrides.hpp"
#include "baseline/visuals/settings.hpp"
#include <cmath>
#include <cstdlib>

namespace baseline::ui {

inline bool ref_parse_bool(const std::string &s, bool &out) {
    if (s == "true" || s == "1") { out = true; return true; }
    if (s == "false" || s == "0") { out = false; return true; }
    return false;
}
inline bool ref_parse_number(const std::string &s, double &out) {
    if (s.empty()) return false;
    char *end = nullptr;
    const double v = std::strtod(s.c_str(), &end);
    if (end == s.c_str() || *end != '\0' || !std::isfinite(v)) return false;
    out = v;
    return true;
}

inline void apply_ref_overrides(const REFOverrides &ov, Settings &us, visuals::Settings &vs) {
    auto has = [&](const char *k) { return ov.values.count(k) != 0; };
    auto bool_set = [&](const char *k, bool &dst) {
        if (!has(k)) return;
        bool v;
        if (ref_parse_bool(ov.get(k), v)) dst = v;
    };
    auto num_set = [&](const char *k, double &dst, double lo, double hi) {
        if (!has(k)) return;
        double v;
        if (ref_parse_number(ov.get(k), v) && v >= lo && v <= hi) dst = v;
    };
    auto flt_set = [&](const char *k, float &dst, double lo, double hi) {
        if (!has(k)) return;
        double v;
        if (ref_parse_number(ov.get(k), v) && v >= lo && v <= hi) dst = static_cast<float>(v);
    };
    auto int_set = [&](const char *k, int &dst, int lo, int hi) {
        if (!has(k)) return;
        double v;
        if (ref_parse_number(ov.get(k), v) && v >= lo && v <= hi) dst = static_cast<int>(std::lround(v));
    };

    // ui::Settings
    bool_set("fps_cap_enabled", us.fps_cap_enabled);
    int_set("fps_cap", us.fps_limit, 30, 360);
    bool_set("hide_mouse_enabled", us.hide_mouse_enabled);
    int_set("hide_mouse_delay", us.hide_mouse_delay, 0, 60);
    bool_set("hide_ui_out_of_game", us.hide_ui_out_of_game);

    // visuals::Settings
    bool_set("radar_enabled", vs.radar);
    num_set("radar_range", vs.radar_range, 5, 1000);
    int_set("radar_shape", vs.radar_shape, 0, 2);
    int_set("radar_rotation", vs.radar_rotation, 0, 1);
    int_set("radar_grid_mode", vs.radar_grid, 0, 2);
    int_set("radar_grid_rings", vs.radar_grid_rings, 1, 6);
    int_set("radar_max_entities", vs.radar_max_entities, 1, 64);
    bool_set("radar_show_ai", vs.radar_show_ai);
    bool_set("radar_show_team", vs.radar_show_team);
    bool_set("radar_edge_clamp", vs.radar_edge_clamp);
    bool_set("crosshair_enabled", vs.crosshair_enabled);
    bool_set("crosshair_center_dot", vs.crosshair_center_dot);
    bool_set("crosshair_outline", vs.crosshair_outline);
    int_set("crosshair_style", vs.crosshair_style, 0, 2);
    flt_set("crosshair_size", vs.crosshair_size, 2, 100);
    flt_set("crosshair_gap", vs.crosshair_gap, 0, 50);
    flt_set("crosshair_thickness", vs.crosshair_thickness, 0.5, 10);
    flt_set("crosshair_opacity", vs.crosshair_opacity, 0, 1);
    flt_set("crosshair_outline_width", vs.crosshair_outline_width, 0.5, 5);
    bool_set("esp_outline_enabled", vs.esp_outline);
    flt_set("esp_outline_px", vs.esp_outline_px, 0, 10);
    flt_set("esp_box_outline_px", vs.esp_box_outline_px, 0, 10);
    flt_set("esp_skel_outline_px", vs.esp_skel_outline_px, 0, 10);
    bool_set("facing_enabled", vs.facing_enabled);
    flt_set("facing_length", vs.facing_length, 0.2f, 5);
    bool_set("combat_hide_players", vs.combat_hide_players);
    bool_set("combat_hide_friendly", vs.combat_hide_team);
    bool_set("combat_hide_ai", vs.combat_hide_ai);
    bool_set("combat_hide_loot", vs.combat_hide_loot);
    bool_set("combat_hide_radar", vs.combat_hide_radar);
    bool_set("ai_icons", vs.ai_icons);
    int_set("ai_icon_style", vs.ai_icon_style, 0, 2);
    flt_set("ai_icon_size", vs.ai_icon_size, 8, 48);
    bool_set("hide_team_esp", vs.hide_team_esp);
    bool_set("esp_interp_enabled", vs.esp_interp_enabled);
    flt_set("esp_smooth_extra_ms", vs.esp_smooth_extra_ms, 0, 250);
    bool_set("esp_behind_ui", vs.esp_behind_ui);
    bool_set("world_turret_enabled", vs.world_turret.enabled);
    flt_set("world_turret_range", vs.world_turret.range, 0, 1000);
    bool_set("world_mine_enabled", vs.world_mine.enabled);
    flt_set("world_mine_range", vs.world_mine.range, 0, 1000);
    bool_set("world_bird_enabled", vs.world_bird.enabled);
    flt_set("world_bird_range", vs.world_bird.range, 0, 1000);
    bool_set("world_exfil_enabled", vs.world_exfil.enabled);
    flt_set("world_exfil_range", vs.world_exfil.range, 0, 1000);
    bool_set("world_throwable_enabled", vs.world_throwable.enabled);
    flt_set("world_throwable_range", vs.world_throwable.range, 0, 1000);
}

} // namespace baseline::ui
