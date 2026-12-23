#include "ui.hpp"
#include "baseline/ui/ref_settings_catalog.hpp"
#include <cctype>
#include <filesystem>
#include <stdexcept>
#include <vector>

namespace goji {
namespace {
constexpr float x = 123, w = 443;
constexpr float rightX = 626, rightW = 387;

void dslider(const char *label, double &value, float lo, float hi, const char *fmt = "%.2f") {
    float f = static_cast<float>(value);
    if (ImGui::SliderFloat(label, &f, lo, hi, fmt)) value = std::clamp<double>(f, lo, hi);
}
void islider(const char *label, int &value, int lo, int hi, const char *fmt = "%d") {
    ImGui::SliderInt(label, &value, lo, hi, fmt);
}
std::vector<std::string> json_presets(const std::filesystem::path &dir) {
    std::vector<std::string> out;
    std::error_code ec;
    if (std::filesystem::exists(dir, ec))
        for (const auto &e : std::filesystem::directory_iterator(dir, ec))
            if (e.is_regular_file() && e.path().extension() == ".json" &&
                baseline::ui::valid_name(e.path().stem().string()))
                out.push_back(e.path().stem().string());
    std::sort(out.begin(), out.end());
    return out;
}
} // namespace

float page_scroll_max(int page) {
    // Bottom logical y of the content on each page (content region ends at 666).
    constexpr float bottom[] = {1610, 1846, 640, 640, 640};
    const float b = bottom[std::clamp(page, 0, page_count - 1)];
    return b > 666 ? b - 666 + 14 : 0.f;
}

void UI::content() {
    switch (state.page) {
    case 0:
        visual();
        break;
    case 1:
        aim();
        break;
    case 2:
        connection();
        break;
    case 3:
        settings();
        break;
    case 4:
        configs();
        break;
    }
}

void UI::lab() {
    auto &p = state.cfg();
    auto &rt = *state.runtime;
    auto &lab = p.aim;
    auto &c = lab.aim;
    card(102, 151, 485, 282, "Virtual controller", Icon::Aim);
    toggle("Virtual controller", c.enabled, 525, 178, 41, false);
    int bone = std::clamp(static_cast<int>(c.bone), 0, 6);
    combo("Selection", bone,
          {"Head", "Chest", "Pelvis", "Neck", "Right shoulder", "Left shoulder", "Closest"}, x, 231, w);
    c.bone = static_cast<baseline::aim::Bone>(bone);
    int priority = std::clamp(static_cast<int>(c.priority), 0, 1);
    combo("Priority", priority, {"Closest to center", "Nearest"}, x, 280, w);
    c.priority = static_cast<baseline::aim::Priority>(priority);
    combo("Activation", lab.activation, {"Hold", "Toggle", "Always"}, x, 329, w);
    key_bind("Local key", lab.key, x, 378, w, nullptr, nullptr, true);
    card(102, 451, 485, 189, "Filters", Icon::Sliders);
    toggle("Keep target lock", c.lock_target, x, 527, w);
    toggle("Visible only", c.require_visible, x, 570, w);
    toggle("Skip friendly", c.skip_friendly, x, 612, w);

    card(605, 151, 429, 489, "Reticle preview", Icon::Scan);
    if (tool("aim_more", Icon::Sliders, 1001, 178, "All controller / response / sensitivity settings"))
        ImGui::OpenPopup("Aim settings");
    right(970, 178, "Fixture", muted, 14);
    if (ImGui::BeginPopup("Aim settings")) {
        ImGui::SetNextWindowSize(ImVec2(360 * s, 520 * s), ImGuiCond_Appearing);
        ImGui::PushItemWidth(200 * s);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(accent), "VIRTUAL AIM LAB");
        ImGui::TextDisabled("Fixture preview here. The Aim page aims at live skeleton bones and the MAKCU output.");
        if (ImGui::CollapsingHeader("Selection and cones", ImGuiTreeNodeFlags_DefaultOpen)) {
            dslider("Acquisition cone (deg)", c.acquire_deg, .1f, 45, "%.1f");
            c.release_deg = std::max(c.release_deg, c.acquire_deg);
            dslider("Release cone (deg)", c.release_deg, static_cast<float>(c.acquire_deg), 60, "%.1f");
            dslider("Dead zone (deg)", c.deadzone_deg, 0, static_cast<float>(c.acquire_deg), "%.3f");
            dslider("Maximum range", c.max_distance, 1, 200, "%.0f");
        }
        if (ImGui::CollapsingHeader("Response", ImGuiTreeNodeFlags_DefaultOpen)) {
            dslider("Smoothing X half-life (ms)", c.half_life_ms, 0, 500, "%.0f");
            dslider("Smoothing Y half-life (ms)", c.half_life_y_ms, 0, 500, "%.0f");
            dslider("Strength", c.strength, 0, 1, "%.2f");
            dslider("Speed X (deg/s)", c.max_speed_deg_s, 1, 720, "%.0f");
            dslider("Speed Y (deg/s)", c.max_speed_y_deg_s, 1, 720, "%.0f");
            dslider("Acceleration limit (deg/s2)", c.max_accel_deg_s2, 1, 10000, "%.0f");
            islider("Counts / tick", c.max_counts, 1, 512);
            dslider("Stale threshold (ms)", c.stale_ms, 1, 1000, "%.0f");
            ImGui::Checkbox("Target motion prediction", &c.predict);
            dslider("Prediction lead (ms)", c.predict_ms, 0, 250, "%.0f");
            dslider("Prediction smoothing", c.predict_smoothing, 0, 1, "%.2f");
        }
        if (ImGui::CollapsingHeader("ABCurves movement", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Aim at live skeleton (Aim page)", &lab.live_aim);
            ImGui::Checkbox("ABCurves shaping", &lab.abc_enabled);
            dslider("Curve (arc)", lab.abc_curve, 0, 1, "%.2f");
            dslider("Smoothing", lab.abc_smoothing, 0, 1, "%.2f");
            ImGui::Checkbox("Link strength to Response strength", &lab.abc_link_strength);
            if (lab.abc_link_strength)
                dslider("Strength (linked)", c.strength, 0, 1, "%.2f");
            else
                dslider("Strength", lab.abc_strength, .05f, 3, "%.2f");
            dslider("Jitter", lab.abc_jitter, 0, 1, "%.2f");
            ImGui::TextDisabled("Customisable per aim preset; 0 curve = straight move.");
        }
        if (ImGui::CollapsingHeader("Sensitivity calibration", ImGuiTreeNodeFlags_DefaultOpen)) {
            islider("DPI", c.dpi, 100, 6400);
            dslider("Hip sensitivity (cm / 360)", c.hip_cm360, 1, 150, "%.1f");
            dslider("ADS sensitivity (cm / 360)", c.ads_cm360, 1, 150, "%.1f");
            dslider("Vertical ratio", c.vertical_ratio, .1f, 3, "%.2f");
            ImGui::Checkbox("Invert vertical counts", &c.invert_y);
            dslider("Hip camera FOV", lab.hip_fov, 30, 140, "%.0f");
            dslider("ADS camera FOV", lab.ads_fov, 10, 140, "%.0f");
        }
        if (ImGui::CollapsingHeader("Simulation", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Moving targets", &rt.aim_sim.moving);
            ImGui::SameLine();
            ImGui::Checkbox("Simulated ADS", &rt.ads);
            ImGui::Checkbox("Occlude target 1", &rt.aim_sim.occluded);
            ImGui::SameLine();
            ImGui::Checkbox("Missing selected bone", &rt.aim_sim.missing_bone);
            ImGui::Checkbox("Stale scene", &rt.aim_sim.stale);
            if (ImGui::Button("Reset camera")) {
                rt.aim_sim.reset();
                rt.aim_latched = false;
            }
            ImGui::SameLine();
            if (ImGui::Button("Copy virtual report")) {
                auto j = baseline::aim::encode(lab);
                j["mode"] = "synthetic only";
                j["status"] = baseline::aim::status_name(rt.aim_sim.output.status);
                j["target"] = rt.aim_sim.output.target;
                j["error_deg"] = rt.aim_sim.output.error.angle;
                j["frame_counts"] = {rt.aim_sim.frame_dx, rt.aim_sim.frame_dy};
                j["ticks"] = rt.aim_sim.ticks;
                j["device_output"] = false;
                ImGui::SetClipboardText(j.dump(2).c_str());
            }
            ImGui::Text("%s | target %llu | %s", baseline::aim::status_name(rt.aim_sim.output.status),
                        static_cast<unsigned long long>(rt.aim_sim.output.target),
                        baseline::aim::bone_name(rt.aim_sim.output.bone));
        }
        if (ImGui::CollapsingHeader("Aim presets")) {
            ImGui::InputText("Name##aim", rt.aim_name, sizeof(rt.aim_name));
            if (ImGui::Button("Save / replace##aim")) try {
                rt.save_aim(p, rt.aim_name);
            } catch (const std::exception &e) { rt.notice = e.what(); }
            ImGui::SameLine();
            if (ImGui::Button("Load##aim")) try {
                rt.load_aim(p, rt.aim_name);
            } catch (const std::exception &e) { rt.notice = e.what(); }
            ImGui::TextDisabled("%s", rt.notice.c_str());
        }
        ImGui::PopItemWidth();
        ImGui::EndPopup();
    }

    // Live fixture simulation drawn inside the reticle preview (advanced once per frame in main).
    const auto &sim = rt.aim_sim;
    fill(625, 222, 389, 205, rgb(10, 13, 19), 9);
    for (int j = -7; j <= 7; ++j)
        stroke(820 + j * 25, 230, 820 + j * 25, 418, alpha(muted, 22));
    for (int j = -3; j <= 3; ++j)
        stroke(634, 324 + j * 25, 1004, 324 + j * 25, alpha(muted, 22));
    if (lab.fov_circle) {
        float r = static_cast<float>(baseline::aim::ring_radius(sim.camera, c.acquire_deg));
        d->AddCircleFilled(pt(820, 324), r * s, alpha(accent, 15), 80);
        d->AddCircle(pt(820, 324), r * s, alpha(accent, 190), 80, 1.5f * s);
    }
    auto projected = [&](baseline::aim::Vec3 v) -> std::optional<ImVec2> {
        auto m = baseline::aim::measure(sim.camera, v);
        if (!m) return {};
        return ImVec2(625.f + static_cast<float>(m->x), 222.f + static_cast<float>(m->y));
    };
    const auto bg = sim.scene(c);
    const std::array<std::array<unsigned, 2>, 5> edges = {{{0, 3}, {3, 1}, {1, 2}, {3, 4}, {3, 5}}};
    for (const auto &t : bg.targets) {
        std::array<std::optional<ImVec2>, baseline::aim::bone_count> pts;
        for (unsigned b = 0; b < baseline::aim::bone_count; ++b)
            if (t.bones[b]) pts[b] = projected(*t.bones[b]);
        const Color tc = t.friendly ? rgb(111, 138, 150)
                                    : t.visible ? accent : rgb(110, 75, 100);
        for (const auto &edge : edges)
            if (pts[edge[0]] && pts[edge[1]])
                stroke(pts[edge[0]]->x, pts[edge[0]]->y, pts[edge[1]]->x, pts[edge[1]]->y, tc, 2);
        for (unsigned b = 0; b < baseline::aim::bone_count; ++b) {
            if (!pts[b]) continue;
            const bool selected = t.id == sim.output.target && b == static_cast<unsigned>(sim.output.bone);
            dot(pts[b]->x, pts[b]->y, selected ? 4.f : 2.f, tc);
            if (b == 0) {
                const std::string label = t.friendly ? "Friendly" : "T" + std::to_string(t.id);
                if (t.friendly)
                    text(pts[b]->x - 9, pts[b]->y - 18, label.c_str(), tc, 13, normal, 1);
                else
                    text(pts[b]->x + 9, pts[b]->y - 18 - (t.id % 2) * 14, label.c_str(), tc, 13);
            }
            if (selected) {
                d->AddCircle(pt(pts[b]->x, pts[b]->y), 8 * s, white, 24, 1.5f * s);
                if (lab.snaplines)
                    stroke(820, 324, pts[b]->x, pts[b]->y, alpha(rose, 175), 1.5f);
            }
        }
    }
    if (c.predict && sim.output.target) {
        // Predicted aim point (where the controller is actually aiming): hollow amber cross.
        const auto &aimed = sim.aimed_scene();
        const auto bi = static_cast<unsigned>(sim.output.bone);
        for (const auto &t : aimed.targets) {
            if (t.id != sim.output.target || bi >= baseline::aim::bone_count || !t.bones[bi]) continue;
            if (auto p = projected(*t.bones[bi])) {
                const Color pc = rgb(255, 196, 84);
                d->AddCircle(pt(p->x, p->y), 6 * s, pc, 20, 1.5f * s);
                stroke(p->x - 4, p->y, p->x + 4, p->y, pc, 1.2f);
                stroke(p->x, p->y - 4, p->x, p->y + 4, pc, 1.2f);
            }
        }
    }
    dot(820, 324, 3, white);
    glyph(Icon::Aim, 820, 324, 26, c.enabled ? accent : white);
    text(820, 412, baseline::aim::status_name(sim.output.status), muted, 12, bold, .5f);
    toggle("FOV circle", lab.fov_circle, rightX, 462, rightW);
    toggle("Snaplines", lab.snaplines, rightX, 507, rightW);
    float cone = static_cast<float>(c.acquire_deg);
    slider("Field of view", cone, 1, 45, 1, "%.0f deg", rightX, 554, rightW);
    if (cone != static_cast<float>(c.acquire_deg)) {
        c.acquire_deg = cone;
        c.release_deg = std::max(c.release_deg, c.acquire_deg);
        c.deadzone_deg = std::min(c.deadzone_deg, c.acquire_deg);
    }
    float smooth = static_cast<float>(c.strength) * 100.f;
    slider("Smoothing", smooth, 0, 100, 1, "%.0f%%", rightX, 601, rightW);
    if (smooth != static_cast<float>(c.strength) * 100.f) c.strength = smooth / 100.0;
}

// Main-menu aimbot page: every aim controller option in one scrollable place.
// The controller itself is shared with the Virtual aim lab; "Aim at live skeleton"
// switches the output from the fixture scene to the snapshot's 14-joint entity.
void UI::aim() {
    auto &p = state.cfg();
    auto &rt = *state.runtime;
    auto &lab = p.aim;
    auto &c = lab.aim;
    constexpr float lx = 123, lw = 443, rx = 626, rw = 387;
    auto dslider_at = [&](const char *label, double &value, float lo, float hi, float step, const char *fmt,
                          float x, float cy, float w) {
        float f = static_cast<float>(value);
        slider(label, f, lo, hi, step, fmt, x, cy, w);
        value = std::clamp<double>(f, lo, hi);
    };
    auto islider_at = [&](const char *label, int &value, int lo, int hi, float x, float cy, float w) {
        slider_num(label, value, lo, hi, 1, "%.0f", x, cy, w);
    };

    card(102, 151, 485, 322, "Aim control", Icon::Aim);
    toggle("Enable aimbot", c.enabled, lx, 232, lw);
    toggle("Aim at live skeleton", lab.live_aim, lx, 278, lw);
    tip("Off: synthetic fixture scene (Virtual aim lab). On: the snapshot's 14-joint skeleton entity.");
    combo("Activation", lab.activation, {"Hold", "Toggle", "Always"}, lx, 326, lw);
    key_bind("Local key", lab.key, lx, 374, lw, nullptr, nullptr, true);
    int bone = std::clamp(static_cast<int>(c.bone), 0, 6);
    combo("Target bone", bone,
          {"Head", "Chest", "Pelvis", "Neck", "Right shoulder", "Left shoulder", "Closest"}, lx, 422, lw);
    c.bone = static_cast<baseline::aim::Bone>(bone);

    card(102, 487, 485, 380, "Cones & filters", Icon::Sliders);
    dslider_at("Cone (deg)", c.acquire_deg, 1, 45, 0.1f, "%.1f", lx, 568, lw);
    c.release_deg = std::max(c.release_deg, c.acquire_deg);
    c.deadzone_deg = std::min(c.deadzone_deg, c.acquire_deg);
    dslider_at("Release cone (deg)", c.release_deg, static_cast<float>(c.acquire_deg), 60, 0.5f, "%.1f", lx, 612, lw);
    dslider_at("Max distance", c.max_distance, 1, 200, 1.f, "%.0f", lx, 656, lw);
    toggle("Keep target lock", c.lock_target, lx, 700, lw);
    toggle("Visible only", c.require_visible, lx, 736, lw);
    toggle("Skip friendly", c.skip_friendly, lx, 772, lw);
    toggle("Invert vertical", c.invert_y, lx, 808, lw);
    toggle("FOV circle on overlay", lab.fov_circle, lx, 844, lw);
    tip("Draw the aimbot acquire / release cones around the screen centre on the overlay");

    card(102, 877, 485, 572, "Response", Icon::Pulse);
    dslider_at("Half-life X (ms)", c.half_life_ms, 0, 500, 1.f, "%.0f", lx, 958, lw);
    dslider_at("Half-life Y (ms)", c.half_life_y_ms, 0, 500, 1.f, "%.0f", lx, 1002, lw);
    dslider_at("Strength", c.strength, 0, 1, 0.01f, "%.2f", lx, 1046, lw);
    dslider_at("Speed X (deg/s)", c.max_speed_deg_s, 1, 720, 1.f, "%.0f", lx, 1090, lw);
    dslider_at("Speed Y (deg/s)", c.max_speed_y_deg_s, 1, 720, 1.f, "%.0f", lx, 1134, lw);
    dslider_at("Accel limit (deg/s2)", c.max_accel_deg_s2, 1, 10000, 10.f, "%.0f", lx, 1178, lw);
    islider_at("Counts / tick", c.max_counts, 1, 512, lx, 1222, lw);
    dslider_at("Stale threshold (ms)", c.stale_ms, 1, 1000, 1.f, "%.0f", lx, 1266, lw);
    toggle("Target motion prediction", c.predict, lx, 1312, lw);
    dslider_at("Prediction lead (ms)", c.predict_ms, 0, 250, 1.f, "%.0f", lx, 1356, lw);
    dslider_at("Prediction smoothing", c.predict_smoothing, 0, 1, 0.01f, "%.2f", lx, 1400, lw);
    tip("Extrapolates moving targets by their estimated velocity for the lead time (plus snapshot age).");
    if (c.predict) {
        const auto &ls = rt.aim_sim;
        const double spd = lab.live_aim ? (rt.live_scene_ok && rt.live_output.target ? rt.live_predictor.speed(rt.live_output.target) : 0.0)
                                        : (ls.output.target ? ls.predicted_speed() : 0.0);
        char buf[64];
        std::snprintf(buf, sizeof(buf), "lead %.0f ms | target %.1f m/s", c.predict_ms, spd);
        text(lx, 1428, buf, muted, 12);
    }

    // ref triggerbot parity (trigger_* defaults): live aim Scene only; fires when a target bone is
    // inside hit_radius_px of the screen centre within max_distance / FOV after reaction_time.
    card(102, 1461, 485, 432, "Triggerbot (ref)", Icon::Aim);
    toggle("Triggerbot enabled", lab.trigger.enabled, lx, 1508, lw);
    key_bind("Trigger key", lab.trigger.key, lx, 1552, lw, nullptr, nullptr, true);
    toggle("Always on", lab.trigger.always_on, lx, 1596, lw * 0.5f);
    toggle("Continuous fire", lab.trigger.continuous_fire, lx + lw * 0.5f, 1596, lw * 0.5f);
    dslider_at("Hit radius (px)", lab.trigger.hit_radius_px, 0.5, 50, 0.5f, "%.1f", lx, 1640, lw);
    dslider_at("Max distance (m)", lab.trigger.max_distance, 1, 300, 1.f, "%.0f", lx, 1680, lw);
    { double v = lab.trigger.reaction_time_s * 1000.0; dslider_at("Reaction time (ms)", v, 0, 500, 1.f, "%.0f", lx, 1720, lw); lab.trigger.reaction_time_s = v / 1000.0; }
    { double v = lab.trigger.fire_delay_s * 1000.0; dslider_at("Fire delay (ms)", v, 0, 200, 1.f, "%.0f", lx, 1760, lw); lab.trigger.fire_delay_s = v / 1000.0; }
    toggle("Use FOV gate", lab.trigger.use_fov, lx, 1802, lw * 0.5f);
    toggle("Zoom FOV", lab.trigger.zoom_fov, lx + lw * 0.5f, 1802, lw * 0.5f);
    dslider_at("FOV (deg)", lab.trigger.fov_deg, 1, 90, 0.5f, "%.0f", lx, 1840, lw);
    if (lab.live_aim && lab.trigger.enabled)
        text(lx, 1878, rt.trigger_out.on_target ? (rt.trigger_out.fire ? "TRIGGER: fire" : "TRIGGER: on target") : "TRIGGER: searching",
             rt.trigger_out.on_target ? accent : muted, 12);

    card(605, 151, 429, 260, "Live scene & status", Icon::Scan);
    auto live_status = [&]() -> std::pair<const char *, Color> {
        if (!lab.live_aim) return {"Live aim off (fixture scene)", muted};
        if (!rt.snapshot) return {"No snapshot yet", muted};
        if (!rt.snapshot->world_ready) return {"World not ready (camera not read)", muted};
        if (!rt.live_scene_ok) return {"No 14-joint skeleton entity", rose};
        if (!c.enabled) return {"Controller disabled", muted};
        return {baseline::aim::status_name(rt.live_output.status),
                rt.live_output.status == baseline::aim::Status::Tracking ? accent : white};
    };
    {
        const auto st = live_status();
        text(rx, 232, "Live state", label, 15);
        right(rx + rw, 232, st.first, st.second, 14, bold);
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%d entities | %.1f deg FOV",
                      rt.snapshot ? static_cast<int>(rt.snapshot->entities.size()) : 0, rt.live_fov_deg);
        text(rx, 270, "Snapshot", label, 15);
        right(rx + rw, 270, buf, white, 13, bold);
        std::snprintf(buf, sizeof(buf), "%+d,%+d | %d ms ticks", rt.live_frame_dx, rt.live_frame_dy, rt.live_frame_ticks);
        text(rx, 308, "Live tick report", label, 15);
        right(rx + rw, 308, lab.live_aim && rt.live_scene_ok && c.enabled ? buf : "-", white, 13, bold);
        std::snprintf(buf, sizeof(buf), "target %llu | %s", static_cast<unsigned long long>(rt.live_output.target),
                      baseline::aim::bone_name(rt.live_output.bone));
        text(rx, 346, "Target", label, 15);
        right(rx + rw, 346, lab.live_aim && rt.live_scene_ok && c.enabled ? buf : "-", white, 13, bold);
        std::snprintf(buf, sizeof(buf), "%.2f deg | %llu live ticks", rt.live_output.error.angle, rt.live_ticks);
        text(rx, 384, "Angular error", label, 15);
        right(rx + rw, 384, lab.live_aim && rt.live_scene_ok && c.enabled ? buf : "-", white, 13, bold);
    }

    card(605, 425, 429, 300, "Calibration", Icon::Sliders);
    islider_at("DPI", c.dpi, 100, 6400, rx, 506, rw);
    dslider_at("Hip cm / 360", c.hip_cm360, 1, 150, 0.5f, "%.1f", rx, 550, rw);
    dslider_at("ADS cm / 360", c.ads_cm360, 1, 150, 0.5f, "%.1f", rx, 594, rw);
    dslider_at("Vertical ratio", c.vertical_ratio, 0.1f, 3, 0.01f, "%.2f", rx, 638, rw);
    dslider_at("Hip camera FOV", lab.hip_fov, 30, 140, 1.f, "%.0f", rx, 682, rw);

    card(605, 739, 429, 368, "ABCurves movement", Icon::Pulse);
    toggle("ABCurves shaping", lab.abc_enabled, rx, 820, rw);
    toggle("Strength linked to Response", lab.abc_link_strength, rx, 862, rw);
    dslider_at("Curve (arc)", lab.abc_curve, 0, 1, 0.01f, "%.2f", rx, 904, rw);
    dslider_at("Smoothing", lab.abc_smoothing, 0, 1, 0.01f, "%.2f", rx, 946, rw);
    if (lab.abc_link_strength)
        dslider_at("Strength (linked to Response)", c.strength, 0, 1, 0.01f, "%.2f", rx, 988, rw);
    else
        dslider_at("Strength", lab.abc_strength, 0.05f, 3, 0.01f, "%.2f", rx, 988, rw);
    dslider_at("Jitter", lab.abc_jitter, 0, 1, 0.01f, "%.2f", rx, 1030, rw);
    {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "real reports seen: %d / 256 window", rt.abc_history_ready());
        text(rx, 1064, buf, rt.abc_hist_prepared ? accent : muted, 12, bold);
    }

    card(605, 1120, 429, 230, "Output", Icon::Plug);
#ifdef GOJI_HAVE_MAKCU
    {
        const bool conn = rt.abc_makcu.connected();
        text(rx, 1189, "MAKCU", label, 15);
        right(rx + rw, 1189, rt.makcu_status.c_str(), conn ? accent : muted, 13, bold);
        if (button(conn ? "Disconnect" : "Connect MAKCU", rx, 1235, 165))
            conn ? rt.makcu_disconnect() : rt.makcu_connect(rt.makcu_port);
        if (button("Test move (+10,+10)", rx + 175, 1235, 205)) rt.makcu_test_move();
        char buf[160];
        if (conn)
            std::snprintf(buf, sizeof(buf), "MAKCU output active | %llu moves | %llu failed",
                          rt.makcu_moves, rt.makcu_move_fail);
        else
            std::snprintf(buf, sizeof(buf), "Not connected: dry-run only. Connect MAKCU or set COM port on Connection.");
        text(rx, 1275, buf, conn ? accent : rose, 12, bold);
        std::snprintf(buf, sizeof(buf), "last %+d,%+d | sent %llu | dry events %zu", rt.abc_last_dx, rt.abc_last_dy,
                      static_cast<unsigned long long>(rt.abc_sent), rt.abc_dry.events.size());
        text(rx, 1301, buf, muted, 12);
        text(rx, 1325, rt.notice.c_str(), muted, 12);
    }
#else
    text(rx, 1197, "Output", label, 15);
    right(rx + rw, 1197, "Dry-run only", muted, 13, bold);
#endif

    // ---- ABCurves visualizer: live controller intent vs rendered output trail + magnitude ----
    {
        constexpr float vx = 102, vy = 1466, vw = 932, vh = 380;
        card(vx, vy, vw, vh, "ABCurves visualizer", Icon::Pulse);
        constexpr float px0 = vx + 22, py0 = vy + 78, pw = 560, ph = 200;
        constexpr float mx0 = px0, my0 = vy + 302, mw = pw, mh = 48;
        fill(px0, py0, pw, ph, rgb(10, 13, 19), 8);
        border(px0, py0, pw, ph, line, 8);
        fill(mx0, my0, mw, mh, rgb(10, 13, 19), 6);
        border(mx0, my0, mw, mh, line, 6);
        text(px0, vy + 67, "Motion trail - rose: controller intent, cyan: ABCurves output (last 192 shaped ticks)", muted, 11);
        text(px0, vy + 289, "Magnitude per tick (counts) - rose: intent, cyan: output", muted, 11);
        for (int g = 1; g < 10; ++g)
            if (g != 5) stroke(px0 + g * pw / 10, py0 + 2, px0 + g * pw / 10, py0 + ph - 2, alpha(muted, 20), 1);
        for (int g = 1; g < 4; ++g) stroke(px0 + 2, py0 + g * ph / 4, px0 + pw - 2, py0 + g * ph / 4, alpha(muted, 20), 1);
        stroke(px0 + pw / 2, py0 + 2, px0 + pw / 2, py0 + ph - 2, alpha(muted, 55), 1);
        stroke(px0 + 2, py0 + ph / 2, px0 + pw - 2, py0 + ph / 2, alpha(muted, 55), 1);

        const auto &sim = rt.aim_sim;
        const std::size_t ring_n = rt.abc_trace.size();
        const std::size_t count = static_cast<std::size_t>(std::min<std::uint64_t>(192, rt.abc_trace_total));
        std::vector<ImVec2> ti, to;
        ti.reserve(count); to.reserve(count);
        float ax = 0, ay = 0, bx = 0, by = 0;
        float minx = 0, maxx = 0, miny = 0, maxy = 0;
        double sum_in = 0, sum_out = 0, peak_in = 0, peak_out = 0;
        float last_ix = 0, last_iy = 0, last_ox = 0, last_oy = 0;
        for (std::size_t k = 0; k < count; ++k) {
            const auto &sm = rt.abc_trace[(rt.abc_trace_pos + ring_n - count + k) % ring_n];
            ax += sm.in_x; ay += sm.in_y; bx += sm.out_x; by += sm.out_y;
            ti.emplace_back(ax, ay); to.emplace_back(bx, by);
            minx = std::min({minx, ax, bx}); maxx = std::max({maxx, ax, bx});
            miny = std::min({miny, ay, by}); maxy = std::max({maxy, ay, by});
            const double mi = std::hypot(sm.in_x, sm.in_y), mo = std::hypot(sm.out_x, sm.out_y);
            sum_in += mi; sum_out += mo;
            peak_in = std::max(peak_in, mi); peak_out = std::max(peak_out, mo);
            last_ix = sm.in_x; last_iy = sm.in_y; last_ox = sm.out_x; last_oy = sm.out_y;
        }
        if (count == 0) {
            center(px0 + pw * 0.5f, py0 + ph * 0.5f - 8, "No shaped ticks yet", muted, 14, bold);
            center(px0 + pw * 0.5f, py0 + ph * 0.5f + 12,
                   lab.abc_enabled ? "Aim at a target to stream shaped mouse reports"
                                   : "Enable ABCurves shaping to stream shaped mouse reports", muted, 12);
        } else {
            const float spanx = std::max(maxx - minx, 12.f), spany = std::max(maxy - miny, 12.f);
            const float sc = std::min((pw - 28.f) / spanx, (ph - 28.f) / spany);
            const float cx = (minx + maxx) * 0.5f, cy = (miny + maxy) * 0.5f;
            auto map = [&](ImVec2 v) {
                return ImVec2(px0 + pw * 0.5f + (v.x - cx) * sc, py0 + ph * 0.5f + (v.y - cy) * sc);
            };
            const Color ci = alpha(rose, 200), co = accent;
            for (std::size_t k = 1; k < count; ++k) {
                const auto a = map(ti[k - 1]), b = map(ti[k]);
                stroke(a.x, a.y, b.x, b.y, ci, 1.6f);
            }
            for (std::size_t k = 1; k < count; ++k) {
                const auto a = map(to[k - 1]), b = map(to[k]);
                stroke(a.x, a.y, b.x, b.y, co, 2.2f);
            }
            const auto pe = map(ti.back());
            dot(pe.x, pe.y, 2.6f, ci);
            const auto qe = map(to.back());
            dot(qe.x, qe.y, 3.4f, co);
            // Magnitude strip: the last min(count, 128) ticks.
            const std::size_t bars = std::min<std::size_t>(count, 128);
            const double peak = std::max({peak_in, peak_out, 1.0});
            ImVec2 prev_i{}, prev_o{};
            for (std::size_t k = 0; k < bars; ++k) {
                const auto &sm = rt.abc_trace[(rt.abc_trace_pos + ring_n - bars + k) % ring_n];
                const float xk = mx0 + 4 + (mw - 8) * (static_cast<float>(k) + 0.5f) / static_cast<float>(bars);
                const ImVec2 pi{xk, my0 + mh - 4 - static_cast<float>(std::hypot(sm.in_x, sm.in_y) / peak) * (mh - 8)};
                const ImVec2 po{xk, my0 + mh - 4 - static_cast<float>(std::hypot(sm.out_x, sm.out_y) / peak) * (mh - 8)};
                if (k > 0) {
                    stroke(prev_i.x, prev_i.y, pi.x, pi.y, alpha(rose, 170), 1.2f);
                    stroke(prev_o.x, prev_o.y, po.x, po.y, accent, 1.6f);
                }
                prev_i = pi; prev_o = po;
            }
        }

        // Right column telemetry.
        const float tx = vx + 604, tw = vw - 604 - 22;
        float ty = vy + 78;
        auto row = [&](const char *name, const char *value, Color vc) {
            text(tx, ty, name, muted, 12);
            right(tx + tw, ty, value, vc, 12, bold);
            ty += 25;
        };
        char b1[96];
        if (!lab.abc_enabled)
            row("Shaping", "off", muted);
        else if (!rt.abc_ready)
            row("Shaping", "model missing", rose);
        else if (!rt.abc_hist_prepared)
            row("Shaping", "collecting history", white);
        else if (rt.abc_motion && rt.abc_motion->active())
            row("Shaping", "streaming", accent);
        else
            row("Shaping", "idle (no aim ticks)", muted);
        const double eff = lab.abc_link_strength ? c.strength : lab.abc_strength;
        std::snprintf(b1, sizeof(b1), "%.2f (%s)", eff, lab.abc_link_strength ? "linked to Response" : "independent");
        row("Effective strength", b1, lab.abc_link_strength ? accent : white);
        std::snprintf(b1, sizeof(b1), "%.2f / %.2f", lab.abc_curve, lab.abc_smoothing);
        row("Curve (arc) / smoothing", b1, white);
        std::snprintf(b1, sizeof(b1), "%.2f", lab.abc_jitter);
        row("Jitter", b1, white);
        if (sum_in > 1e-6) {
            std::snprintf(b1, sizeof(b1), "%.2f", sum_out / sum_in);
            row("Gain (output / intent)", b1, white);
        } else {
            row("Gain (output / intent)", "-", muted);
        }
        std::snprintf(b1, sizeof(b1), "%+.1f, %+.1f", last_ix, last_iy);
        row("Last intent (counts)", b1, white);
        std::snprintf(b1, sizeof(b1), "%+.1f, %+.1f", last_ox, last_oy);
        row("Last output (counts)", b1, accent);
        std::snprintf(b1, sizeof(b1), "%.0f / %.0f", peak_in, peak_out);
        row("Peak intent / output", b1, white);
        if (c.predict) {
            std::snprintf(b1, sizeof(b1), "on | %.0f ms | smooth %.2f", c.predict_ms, c.predict_smoothing);
            row("Prediction", b1, accent);
        } else {
            row("Prediction", "off", muted);
        }
        double tspeed = 0, tlead = 0;
        bool tracked = false;
        if (lab.live_aim) {
            if (rt.live_scene_ok && rt.live_output.target) {
                tspeed = rt.live_predictor.speed(rt.live_output.target);
                tlead = rt.live_predictor.lead(rt.live_output.target);
                tracked = true;
            }
        } else if (sim.output.target) {
            tspeed = sim.predicted_speed();
            tlead = sim.predicted_lead();
            tracked = true;
        }
        if (tracked && c.predict) {
            std::snprintf(b1, sizeof(b1), "%.1f m/s | lead %.2f m", tspeed, tlead);
            row("Tracked target motion", b1, white);
        } else {
            row("Tracked target motion", "-", muted);
        }
        std::snprintf(b1, sizeof(b1), "%d / 256 | trace %llu ticks", rt.abc_history_ready(),
                      static_cast<unsigned long long>(rt.abc_trace_total));
        row("History window", b1, white);
        text(vx + 22, vy + 362, rt.notice.empty() ? "ABCurves shapes the smooth controller intent into physical mouse reports." : rt.notice.c_str(), muted, 12);
    }
}
// Configs page: auto-save toggle, named config save / load / delete and share / import as JSON.
void UI::configs() {
    auto &p = state.cfg();
    auto &rt = *state.runtime;
    static char cfg_name[49] = {};
    static char cfg_share[16384] = {};
    constexpr float lx = 102, lw = 485, rx = 605, rw = 429;
    card(lx, 151, lw, 190, "Auto save", Icon::Layers);
    toggle("Auto save loot config", rt.auto_save_enabled, lx + 21, 228, lw - 42);
    tip("Automatically save loot selections, favourites, colours and filters and reload them at startup");
    text(lx + 21, 278, rt.auto_save_enabled ? "On - loot catalogue changes are saved automatically and loaded at startup."
                                            : "Off - changes are kept for this session only. Use Save current to keep them.", muted, 13);
    text(lx + 21, 308, rt.auto_save_enabled ? "Remembered in %LOCALAPPDATA%\\DMA-Base\\loot-config.json"
                                            : "Nothing is written to loot-config.json while auto save is off.", muted, 12);

    card(lx, 359, lw, 300, "Saved configs", Icon::File);
    ImGui::SetCursorScreenPos(pt(lx + 21, 436));
    ImGui::SetNextItemWidth(290 * s);
    ImGui::InputTextWithHint("##cfg_name", "Config name...", cfg_name, sizeof cfg_name);
    if (button("Save current", lx + 333, 454, 132))
        try { rt.save_named_config(p, cfg_name); } catch (const std::exception &e) { rt.notice = e.what(); }
    const auto names = rt.named_configs();
    if (names.empty()) text(lx + 21, 502, "No saved configs yet - type a name and press Save current.", muted, 13);
    int row = 0;
    for (const auto &n : names) {
        if (row >= 4) break;
        const float y = 506 + row * 34;
        ImGui::PushID(row);
        text(lx + 21, y, n.c_str(), white, 14, bold);
        if (button("Load", lx + 292, y, 66)) try { rt.load_named_config(p, n); } catch (const std::exception &e) { rt.notice = e.what(); }
        if (button("Delete", lx + 372, y, 82)) try { rt.delete_named_config(n); } catch (const std::exception &e) { rt.notice = e.what(); }
        ImGui::PopID();
        ++row;
    }
    if (names.size() > 4) {
        char more[64];
        std::snprintf(more, sizeof(more), "+%zu more in %%LOCALAPPDATA%%\\DMA-Base\\configs", names.size() - 4);
        text(lx + 21, 640, more, muted, 11);
    } else {
        text(lx + 21, 640, rt.notice.c_str(), muted, 12);
    }

    card(rx, 151, rw, 489, "Share / import", Icon::Plug);
    text(rx + 21, 226, "A config = interface settings + visuals (incl. loot catalogue,", muted, 12);
    text(rx + 21, 246, "favourites, colours) + aim settings. Copy the JSON to share it;", muted, 12);
    text(rx + 21, 266, "paste a shared JSON here and import.", muted, 12);
    ImGui::SetCursorScreenPos(pt(rx + 21, 288));
    ImGui::InputTextMultiline("##cfg_share", cfg_share, sizeof cfg_share, ImVec2(385 * s, 196 * s));
    if (button("Copy current config", rx + 21, 530, 187))
        try { rt.copy_config_to_clipboard(p); } catch (const std::exception &e) { rt.notice = e.what(); }
    if (button("Paste from clipboard", rx + 218, 530, 187)) {
        if (const char *cb = ImGui::GetClipboardText(); cb && *cb) {
            std::strncpy(cfg_share, cb, sizeof cfg_share - 1);
            cfg_share[sizeof cfg_share - 1] = 0;
            rt.notice = "Pasted from clipboard - press Import from text";
        } else {
            rt.notice = "Clipboard is empty";
        }
    }
    if (button("Import from text", rx + 21, 572, 187))
        try { rt.import_config_text(p, cfg_share); } catch (const std::exception &e) { rt.notice = e.what(); }
    if (button("Import clipboard", rx + 218, 572, 187))
        try { rt.import_config_clipboard(p); } catch (const std::exception &e) { rt.notice = e.what(); }
    text(rx + 21, 616, rt.notice.c_str(), muted, 12);
}
void UI::settings() {
    auto &p = state.cfg();
    auto &rt = *state.runtime;
    card(102, 151, 485, 242, "Interface", Icon::Palette);
    toggle("Evolved Pink", p.settings.evolved, x, 228, w);
    toggle("Show tooltips", state.showTips, x, 272, w);
    toggle("Reduce motion", state.reduceMotion, x, 316, w);
    slider_num("Interface font", p.settings.font_px, 12, 28, 1, "%.0f px", x, 362, w);
    card(102, 411, 485, 229, "Profiles", Icon::Layers);
    if (tool("presets_more", Icon::Sliders, 550, 438, "Settings / feature / aim presets"))
        ImGui::OpenPopup("Presets");
    text(x, 496, profiles[state.profile], white, 18, bold);
    text(x, 532, "Each profile keeps its own settings until you close", muted, 15);
    text(x, 553, rt.notice.empty() ? "the session. Switch profiles in the top bar." : rt.notice.c_str(), muted, 15);
    if (button("Reset profile", x, 600, 145))
        ImGui::OpenPopup("Reset profile?");
    if (button("Close app", x + 155, 600, 145))
        host.close = true;
    if (ImGui::BeginPopup("Reset profile?")) {
        ImGui::Text("Restore %s to its defaults?", profiles[state.profile]);
        if (ImGui::Button("Reset")) {
            state.reset(state.profile);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel"))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopup("Presets")) {
        ImGui::SetNextWindowSize(ImVec2(340 * s, 430 * s), ImGuiCond_Appearing);
        ImGui::PushItemWidth(190 * s);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(accent), "PRESETS");
        ImGui::Separator();
        ImGui::TextUnformatted("Settings presets");
        ImGui::InputText("##preset_name", rt.preset_name, sizeof(rt.preset_name));
        if (ImGui::Button("Save / replace##settings")) try {
            rt.save_settings(p, rt.preset_name);
        } catch (const std::exception &e) { rt.notice = e.what(); }
        ImGui::SameLine();
        if (ImGui::Button("Load##settings")) try {
            rt.load_settings(p, rt.preset_name);
            rt.place_monitor = true;
        } catch (const std::exception &e) { rt.notice = e.what(); }
        if (ImGui::BeginCombo("Saved settings", rt.preset_name)) {
            try {
                for (const auto &name : rt.presets.list())
                    if (ImGui::Selectable(name.c_str(), name == rt.preset_name)) {
                        std::strncpy(rt.preset_name, name.c_str(), sizeof(rt.preset_name) - 1);
                        rt.preset_name[sizeof(rt.preset_name) - 1] = 0;
                    }
            } catch (const std::exception &e) { rt.notice = e.what(); }
            ImGui::EndCombo();
        }
        ImGui::Separator();
        ImGui::TextUnformatted("Feature presets");
        ImGui::InputText("##feature_name", rt.feature_name, sizeof(rt.feature_name));
        if (ImGui::Button("Save / replace##features")) try {
            rt.save_feature(p, rt.feature_name);
        } catch (const std::exception &e) { rt.notice = e.what(); }
        ImGui::SameLine();
        if (ImGui::Button("Load##features")) try {
            rt.load_feature(p, rt.feature_name);
        } catch (const std::exception &e) { rt.notice = e.what(); }
        if (ImGui::BeginCombo("Saved features", rt.feature_name)) {
            for (const auto &name : json_presets(rt.root / "feature-presets"))
                if (ImGui::Selectable(name.c_str(), name == rt.feature_name)) {
                    std::strncpy(rt.feature_name, name.c_str(), sizeof(rt.feature_name) - 1);
                    rt.feature_name[sizeof(rt.feature_name) - 1] = 0;
                }
            ImGui::EndCombo();
        }
        ImGui::Separator();
        ImGui::TextUnformatted("Aim presets");
        ImGui::InputText("##name", rt.aim_name, sizeof(rt.aim_name));
        if (ImGui::Button("Save / replace##aims")) try {
            rt.save_aim(p, rt.aim_name);
        } catch (const std::exception &e) { rt.notice = e.what(); }
        ImGui::SameLine();
        if (ImGui::Button("Load##aims")) try {
            rt.load_aim(p, rt.aim_name);
        } catch (const std::exception &e) { rt.notice = e.what(); }
        if (ImGui::BeginCombo("Saved aim", rt.aim_name)) {
            for (const auto &name : json_presets(rt.root / "aim-presets"))
                if (ImGui::Selectable(name.c_str(), name == rt.aim_name)) {
                    std::strncpy(rt.aim_name, name.c_str(), sizeof(rt.aim_name) - 1);
                    rt.aim_name[sizeof(rt.aim_name) - 1] = 0;
                }
            ImGui::EndCombo();
        }
        ImGui::PopItemWidth();
        ImGui::EndPopup();
    }

    // ref settings catalog (2,869 ref Marathon.ini keys + defaults, from docs/ref-ini-defaults.json):
    // parity checklist browser - search by name, filter by ref prefix group, defaults shown.
    card(102, 656, 485, 404, "ref settings catalog", Icon::Search);
    {
        static char refq[48] = {};
        static int refgroup = 0;
        ImGui::SetCursorScreenPos(pt(x, 704));
        ImGui::SetNextItemWidth(w * s);
        ImGui::InputTextWithHint("##refq", "Search ref setting name...", refq, sizeof(refq));
        if (button("Clear", x + w - 70, 722, 70)) refq[0] = 0;
        std::vector<const char *> glist;
        glist.push_back("All groups");
        for (std::size_t g = 0; g < baseline::ui::x8cfg::group_count; ++g) glist.push_back(baseline::ui::x8cfg::group_names[g]);
        refgroup = std::clamp(refgroup, 0, static_cast<int>(glist.size()) - 1);
        choose("refgroup", refgroup, glist.data(), static_cast<int>(glist.size()), x, 768, w);
        std::string q;
        for (char ch : refq) if (ch) q.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
        const char *gname = refgroup ? glist[refgroup] : nullptr;
        int shown = 0, matched = 0;
        for (std::size_t i = 0; i < baseline::ui::x8cfg::entry_count; ++i) {
            const auto &e = baseline::ui::x8cfg::entries[i];
            if (gname && std::string(e.group) != gname) continue;
            std::string k = e.key;
            for (auto &ch : k) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (!q.empty() && k.find(q) == std::string::npos) continue;
            ++matched;
            if (shown < 8) {
                char line[128];
                std::snprintf(line, sizeof(line), "%.58s = %.40s", e.key, e.def);
                text(x, 812 + shown * 20, line, shown == 0 ? white : label, 12);
                ++shown;
            }
        }
        char cnt[96];
        std::snprintf(cnt, sizeof(cnt), "%d of %zu ref settings match%s | %zu overrides", matched, baseline::ui::x8cfg::entry_count,
                      matched > shown ? " (first 8 shown)" : "", rt.ref_overrides.values.size());
        text(x, 996, cnt, muted, 12);
        // Editable mirror: override any catalog key, persisted to ref-overrides.json.
        static char ekey[64] = {}, eval[96] = {};
        ImGui::SetCursorScreenPos(pt(x, 1012));
        ImGui::SetNextItemWidth(200 * s);
        ImGui::InputTextWithHint("##x8ekey", "ref key", ekey, sizeof(ekey));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(140 * s);
        ImGui::InputTextWithHint("##x8eval", "value (empty = clear)", eval, sizeof(eval));
        if (button("Set##ref", x + w - 56, 1034, 56) && rt.set_ref_override(ekey, eval)) {
            if (!ekey[0]) { eval[0] = 0; }
        }
    }
    // ref performance widget (dmaperf_*): position / background / scale.
    card(102, 1072, 485, 250, "Performance widget (ref)", Icon::Pulse);
    toggle("Show performance widget", p.settings.perf_widget, x, 1118, w);
    toggle("Background", p.settings.perf_widget_bg, x, 1154, w * 0.5f);
    int wpos = std::clamp(p.settings.perf_widget_pos, 0, 3);
    combo("Position", wpos, {"Top left", "Top right", "Bottom left", "Bottom right"}, x, 1200, w); p.settings.perf_widget_pos = std::clamp(wpos, 0, 3);
    slider("Scale", p.settings.perf_widget_scale, 0.4f, 2.f, 0.05f, "%.2f", x, 1246, w);
    // ref aimbot_vischeck: optional MVIS map path (ref maps/vis/*.vis) for the live aim visibility ray.
    card(102, 1526, 485, 150, "Vischeck map (ref MVIS)", Icon::Scan);
    {
        static char vbuf[264] = {};
        static bool vinit = false;
        if (!vinit) { std::strncpy(vbuf, p.settings.vis_map.c_str(), sizeof(vbuf) - 1); vinit = true; }
        if (ImGui::InputTextWithHint("##vismap", "Path to ref maps/vis/<map>.vis (empty = off)", vbuf, sizeof(vbuf))) p.settings.vis_map = vbuf;
        if (button("Clear##vismap", x + w - 70, 1602, 70)) { vbuf[0] = 0; p.settings.vis_map.clear(); }
        text(x, 1636, rt.vis_scene ? "map loaded" : (p.settings.vis_map.empty() ? "vischeck off" : "map loads when live aim runs"), muted, 12);
    }
    // ref hide_mouse_enabled / hide_mouse_delay.
    card(102, 1334, 485, 180, "Mouse (ref)", Icon::Mouse);
    toggle("Hide mouse when idle", p.settings.hide_mouse_enabled, x, 1380, w);
    slider_num("Hide after", p.settings.hide_mouse_delay, 0, 60, 1, "%.0f s", x, 1424, w);
    toggle("Hide UI out of game", p.settings.hide_ui_out_of_game, x, 1468, w);

    card(605, 151, 429, 286, "Display", Icon::Monitor);
    if (tool("refresh_displays", Icon::Reset, 1001, 178, "Refresh displays"))
        rt.refresh_monitors();
    rt.ensure_monitor(p);
    std::vector<std::string> monitorLabels;
    for (const auto &m : rt.monitors)
        monitorLabels.push_back(std::string(m.primary ? "Primary  " : "") + m.device);
    if (monitorLabels.empty()) monitorLabels.push_back("Primary");
    std::vector<const char *> monitorPtrs;
    for (const auto &l : monitorLabels) monitorPtrs.push_back(l.c_str());
    int monitor = std::max(0, rt.monitor_index(p));
    if (choose("monitor", monitor, monitorPtrs.data(), static_cast<int>(monitorPtrs.size()), rightX, 232, rightW))
        rt.select_monitor(p, monitor);
    toggle("VSync", p.settings.vsync, rightX, 277, rightW * 0.5f);
    toggle("FPS cap", p.settings.fps_cap_enabled, rightX + rightW * 0.5f, 277, rightW * 0.5f);
    slider_num("Frame cap", p.settings.fps_limit, 30, 360, 5, "%.0f fps", rightX, 321, rightW);
    slider_num("Hide stale after", p.settings.stale_ms, 50, 5000, 50, "%.0f ms", rightX, 365, rightW);
    toggle("Fullscreen", p.settings.fullscreen, rightX, 409, rightW);

    card(605, 455, 429, 185, "Shortcuts", Icon::Grid);
    if (tool("hotkeys", Icon::Sliders, 1001, 482, "Configure hotkeys"))
        ImGui::OpenPopup("Hotkeys");
    if (ImGui::BeginPopup("Hotkeys")) {
        ImGui::SetNextWindowSize(ImVec2(390 * s, 250 * s), ImGuiCond_Appearing);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(accent), "HOTKEYS - CUSTOM KEY CAPTURE");
        ImGui::TextDisabled("Click a key box, press any key to bind it (Esc cancels).");
        key_bind("Toggle menu##hk", p.settings.menu_key, 0, 78, 360, &p.settings.fullscreen_key, &p.settings.esp_key);
        key_bind("Fullscreen##hk", p.settings.fullscreen_key, 0, 118, 360, &p.settings.menu_key, &p.settings.esp_key);
        key_bind("Entities##hk", p.settings.esp_key, 0, 158, 360, &p.settings.menu_key, &p.settings.fullscreen_key);
        if (!rt.notice.empty()) ImGui::TextWrapped("%s", rt.notice.c_str());
        ImGui::EndPopup();
    }
    const char *actions[] = {"Toggle menu", "Fullscreen", "Entities"};
    const std::string keys[] = {goji_app::key_name(p.settings.menu_key),
                                goji_app::key_name(p.settings.fullscreen_key),
                                goji_app::key_name(p.settings.esp_key)};
    for (int i = 0; i < 3; ++i) {
        const int y = 534 + i * 40;
        text(rightX, y, actions[i], label, 15);
        fill(929, y - 13, 98, 26, well, 6);
        center(978, y, keys[i].c_str(), white, 13, bold);
    }
}

void UI::fuser() {
    auto &p = state.cfg();
    auto &rt = *state.runtime;
    card(102, 151, 485, 300, "Fuser display", Icon::Monitor);
    if (tool("fuser_refresh", Icon::Reset, 550, 178, "Refresh displays"))
        rt.refresh_monitors();
    rt.ensure_monitor(p);
    std::vector<std::string> monitorLabels;
    for (const auto &m : rt.monitors)
        monitorLabels.push_back(std::string(m.primary ? "Primary  " : "") + m.device);
    if (monitorLabels.empty())
        monitorLabels.push_back("Primary");
    std::vector<const char *> monitorPtrs;
    for (const auto &l : monitorLabels)
        monitorPtrs.push_back(l.c_str());
    int monitor = std::max(0, rt.monitor_index(p));
    if (choose("fuser_monitor", monitor, monitorPtrs.data(), static_cast<int>(monitorPtrs.size()), x, 232, w))
        rt.select_monitor(p, monitor);
    static const int modes[][2] = {{1280, 720}, {1600, 900}, {1920, 1080}, {2560, 1440}, {3440, 1440}, {3840, 2160}};
    static const char *modeLabels[] = {"1280 x 720", "1600 x 900", "1920 x 1080", "2560 x 1440", "3440 x 1440", "3840 x 2160"};
    int modeIdx = 2;
    for (int i = 0; i < 6; ++i)
        if (modes[i][0] == p.settings.width && modes[i][1] == p.settings.height)
            modeIdx = i;
    if (choose("fuser_res", modeIdx, modeLabels, 6, x, 276, w)) {
        p.settings.width = modes[modeIdx][0];
        p.settings.height = modes[modeIdx][1];
    }
    slider_num("Fuser frame cap", p.settings.fps_limit, 30, 240, 5, "%.0f fps", x, 320, w);
    toggle("VSync", p.settings.vsync, x, 364, w);
    toggle("Fullscreen", p.settings.fullscreen, x, 408, w);

    card(605, 151, 429, 286, "MAKCU input", Icon::Plug);
    rt.ensure_monitor(p);
    text(rightX, 232, "Device", muted, 15);
#ifdef GOJI_HAVE_MAKCU
    right(1030, 232, rt.makcu_status.c_str(), rt.abc_makcu.connected() ? accent : white, 13, bold);
    {
        const std::string detected = rt.makcu_detected();
        const std::string port = rt.makcu_port[0] ? std::string(rt.makcu_port) : (detected.empty() ? "auto (none found)" : detected);
        text(rightX, 276, "COM port", muted, 15);
        right(1030, 276, port.c_str(), white, 13, bold);
    }
#else
    right(1030, 232, "MAKCU (makcu-cpp)", white, 15, bold);
    text(rightX, 276, "Buttons", muted, 15);
    right(1030, 276, "L R M side1 side2", white, 15, bold);
#endif
    text(rightX, 320, "Display", muted, 15);
    right(1030, 320, std::string(1, '0' + static_cast<char>(monitor + 1)).c_str(), white, 15, bold);
    text(rightX, 364, "Fuser mode", muted, 15);
    right(1030, 364, p.settings.fullscreen ? "Fullscreen" : "Windowed", white, 15, bold);
    text(rightX, 408, "VSync / cap", muted, 15);
    right(1030, 408, p.settings.vsync ? "on" : "off", white, 15, bold);

    card(605, 455, 429, 185, "Fuser notes", Icon::Grid);
    text(625, 504, "Fuser shows the ESP on the selected monitor at the chosen", muted, 15);
    text(625, 526, "resolution and frame cap. Input stays on the MAKCU device;", muted, 15);
    text(625, 548, "F11 fullscreen and Insert menu remain on GojiWare focus.", muted, 15);
}

void UI::misc() {
    auto &p = state.cfg();
    auto &rt = *state.runtime;
    constexpr float rx = rightX, rightW = 387;
    // Every control here drives a real device or shows real runtime telemetry.
    card(102, 151, 485, 300, "MAKCU mouse test", Icon::Mouse);
#ifdef GOJI_HAVE_MAKCU
    {
        const bool conn = rt.abc_makcu.connected();
        text(x, 228, "Device", label, 15);
        right(x + w, 228, rt.makcu_status.c_str(), conn ? accent : muted, 13, bold);
        if (button(conn ? "Disconnect" : "Connect MAKCU", x, 272, 210))
            conn ? rt.makcu_disconnect() : rt.makcu_connect(rt.makcu_port);
        if (button("Test move (+10,+10)", x + 220, 272, 223)) rt.makcu_test_move();
        const float bw = 102, gap = 11.7f;
        const char *labels[4] = {"X -20", "X +20", "Y -20", "Y +20"};
        const int mdx[4] = {-20, 20, 0, 0}, mdy[4] = {0, 0, -20, 20};
        for (int i = 0; i < 4; ++i) {
            if (button(labels[i], x + i * (bw + gap), 324, bw)) rt.makcu_nudge(mdx[i], mdy[i]);
            tip("Send a relative mouse move through the MAKCU device");
        }
        const std::string detected = rt.makcu_detected();
        const std::string port = rt.makcu_port[0] ? std::string(rt.makcu_port) : (detected.empty() ? "auto (none found)" : "auto (" + detected + ")");
        text(x, 378, "COM port", label, 15);
        right(x + w, 378, port.c_str(), white, 13, bold);
        char buf[128];
        std::snprintf(buf, sizeof(buf), "%llu moves | %llu failed | last %+d,%+d", rt.makcu_moves, rt.makcu_move_fail,
                      rt.abc_last_dx, rt.abc_last_dy);
        text(x, 420, buf, conn ? accent : muted, 12, bold);
    }
#else
    text(x, 228, "MAKCU wrapper not compiled in this build", muted, 15);
    text(x, 378, "Output", label, 15);
    right(x + w, 378, "Dry-run only", muted, 13, bold);
#endif
    card(102, 469, 485, 171, "About GojiWare", Icon::Info);
    text(x, 530, "GojiWare 0.5.14  /  read-only memory baseline", muted, 14);
    text(x, 562, "Live mouse output goes through the MAKCU device; the snapshot", muted, 13);
    text(x, 584, "stays immutable and the render thread never reads memory.", muted, 13);

    card(605, 151, 429, 489, "Aim output monitor", Icon::Pulse);
    {
        const auto &lab = p.aim;
        const auto &c = lab.aim;
        const bool live = lab.live_aim;
        char buf[160];
        text(rx, 232, "Source", label, 15);
        right(rx + rightW, 232, live ? "live skeleton controller" : "synthetic fixture lab", live ? accent : muted, 13, bold);
        text(rx, 270, "Controller", label, 15);
        right(rx + rightW, 270, baseline::aim::status_name(live ? rt.live_output.status : rt.aim_sim.output.status),
              live && rt.live_output.status == baseline::aim::Status::Tracking ? accent : white, 13, bold);
        std::snprintf(buf, sizeof(buf), "%+d, %+d counts | %d ticks", rt.out_frame_dx, rt.out_frame_dy,
                      live ? rt.live_frame_ticks : 0);
        text(rx, 308, "This frame", label, 15);
        right(rx + rightW, 308, buf, white, 13, bold);
        std::snprintf(buf, sizeof(buf), "target %llu | %s | %.2f deg", static_cast<unsigned long long>(live ? rt.live_output.target : rt.aim_sim.output.target),
                      baseline::aim::bone_name(live ? rt.live_output.bone : rt.aim_sim.output.bone),
                      live ? rt.live_output.error.angle : rt.aim_sim.output.error.angle);
        text(rx, 346, "Target", label, 15);
        right(rx + rightW, 346, buf, white, 13, bold);
#ifdef GOJI_HAVE_MAKCU
        std::snprintf(buf, sizeof(buf), "%llu moves | %llu failed | %llu sent", rt.makcu_moves, rt.makcu_move_fail,
                      static_cast<unsigned long long>(rt.abc_sent));
        text(rx, 384, "Output", label, 15);
        right(rx + rightW, 384, buf, rt.abc_makcu.connected() ? accent : muted, 12, bold);
#else
        std::snprintf(buf, sizeof(buf), "%llu shaped | %zu dry events", static_cast<unsigned long long>(rt.abc_sent), rt.abc_dry.events.size());
        text(rx, 384, "Output", label, 15);
        right(rx + rightW, 384, buf, muted, 12, bold);
#endif
        // Per-frame mouse counts (|dx|+|dy|) of the last 60 frames: bars scaled to a 64-count ceiling.
        const float gx = 626, gy = 424, gw = 389, gh = 148, base = gy + gh;
        fill(gx, gy, gw, gh, rgb(10, 13, 19), 9);
        for (int k = 1; k <= 3; ++k) stroke(gx, base - gh * k / 3.f, gx + gw, base - gh * k / 3.f, alpha(muted, 26));
        int peak = 0;
        for (int v : rt.out_hist) peak = std::max(peak, v);
        const float ceil = std::max(8.f, float(std::max(peak, 1)));
        const float bw = gw / float(rt.out_hist.size());
        for (std::size_t i = 0; i < rt.out_hist.size(); ++i) {
            const int v = rt.out_hist[(rt.out_hist_pos + i) % rt.out_hist.size()];
            const float h = std::clamp(float(v) / ceil, 0.f, 1.f) * (gh - 8);
            if (h > 0.5f)
                fill(gx + i * bw + 1, base - h, bw - 2, h, live ? accent : alpha(accent, 150));
        }
        char pk[48];
        std::snprintf(pk, sizeof(pk), "peak %d counts", peak);
        right(gx + gw - 8, gy + 14, pk, muted, 12, bold);
        text(rx, 604, "Per-frame mouse counts |dx|+|dy| (last 60 frames)", muted, 13);
    }
}
} // namespace goji
