#include "ui.hpp"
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
constexpr int hotkeys[] = {VK_INSERT, VK_HOME, VK_END, VK_PAUSE, VK_F1, VK_F2,  VK_F3,  VK_F4,
                           VK_F5,     VK_F6,   VK_F7,  VK_F8,   VK_F9, VK_F10, VK_F11, VK_F12};
void key_combo(const char *label, int &key, int other1, int other2) {
    if (ImGui::BeginCombo(label, goji_app::key_name(key).c_str())) {
        for (int k : hotkeys) {
            ImGui::BeginDisabled(k == other1 || k == other2);
            if (ImGui::Selectable(goji_app::key_name(k).c_str(), key == k)) key = k;
            ImGui::EndDisabled();
        }
        ImGui::EndCombo();
    }
}
} // namespace

void UI::content() {
    switch (state.page) {
    case 0:
        visual();
        break;
    case 1:
        lab();
        break;
    case 2:
        connection();
        break;
    case 3:
        settings();
        break;
    case 4:
        performance();
        break;
    case 5:
        diagnostics();
        break;
    case 6:
        misc();
        break;
    case 7:
        fuser();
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
    combo("Local key", lab.key, {"Space", "Left Shift", "Left Alt", "V"}, x, 378, w);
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
        ImGui::TextDisabled("Synthetic bones only. No game data or system mouse output.");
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
        }
        if (ImGui::CollapsingHeader("ABCurves movement", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("ABCurves shaping", &lab.abc_enabled);
            dslider("Curve (arc)", lab.abc_curve, 0, 1, "%.2f");
            dslider("Smoothing", lab.abc_smoothing, 0, 1, "%.2f");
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

    // Live fixture simulation drawn inside the reticle preview.
    rt.aim_sim.camera.width = 389;
    rt.aim_sim.camera.height = 205;
    rt.tick_aim(host.frame_ms, state.profile, host.window_focused, !ImGui::GetIO().WantTextInput);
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
    toggle("VSync", p.settings.vsync, rightX, 277, rightW);
    slider_num("Frame cap", p.settings.fps_limit, 30, 240, 5, "%.0f fps", rightX, 321, rightW);
    slider_num("Hide stale after", p.settings.stale_ms, 50, 5000, 50, "%.0f ms", rightX, 365, rightW);
    toggle("Fullscreen", p.settings.fullscreen, rightX, 409, rightW);

    card(605, 455, 429, 185, "Shortcuts", Icon::Grid);
    if (tool("hotkeys", Icon::Sliders, 1001, 482, "Configure hotkeys"))
        ImGui::OpenPopup("Hotkeys");
    if (ImGui::BeginPopup("Hotkeys")) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(accent), "LOCAL HOTKEYS");
        ImGui::TextDisabled("Applied while GojiWare is focused.");
        ImGui::PushItemWidth(150 * s);
        key_combo("Toggle menu", p.settings.menu_key, p.settings.fullscreen_key, p.settings.esp_key);
        key_combo("Fullscreen", p.settings.fullscreen_key, p.settings.menu_key, p.settings.esp_key);
        key_combo("Entities", p.settings.esp_key, p.settings.menu_key, p.settings.fullscreen_key);
        ImGui::PopItemWidth();
        ImGui::EndPopup();
    }
    const char *actions[] = {"Toggle menu", "Fullscreen", "Entities"};
    const std::string keys[] = {goji_app::key_name(p.settings.menu_key),
                                goji_app::key_name(p.settings.fullscreen_key),
                                goji_app::key_name(p.settings.esp_key)};
    for (int i = 0; i < 3; ++i) {
        const int y = 534 + i * 40;
        text(rightX, y, actions[i], label, 15);
        fill(949, y - 13, 64, 26, well, 6);
        center(981, y, keys[i].c_str(), white, 14, bold);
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
    right(1030, 232, "MAKCU (makcu-cpp)", white, 15, bold);
    text(rightX, 276, "Buttons", muted, 15);
    right(1030, 276, "L R M side1 side2", white, 15, bold);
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
    card(102, 151, 485, 285, "Input passthrough", Icon::Mouse);
    toggle("Virtual passthrough", p.visuals.virtual_passthrough, x, 238, w);
    combo("Pointer style", p.pointer_style, {"Dot", "Crosshair", "Ring"}, x, 289, w);
    slider("Pointer size", p.pointer_radius, 3, 16, 1, "%.0f px", x, 340, w);
    toggle("Show trail", p.pointer_trail, x, 393, w);
    card(102, 454, 485, 186, "About GojiWare", Icon::Info);
    text(x, 540, "Godzilla edition", white, 19, bold);
    text(x, 579, "GojiWare 0.5.14  /  read-only memory baseline", muted, 15);
    text(x, 602, "Virtual relay only: no physical input is sent.", muted, 15);
    card(605, 151, 429, 489, "Pointer preview", Icon::Scan);
    if (tool("reset_pointer", Icon::Reset, 1001, 178, "Reset virtual pointer"))
        rt.relay_x = rt.relay_y = 0;
    baseline::visuals::InputReport input;
    const bool focused = host.window_focused && !ImGui::GetIO().WantTextInput;
    if (focused && p.visuals.virtual_passthrough) {
        if (ImGui::IsKeyDown(ImGuiKey_RightArrow)) input.dx += 3;
        if (ImGui::IsKeyDown(ImGuiKey_LeftArrow)) input.dx -= 3;
        if (ImGui::IsKeyDown(ImGuiKey_DownArrow)) input.dy += 3;
        if (ImGui::IsKeyDown(ImGuiKey_UpArrow)) input.dy -= 3;
    }
    auto output = baseline::visuals::virtual_relay(input, p.visuals.virtual_passthrough, focused);
    rt.relay_x = std::clamp(rt.relay_x + static_cast<float>(output.dx), -150.f, 150.f);
    rt.relay_y = std::clamp(rt.relay_y + static_cast<float>(output.dy), -100.f, 100.f);
    fill(625, 225, 389, 394, rgb(10, 13, 19), 9);
    for (int i = -7; i <= 7; ++i)
        for (int j = -7; j <= 7; ++j)
            dot(819 + i * 24, 421 + j * 24, 1.2f, edge);
    const Color c = p.visuals.virtual_passthrough ? accent : muted;
    const float px = 849 + rt.relay_x, py = 388 + rt.relay_y;
    if (p.pointer_trail)
        for (int i = 1; i < 17; ++i)
            dot(px - i * 8, py + i * 5 + 22 * std::sin(.3f * i), p.pointer_radius * .62f,
                alpha(c, 153 - i * 9));
    if (p.pointer_style == 0)
        dot(px, py, p.pointer_radius, c);
    if (p.pointer_style == 1)
        glyph(Icon::Aim, px, py, 4 * p.pointer_radius, c);
    if (p.pointer_style == 2)
        d->AddCircle(pt(px, py), p.pointer_radius * s, c, 36, 2 * s);
    center(819, 560, "Arrow keys move the virtual pointer while focused", muted, 13);
    center(819, 586, p.visuals.virtual_passthrough ? "Enabled" : "Disabled", c, 15, bold);
}
} // namespace goji
