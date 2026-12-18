#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "baseline/ui/settings.hpp"
#include "baseline/ui/goji_theme.hpp"
#include "baseline/ui/dx11_host.hpp"
#include "baseline/ui/diagnostics_panel.hpp"
#include "baseline/ui/camera_panel.hpp"
#include "baseline/ui/guided_panel.hpp"
#include "baseline/visuals/settings.hpp"
#include "baseline/aim/presets.hpp"
#include "baseline/aim/simulation.hpp"
#include "baseline/motion/abcurves_motion.hpp"
#if __has_include(<makcu/makcu_c.h>)
#include "baseline/devices/makcu.hpp"
#define GOJI_HAVE_MAKCU 1
#endif
#include "baseline/core/report.hpp"
#include "baseline/games/fixture.hpp"
#include "baseline/games/adapter.hpp"
#include "baseline/games/skeleton_scan.hpp"
#ifdef BASELINE_WITH_MEMPROCFS
#include "baseline/platform/memprocfs.hpp"
#endif
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace goji_app {
using Clock = std::chrono::steady_clock;
using namespace baseline;
namespace diag = baseline::diagnostics;
inline void publish_skeleton_entity(baseline::Snapshot &snap, const std::array<baseline::skeleton::Vec3, 14> &j);
inline int skel_dbg_reads_ok = 0, skel_dbg_reads_fail = 0, skel_dbg_hits = 0, skel_dbg_calls = 0;
inline bool scan_publish_skeleton(baseline::Snapshot &snap, baseline::Backend &backend, const std::vector<std::pair<std::uint64_t, std::uint32_t>> &regions, double gx, double gy, double gz);

/*
 * Presentation profile: all real settings and lab configurations for one of the
 * three in-memory profiles offered by the top bar. Nothing here touches a
 * device or another process; the acquisition worker remains the only reader.
 */
struct UiProfile {
    baseline::ui::Settings settings;
    baseline::visuals::Settings visuals;
    baseline::aim::LabConfig aim;
    bool pointer_trail = true;
    int pointer_style = 1;
    float pointer_radius = 7.f;
    bool show_details = false;
    int demo_frame = 0;
    int diag = 0;
    int chart = 0;
    int period = 0;
    bool metrics = true;
    bool graph = true;
};

class Acquisition {
    std::atomic<bool> running_{false};
    std::thread thread_;
    std::uint64_t generation_{};
public:
    baseline::Mailbox mailbox;
    diag::InspectionChannel inspections, camera_inspections;
    diag::GuidedCapture guided;
    ~Acquisition() { stop(); }
    bool running() const { return running_; }
    void stop() {
        guided.stop("disconnected");
        running_ = false;
        if (thread_.joinable()) thread_.join();
        inspections.reset();
        camera_inspections.reset();
        Snapshot s;
        s.status = "Disconnected";
        mailbox.publish(std::move(s));
    }
    void start(Profile profile, bool demo, std::string folder, bool inspection_only = false) {
        stop();
        running_ = true;
        auto generation = ++generation_;
        try {
            thread_ = std::thread([this, profile = std::move(profile), demo, folder = std::move(folder), inspection_only, generation] {
                try {
                    std::unique_ptr<ScatterDriver> driver;
                    FixtureDriver* fixture = nullptr;
                    Address base = 0x100000;
                    if (demo) {
                        auto d = std::make_unique<FixtureDriver>();
                        fixture = d.get();
                        driver = std::move(d);
                    }
#ifdef BASELINE_WITH_MEMPROCFS
                    else {
                        auto d = std::make_unique<MemProcDriver>(folder, profile.process, profile.module);
                        base = d->module_base();
                        driver = std::move(d);
                    }
#else
                    else throw std::runtime_error("Live mode was not compiled into this executable");
#endif
                    Backend backend(std::move(driver));
                    std::unique_ptr<GameAdapter> adapter;
                    if (!inspection_only) {
                        adapter = make_adapter(profile);
                        adapter->reset(generation);
                    }
                    auto start = Clock::now();
                    std::uint64_t sequence = 0;
                    while (running_) {
                        auto tick = Clock::now();
                        if (fixture) seed_demo(*fixture, std::chrono::duration<double>(tick - start).count());
                        Snapshot snapshot;
                        if (adapter) { snapshot = adapter->sample(backend, base);
                        if (adapter) {
                            // Skeleton feed: read the live camera position (root 0x36AE5358 -> +0x10 -> +0x8, pos +0xBE0),
                            // then scan writable memory for the skeleton instance at (cam XY, z-1.5) and publish the
                            // composed 81->14 joints into snapshot.entities.
                            static std::vector<std::pair<std::uint64_t, std::uint32_t>> skel_regions;
                            if (skel_regions.empty()) {
                                // live pte heap ranges that hold the skeleton instances (0x1BAD.. heap) + state/render pools
                                skel_regions.emplace_back(0x1BAD1CA0000ULL, 0xB3A0000u);
                                skel_regions.emplace_back(0x1BBDFB75000ULL, 0x32EA000u);
                                skel_regions.emplace_back(0x1BB61F00000ULL, 0x6349C000u);
                                skel_regions.emplace_back(0x1BD3AF40000ULL, 0x12000000u);
                            }
                            double cam_x = 0, cam_y = 0, cam_z = 0;
                            bool camera_live = false;
                            std::vector<baseline::Read> cr;
                            cr.emplace_back(base + 0x36AE5358, 8);
                            try { backend.read_many(cr, baseline::Phase::Diagnostics); } catch (...) {}
                            if (cr[0].ok()) {
                                const auto v = cr[0].value<std::uint64_t>();
                                std::vector<baseline::Read> c2;
                                c2.emplace_back(v + 0x10, 8);
                                try { backend.read_many(c2, baseline::Phase::Diagnostics); } catch (...) {}
                                if (c2[0].ok()) {
                                    const auto a = c2[0].value<std::uint64_t>();
                                    std::vector<baseline::Read> c3;
                                    c3.emplace_back(a + 8, 8);
                                    try { backend.read_many(c3, baseline::Phase::Diagnostics); } catch (...) {}
                                    if (c3[0].ok()) {
                                        const auto b = c3[0].value<std::uint64_t>();
                                        std::vector<baseline::Read> c4;
                                        c4.emplace_back(b + 0xBE0, 12);
                                        try { backend.read_many(c4, baseline::Phase::Diagnostics); } catch (...) {}
                                        if (c4[0].ok()) {
                                            const auto &d = c4[0].data;
                                            float f[3];
                                            std::memcpy(f, d.data(), 12);
                                            if (std::isfinite(f[0]) && std::isfinite(f[1]) && std::isfinite(f[2]) && std::abs(f[0]) < 2000 && std::abs(f[1]) < 2000 && std::abs(f[2]) < 2000) {
                                                camera_live = true; cam_x = f[0]; cam_y = f[1]; cam_z = f[2];
                                            }
                                        }
                                    }
                                }
                            }
                            bool skel_found = false;
                            if (camera_live)
                                skel_found = scan_publish_skeleton(snapshot, backend, skel_regions, cam_x, cam_y, cam_z - 1.5);
                            snapshot.status = std::string("skelfeed cam=") + (camera_live ? "1" : "0") +
                                " g=(" + std::to_string(cam_x) + "," + std::to_string(cam_y) + "," + std::to_string(cam_z - 1.5) + ")" +
                                " found=" + (skel_found ? "1" : "0") + " ents=" + std::to_string(snapshot.entities.size()) +
                                " calls=" + std::to_string(skel_dbg_calls) + " ok=" + std::to_string(skel_dbg_reads_ok) +
                                " fail=" + std::to_string(skel_dbg_reads_fail) + " hits=" + std::to_string(skel_dbg_hits);
                            {
                                static int dbg_tick = 0;
                                if ((++dbg_tick % 30) == 0) {
                                    const char *tmp = std::getenv("TEMP");
                                    std::string path = std::string(tmp ? tmp : ".") + "\\goji-debug.txt";
                                    if (FILE *f = nullptr; fopen_s(&f, path.c_str(), "w") == 0 && f) {
                                        std::fprintf(f, "status: %s\nentities: %zu\n", snapshot.status.c_str(), snapshot.entities.size());
                                        for (const auto &e : snapshot.entities) {
                                            std::fprintf(f, "entity id=%llx label=%s health=%.1f bones=%zu feet=(%.2f,%.2f,%.2f) head=(%.2f,%.2f,%.2f)\n",
                                                (unsigned long long)e.id, e.label.c_str(), e.health, e.bones.size(), e.feet.x, e.feet.y, e.feet.z, e.head.x, e.head.y, e.head.z);
                                            for (std::size_t i = 0; i < e.bones.size(); ++i)
                                                std::fprintf(f, "  bone %zu: %.3f %.3f %.3f\n", i, e.bones[i].x, e.bones[i].y, e.bones[i].z);
                                        }
                                        std::fclose(f);
                                    }
                                }
                            }
                        }
                        }
                        else {
                            snapshot.process_connected = true;
                            snapshot.generation = generation;
                            snapshot.sequence = ++sequence;
                            snapshot.status = "Inspection only | module base " + diag::hex(base);
                        }
                        if (guided.active() && fixture) guided.tick(backend, base, profile.process, profile.module);
                        else for (auto* channel : {&inspections, &camera_inspections}) if (auto request = channel->take()) {
                            diag::Inspection result;
                            if ((!request->candidate.process.empty() && request->candidate.process != profile.process) ||
                                (!request->candidate.module.empty() && request->candidate.module != profile.module)) {
                                result.candidate = request->candidate;
                                result.module_base = base;
                                result.error = "Candidate process/module does not match the connected session";
                            } else result = diag::inspect(backend, base, request->candidate);
                            channel->complete(*request, std::move(result));
                        }
                        snapshot.telemetry = backend.telemetry();
                        if (demo) snapshot.status = "DEMO | " + snapshot.status;
                        mailbox.publish(std::move(snapshot));
                        std::this_thread::sleep_until(tick + std::chrono::milliseconds(16));
                    }
                } catch (const std::exception& e) {
                    guided.stop(std::string("acquisition error: ") + e.what());
                    inspections.reset();
                    camera_inspections.reset();
                    Snapshot s;
                    s.status = e.what();
                    mailbox.publish(std::move(s));
                }
                running_ = false;
            });
        } catch (...) {
            running_ = false;
            throw;
        }
    }
};

inline std::string key_name(int key) {
    if (key >= VK_F1 && key <= VK_F12) return "F" + std::to_string(key - VK_F1 + 1);
    if (key == VK_INSERT) return "Insert";
    if (key == VK_HOME) return "Home";
    if (key == VK_END) return "End";
    return "Pause";
}

inline void publish_skeleton_entity(baseline::Snapshot &snap, const std::array<baseline::skeleton::Vec3, 14> &j) {
    baseline::Entity e;
    e.id = 0x534B454C;
    e.label = "skeleton";
    e.health = 100;
    e.bones.reserve(14);
    for (std::size_t i = 0; i < 14; ++i)
        e.bones.push_back(baseline::Vec3{j[i].x, j[i].y, j[i].z});
    e.feet = e.bones[11];
    e.head = e.bones[3];
    snap.entities.push_back(std::move(e));
}

// Scan the given address regions (e.g. writable pte ranges) for the skeleton
// instance whose world position equals the camera ground point (cam XY, z-1.5);
// compose 81 -> 14 joints and publish them as an entity with bones.
inline bool scan_publish_skeleton(baseline::Snapshot &snap, baseline::Backend &backend,
                                  const std::vector<std::pair<std::uint64_t, std::uint32_t>> &regions,
                                  double gx, double gy, double gz) {
    ++skel_dbg_calls;
    for (const auto &rg : regions) {
        for (std::uint64_t off = 0; off < rg.second; off += 0x100000) {
            const auto len = static_cast<std::uint32_t>(std::min<std::uint64_t>(0x100000, rg.second - off));
            std::vector<baseline::Read> r;
            r.emplace_back(rg.first + off, len);
            try { backend.read_many(r, baseline::Phase::Diagnostics); } catch (...) { ++skel_dbg_reads_fail; continue; }
            if (!r[0].ok()) { ++skel_dbg_reads_fail; continue; }
            ++skel_dbg_reads_ok;
            const auto *b = r[0].data.data();
            for (std::uint32_t p = 0x40; p + 16 <= len; p += 4) {
                float f[4];
                std::memcpy(f, b + p, 16);
                if (f[3] != 1.0f || std::abs(f[0] - gx) > 0.3 || std::abs(f[1] - gy) > 0.3 || std::abs(f[2] - gz) > 0.3)
                    continue;
                const auto inst = baseline::skeleton::parse_instance(b + p - 0x40, 0x50);
                if (!inst) continue;
                std::vector<baseline::Read> br;
                br.emplace_back(inst->bone_array, static_cast<std::uint32_t>(inst->count * 32));
                try { backend.read_many(br, baseline::Phase::Details); } catch (...) { continue; }
                if (!br[0].ok()) continue;
                const auto joints = baseline::skeleton::compose_14_joints(b + p - 0x40, 0x50, br[0].data.data(), br[0].data.size());
                if (!joints) continue;
                publish_skeleton_entity(snap, *joints);
                ++skel_dbg_hits;
                return true;
            }
        }
    }
    return false;
}

struct Runtime {
    baseline::Profile game_profile;
    bool demo = true, inspection_only = false, preview = false;
    std::string runtime_dir;
    std::filesystem::path root;
    UiProfile profiles[3];
    baseline::ui::Presets presets;
    baseline::ui::DiagnosticWorkspace diagnostics;
    baseline::ui::CameraPanel camera_check;
    baseline::ui::GuidedPanel guided_panel;
    Acquisition acquisition;

    std::vector<baseline::ui::Display> monitors;
    bool place_monitor = true;
    bool applied_fullscreen = false;
    bool window_focused = false;

    std::shared_ptr<const Snapshot> snapshot;
    std::array<float, 180> frame_ms{};
    std::size_t frame_index = 0;
    std::array<float, 180> acquisition_ms{};
    std::size_t acquisition_index = 0;
    std::uint64_t last_acquisition_sequence = 0;
    double draw_ms = 0, present_ms = 0;

    bool show_entities = true, menu_visible = true;
    std::string notice;
    char preset_name[49] = "default";
    char feature_name[49] = "default";
    char aim_name[49] = "default";

    baseline::aim::Simulation aim_sim;
    std::shared_ptr<const baseline::AbcurvesModel> abc_model;
    std::unique_ptr<baseline::AbcurvesMotion> abc_motion;
    baseline::DryRunMouse abc_dry;
#ifdef GOJI_HAVE_MAKCU
    baseline::MakcuMouse abc_makcu;
    bool abc_makcu_tried = false, abc_use_makcu = false;
    std::string makcu_status = "disconnected";
    bool makcu_connect(const std::string &port) {
        try {
            const bool ok = abc_makcu.connect(port);
            makcu_status = ok ? "connected" : ("error: " + abc_makcu.error());
            return ok;
        } catch (const std::exception &e) {
            makcu_status = e.what();
            return false;
        }
    }
    void makcu_disconnect() { abc_makcu.disconnect(); makcu_status = "disconnected"; }
    void makcu_test_move() {
        if (abc_makcu.connected()) {
            abc_makcu.move(5, 0);
            abc_makcu.move(-5, 0);
            makcu_status = "test move sent";
        } else
            makcu_status = "not connected";
    }
#endif
    bool abc_ready = false;
    unsigned long long abc_seed = 0;
    int abc_last_dx = 0, abc_last_dy = 0;
    bool aim_latched = false, ads = false;
    float relay_x = 0, relay_y = 0;

    Runtime(std::filesystem::path config_root, baseline::Profile profile, bool demo_mode,
            bool inspect_mode, bool preview_mode, std::string runtime_folder)
        : game_profile(std::move(profile)), demo(demo_mode), inspection_only(inspect_mode),
          preview(preview_mode), runtime_dir(std::move(runtime_folder)), root(std::move(config_root)),
          presets(root / "presets"),
          diagnostics(root, game_profile.process, game_profile.module, game_profile.build),
          camera_check(game_profile.process, game_profile.module), guided_panel(root) {
        std::filesystem::create_directories(root / "feature-presets");
        std::filesystem::create_directories(root / "aim-presets");
        for (int i = 0; i < 3; ++i) reset_profile(i);
        if (std::filesystem::exists(root / "feature-presets" / "default.json")) try {
            profiles[0].visuals = visuals::decode(diag::read_document(root / "feature-presets" / "default.json", 65536));
            profiles[0].visuals.virtual_passthrough = false;
        } catch (const std::exception& e) { notice = e.what(); }
        if (std::filesystem::exists(root / "aim-presets" / "default.json")) try {
            profiles[0].aim = aim::decode(diag::read_document(root / "aim-presets" / "default.json", 65536));
            profiles[0].aim.aim.enabled = false;
        } catch (const std::exception& e) { notice = e.what(); }
        refresh_monitors();
    }

    void reset_profile(int i) {
        if (i < 0 || i > 2) return;
        profiles[i] = UiProfile{};
        auto& p = profiles[i];
        // Supplied GojiWare-UI defaults: lightweight indicators, real configs.
        for (auto* a : {&p.visuals.players, &p.visuals.ai}) {
            a->shell_icons = false;
            a->shell_names = false;
            a->backpack = false;
            a->shield = false;
            a->skeleton = false;
            a->box_thickness = 1.5f;
            a->skeleton_thickness = 1.5f;
            a->label_size = 14.f;
        }
        p.visuals.ai.corner = false;
        p.visuals.ai.shield = true;
        p.settings.box_thickness = 1.5f;
        p.settings.filled = true;
        p.settings.corner_boxes = true;
        p.settings.health_bars = true;
        p.settings.labels = true;
        p.settings.skeletons = false;
        p.settings.font_px = 14.f;
        p.aim.aim.enabled = false;
        p.aim.aim.acquire_deg = 16;
        p.aim.aim.release_deg = 18;
        p.aim.aim.half_life_ms = 175;
        p.aim.aim.half_life_y_ms = 175;
        p.aim.aim.lock_target = false;
        p.aim.snaplines = false;
        p.aim.fov_circle = true;
        p.aim.aim.require_visible = true;
        p.aim.aim.skip_friendly = true;
        if (i == 1) {
            for (auto* a : {&p.visuals.players, &p.visuals.ai}) {
                a->health = false;
                a->distance = false;
                a->box_thickness = 1.f;
            }
            p.settings.health_bars = false;
            p.settings.box_thickness = 1.f;
        } else if (i == 2) {
            for (auto* a : {&p.visuals.players, &p.visuals.ai}) {
                a->shield = true;
                a->box_thickness = 2.f;
                a->fill = true;
                a->shell_icons = true;
                a->skeleton = true;
            }
            p.settings.filled = true;
            p.settings.skeletons = true;
            p.settings.box_thickness = 2.f;
        }
    }

    void refresh_monitors() {
        monitors = baseline::ui::displays();
        place_monitor = true;
    }

    int monitor_index(const UiProfile& p) const {
        for (std::size_t i = 0; i < monitors.size(); ++i)
            if (monitors[i].device == p.settings.monitor_device) return static_cast<int>(i);
        for (std::size_t i = 0; i < monitors.size(); ++i)
            if (monitors[i].primary) return static_cast<int>(i);
        return -1;
    }

    void select_monitor(UiProfile& p, int index) {
        if (index >= 0 && index < static_cast<int>(monitors.size())) {
            if (p.settings.monitor_device != monitors[index].device) {
                p.settings.monitor_device = monitors[index].device;
                place_monitor = true;
            }
        }
    }

    void ensure_monitor(UiProfile& p) {
        if (monitors.empty()) return;
        const int index = monitor_index(p);
        if (index >= 0 && p.settings.monitor_device != monitors[index].device) {
            p.settings.monitor_device = monitors[index].device;
            place_monitor = true;
        }
    }

    void start_acquisition() {
        if (diagnostics.replay) diagnostics.replay.reset();
        if (!acquisition.running()) acquisition.start(game_profile, demo, runtime_dir, inspection_only);
    }

    void stop_acquisition() { acquisition.stop(); }

    void suspend_aim() {
        aim_latched = false;
        aim_sim.suspend();
    }

    std::string mode_label() const {
        return diagnostics.replay ? "REPLAY" : preview ? "UI PREVIEW" : demo ? "DEMO" :
               inspection_only ? "INSPECT" : "LIVE";
    }

    std::string source_label() const {
        if (diagnostics.replay) return "Sample replay";
        if (preview) return "Preview fixtures";
        if (demo) return "Synthetic demo";
        if (inspection_only) return "Live inspection";
        return "Live adapter";
    }

    void save_settings(const UiProfile& p, const char* name) {
        presets.save(name, p.settings);
        notice = std::string("Saved preset ") + name;
    }
    void load_settings(UiProfile& p, const char* name) {
        p.settings = presets.load(name);
        notice = std::string("Loaded preset ") + name;
    }
    void save_feature(const UiProfile& p, const char* name) {
        if (!baseline::ui::valid_name(name)) throw std::invalid_argument("Use a valid preset name");
        diag::write_document(root / "feature-presets" / (std::string(name) + ".json"), visuals::encode(p.visuals));
        notice = std::string("Saved feature preset ") + name;
    }
    void load_feature(UiProfile& p, const char* name) {
        if (!baseline::ui::valid_name(name)) throw std::invalid_argument("Use a valid preset name");
        p.visuals = visuals::decode(diag::read_document(root / "feature-presets" / (std::string(name) + ".json"), 65536));
        notice = std::string("Loaded feature preset ") + name;
    }
    void save_aim(const UiProfile& p, const char* name) {
        if (!baseline::ui::valid_name(name)) throw std::invalid_argument("Use a valid preset name");
        diag::write_document(root / "aim-presets" / (std::string(name) + ".json"), aim::encode(p.aim));
        notice = std::string("Saved aim preset ") + name;
    }
    void load_aim(UiProfile& p, const char* name) {
        if (!baseline::ui::valid_name(name)) throw std::invalid_argument("Use a valid preset name");
        p.aim = aim::decode(diag::read_document(root / "aim-presets" / (std::string(name) + ".json"), 65536));
        suspend_aim();
        notice = std::string("Loaded aim preset ") + name;
    }

    // Pull the worker's newest completed snapshot. The renderer never reads memory.
    void poll_acquisition() {
        if (diagnostics.replay) return;
        auto s = acquisition.mailbox.latest();
        if (!s) return;
        if (s->sequence != last_acquisition_sequence) {
            last_acquisition_sequence = s->sequence;
            if (s->sequence && std::isfinite(s->sample_ms)) {
                acquisition_ms[acquisition_index++ % acquisition_ms.size()] = static_cast<float>(s->sample_ms);
            }
        }
        snapshot = s;
    }

    // Advance the synthetic virtual aim simulation (fixture targets, logical
    // counts only). No system mouse or device output leaves this function.
    void tick_aim(double frame_ms, int profile_idx, bool focused, bool allow_input) {
        if (profile_idx < 0 || profile_idx > 2) return;
        auto& cfg = profiles[profile_idx].aim;
        auto before = aim::encode(cfg);
        constexpr ImGuiKey keys[] = {ImGuiKey_Space, ImGuiKey_LeftShift, ImGuiKey_LeftAlt, ImGuiKey_V};
        bool allow = focused && allow_input;
        if (!allow) aim_latched = false;
        if (allow && cfg.activation == 1 && ImGui::IsKeyPressed(keys[cfg.key], false)) aim_latched = !aim_latched;
        bool active = allow && (cfg.activation == 2 || (cfg.activation == 1 ? aim_latched : ImGui::IsKeyDown(keys[cfg.key])));
        aim_sim.camera.horizontal_fov = ads ? cfg.ads_fov : cfg.hip_fov;
        if (before != aim::encode(cfg)) suspend_aim();
        aim_sim.advance(frame_ms, cfg.aim, active, allow, ads);
        if (cfg.abc_enabled) {
            if (!abc_ready) {
                try {
                    for (const auto &cand : {root / "vendor/abcurves/models/renderer_global_h80.bin",
                                             root / "assets/abcurves/renderer_global_h80.bin",
                                             root / "models/renderer_global_h80.bin"}) {
                        if (std::filesystem::exists(cand)) {
                            abc_model = baseline::AbcurvesModel::load(cand.string());
                            break;
                        }
                    }
                    if (abc_model) {
                        abc_motion = std::make_unique<baseline::AbcurvesMotion>(abc_model);
                        std::vector<baseline::MouseReport> hist(256, baseline::MouseReport{0, 0});
                        abc_motion->prepare(hist);
                        abc_ready = true;
                    }
                } catch (const std::exception &e) {
                    notice = e.what();
                    abc_ready = false;
                }
            }
            if (abc_ready && abc_motion) {
                const double ix = aim_sim.output.dx, iy = aim_sim.output.dy;
                if (ix != 0 || iy != 0) {
                    try {
                        if (!abc_motion->active())
                            abc_motion->begin(++abc_seed);
                        const double ang = cfg.abc_curve * 0.5;
                        const double k = cfg.abc_strength * (1.0 - 0.5 * cfg.abc_smoothing);
                        const double sx = (ix * std::cos(ang) - iy * std::sin(ang)) * k;
                        const double sy = (ix * std::sin(ang) + iy * std::cos(ang)) * k;
#ifdef GOJI_HAVE_MAKCU
                        if (!abc_makcu_tried) {
                            abc_makcu_tried = true;
                            try {
                                abc_use_makcu = abc_makcu.connect("") && abc_makcu.connected();
                            } catch (...) {
                                abc_use_makcu = false;
                            }
                        }
                        baseline::Mouse &abc_out = abc_use_makcu ? static_cast<baseline::Mouse &>(abc_makcu)
                                                                 : static_cast<baseline::Mouse &>(abc_dry);
#else
                        baseline::Mouse &abc_out = abc_dry;
#endif
                        const auto rep = abc_motion->step_and_send(abc_out, baseline::MotionIntent{sx, sy});
                        abc_last_dx = rep.dx;
                        abc_last_dy = rep.dy;
                    } catch (const std::exception &e) {
                        notice = e.what();
                        abc_motion->stop();
                    }
                } else if (abc_motion->active()) {
                    abc_motion->stop();
                }
            }
        }
    }

    baseline::Json report_document(const UiProfile&) const {
        baseline::Json data;
        if (diagnostics.replay) data = diag::encode(diagnostics.replay->frame());
        else if (snapshot) data = baseline::report(*snapshot);
        else data = baseline::Json::object();
        data["build"] = "GojiWare 0.5.14";
        data["mode"] = diagnostics.replay ? "replay" : preview ? "preview (fixture)" : demo ? "synthetic demo" :
                       inspection_only ? "live inspection" : "live";
        data["draw_ms"] = draw_ms;
        data["present_ms"] = present_ms;
        if (snapshot) {
            auto age = std::chrono::duration<double, std::milli>(Clock::now() - snapshot->captured).count();
            data["snapshot_age_ms"] = age;
        }
        return data;
    }
};

// Presentation-only ESP painter shared by the Snapshot tab and the overlay.
// Coordinates come exclusively from the completed snapshot already in memory.
inline void draw_entities(ImDrawList* draw, const Snapshot* s, const baseline::ui::Settings& cfg,
                          bool enabled, ImVec2 origin, ImVec2 size, float scale = 1.f) {
    if (!enabled || !s || !s->world_ready) return;
    if (std::chrono::duration<double, std::milli>(Clock::now() - s->captured).count() > cfg.stale_ms) return;
    draw->PushClipRect(origin, ImVec2(origin.x + size.x, origin.y + size.y), true);
    auto color = [](const std::array<float, 4>& c) {
        return ImGui::ColorConvertFloat4ToU32(ImVec4(c[0], c[1], c[2], c[3]));
    };
    std::size_t index = 0;
    for (const auto& e : s->entities) {
        const bool stagger = (index++ & 1) != 0;
        if (cfg.skeletons && e.bones.size() == bone_parents.size())
            for (std::size_t i = 1; i < bone_parents.size(); ++i) {
                auto a = project(e.bones[i], s->view_projection, size.x, size.y);
                auto b = project(e.bones[bone_parents[i]], s->view_projection, size.x, size.y);
                if (a && b)
                    draw->AddLine(ImVec2(origin.x + static_cast<float>(a->x), origin.y + static_cast<float>(a->y)),
                                  ImVec2(origin.x + static_cast<float>(b->x), origin.y + static_cast<float>(b->y)),
                                  color(cfg.text_color), cfg.box_thickness * scale);
            }
        auto head = project(e.head, s->view_projection, size.x, size.y);
        auto feet = project(e.feet, s->view_projection, size.x, size.y);
        if (!head || !feet) continue;
        float height = static_cast<float>(std::abs(head->y - feet->y));
        if (height < 2 * scale) continue;
        ImVec2 a(origin.x + static_cast<float>(feet->x) - height * .25f,
                 origin.y + static_cast<float>(std::min(head->y, feet->y)));
        ImVec2 b(a.x + height * .5f, a.y + height);
        if (cfg.filled)
            draw->AddRectFilled(a, b, (color(cfg.box_color) & 0x00ffffffu) | 0x25000000u);
        if (cfg.boxes) {
            if (cfg.corner_boxes) baseline::ui::goji::corners(draw, a, b, color(cfg.box_color), cfg.box_thickness * scale);
            else draw->AddRect(a, b, color(cfg.box_color), 0, 0, cfg.box_thickness * scale);
        }
        if (cfg.health_bars) {
            draw->AddRectFilled(ImVec2(a.x - 7 * scale, a.y), ImVec2(a.x - 3 * scale, b.y), IM_COL32(32, 44, 56, 255));
            draw->AddRectFilled(ImVec2(a.x - 7 * scale, b.y - height * std::clamp(e.health / 100.f, 0.f, 1.f)),
                                ImVec2(a.x - 3 * scale, b.y), color(cfg.box_color));
        }
        if (cfg.labels) {
            auto label = e.label + " | " + std::to_string(static_cast<int>(std::clamp(e.health, 0.f, 1000000.f))) + " HP";
            const float fs = cfg.font_px * scale;
            const float width = static_cast<float>(label.size()) * fs * 0.56f;
            const float lx = std::clamp((a.x + b.x) * .5f - width * .5f, origin.x + 2.f, origin.x + size.x - width - 2.f);
            draw->AddText(nullptr, fs, ImVec2(lx, a.y - (cfg.font_px + 4) * scale - (stagger ? fs * 1.15f : 0.f)),
                          color(cfg.text_color), label.c_str());
        }
    }
    draw->PopClipRect();
}

} // namespace goji_app
