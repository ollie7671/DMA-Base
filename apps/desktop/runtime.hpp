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
#include "baseline/ui/ref_overrides.hpp"
#include "baseline/ui/ref_apply.hpp"
#include "baseline/visuals/settings.hpp"
#include "baseline/aim/presets.hpp"
#include "baseline/aim/simulation.hpp"
#include "baseline/aim/live_scene.hpp"
#include "baseline/aim/prediction.hpp"
#include "baseline/motion/abcurves_motion.hpp"
#if __has_include(<makcu/makcu_c.h>)
#include "baseline/devices/makcu.hpp"
#define GOJI_HAVE_MAKCU 1
#endif
#include "baseline/core/report.hpp"
#include "baseline/core/vp_stabilize.hpp"
#include "baseline/games/fixture.hpp"
#include "baseline/games/adapter.hpp"
#include "baseline/games/skeleton_feed.hpp"
#include "baseline/games/vischeck.hpp"
#ifdef BASELINE_WITH_MEMPROCFS
#include "baseline/platform/memprocfs.hpp"
#endif
#include <algorithm>
#include <array>
#include <unordered_map>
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
// ref native ESP icon textures (ref\Active Matter Icons\native_esp_icons\png, 65 icons) loaded by the
// DX11 host from assets\esp_icons\<name>.png and addressed by name (loot_*, monster_*, weapon_*...).
inline std::unordered_map<std::string, ImTextureID> &esp_icon_map() { static std::unordered_map<std::string, ImTextureID> m; return m; }
inline void set_esp_icon(const char *name, ImTextureID tex) { if (name && *name) esp_icon_map()[name] = tex; }
inline ImTextureID esp_icon(const char *name) { if (!name) return ImTextureID{0}; auto &m = esp_icon_map(); const auto it = m.find(name); return it == m.end() ? ImTextureID{0} : it->second; }
inline const char *loot_icon_name(std::uint8_t category, bool is_item, bool ded) {
    if (!is_item) return ded ? "loot_container" : "loot_generic";
    switch (category) { case 0: return "loot_ammunition"; case 1: return "loot_weapon"; case 2: return "loot_generic"; case 3: return "loot_equipment"; case 4: return "loot_key"; default: return "loot_generic"; }
}
using Clock = std::chrono::steady_clock;
using namespace baseline;
namespace diag = baseline::diagnostics;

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
    // Aspect ratio of the overlay/display the snapshot is drawn into (W/H, 16:9 default).  The
    // rendered world camera is the one whose focal ratio fy/fx equals this aspect (VpStabilizer).
    std::atomic<double> display_aspect{16.0 / 9.0};
    // ref /search-style manual mark (Visuals > World): next feed tick marks the nearest unsearched
    // loot track within mark_search_radius metres of the camera eye as opened ("searched").
    std::atomic<bool> mark_search_request{false};
    std::atomic<float> mark_search_radius{3.0f};
    std::atomic<int> mark_search_hits{0};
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
                    MemProcDriver* mp = nullptr;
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
                        mp = d.get();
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
                    std::uint64_t reap_tick = 0;
                    while (running_) {
                        auto tick = Clock::now();
                        // Auto-reattach: if the game restarted (new PID / module base) pick it up again
                        // instead of reading a dead process until GojiWare is manually restarted.
                        if (mp && ((++reap_tick % 40) == 0) && mp->reattach()) base = mp->module_base();
                        if (fixture) seed_demo(*fixture, std::chrono::duration<double>(tick - start).count());
                        Snapshot snapshot;
                        Matrix raw_vp{}; // raw adapter VP before the stabiliser (GOJI_TRACE diagnostics)
                        if (adapter) { snapshot = adapter->sample(backend, base);
                        // The camera root slot is transient with fresh reads; a failed sample (world_ready false)
                        // is usually a single zero root read, so retry immediately (a yield, not a sleep: on
                        // Windows a 6 ms sleep_for actually stalls ~15.6 ms at default timer resolution, which
                        // halved the acquisition rate whenever the root read missed) before publishing an empty frame.
                        for (int attempt = 0; attempt < 24 && running_ && !snapshot.world_ready; ++attempt) {
                            if (attempt) std::this_thread::yield();
                            snapshot = adapter->sample(backend, base);
                        }
                        // The root slot can still miss after the retries: reuse the last good view-projection
                        // for a fraction of a second instead of hiding the ESP for that tick (camera motion
                        // within ~250 ms is small). After that the frame is "not ready" as before.
                        {
                            static Matrix last_good_vp{};
                            static Clock::time_point last_good_at{};
                            if (snapshot.world_ready) {
                                last_good_vp = snapshot.view_projection;
                                last_good_at = Clock::now();
                            } else if (snapshot.process_connected && last_good_at.time_since_epoch().count() != 0 &&
                                       Clock::now() - last_good_at < std::chrono::milliseconds(250)) {
                                snapshot.view_projection = last_good_vp;
                                snapshot.world_ready = true;
                            }
                        }
                        raw_vp = snapshot.view_projection;
                        // Camera VP stabiliser (baseline/core/vp_stabilize.hpp): the camera root
                        // alternates between two camera objects with the same view/eye.  The rendered
                        // world camera has fy/fx == screen aspect (16:9 live: 0.82727/1.47071) and its
                        // focal animates dynamically while moving (live trace: 0.82727 -> 0.63623 ->
                        // 0.82727); the secondary camera has ratio ~1.758 (0.79117/1.39095) and sits
                        // ~4.5% closer to the screen centre when used.  VpStabilizer adopts the rendered
                        // camera every tick (view + focal), uses the secondary camera's view with the
                        // held rendered focal, and adopts the secondary focal only if it persists 8 ticks.
                        if (snapshot.world_ready) {
                            static VpStabilizer vp_stab;
                            const double asp = display_aspect.load(std::memory_order_relaxed);
                            if (asp > 0.1) vp_stab.aspect = asp;
                            snapshot.view_projection = vp_stab.update(snapshot.view_projection);
                        }
                        if (adapter) {
                            // Skeleton feed: verify the camera chain (root 0x36AE5358 -> +0x10 -> +0x8, pos +0xBE0),
                            // sweep the actor heap window a slice per tick and publish every humanoid skeleton
                            // (81..103-bone rigs -> 14 joints) found in the last completed sweep into snapshot.entities.
                            static baseline::skeleton::FeedState skel_state;
                            static Address feed_base = 0;
                            if (feed_base != base) { feed_base = base; skel_state = baseline::skeleton::FeedState{}; }
                            const std::string adapter_status = snapshot.status;
                            const bool adapter_ready = snapshot.world_ready;
                            baseline::skeleton::feed_step(snapshot, backend, skel_state, base, snapshot.status, 8, 8.0);
                            if (mark_search_request.exchange(false)) {
                                Vec3 eye{};
                                if (skeleton::camera_eye_from_vp(snapshot.view_projection, eye)) {
                                    const float ep[3] = {float(eye.x), float(eye.y), float(eye.z)};
                                    const std::string marked = skeleton::item::mark_searched(skel_state.loot, ep, mark_search_radius.load());
                                    if (!marked.empty()) {
                                        mark_search_hits.fetch_add(1);
                                        snapshot.status += " | searched: " + marked;
                                    }
                                }
                            }
                            // Keep the adapter error visible: without world_ready nothing is drawn, whatever the feed found.
                            if (!adapter_ready) snapshot.status += " | adapter: " + adapter_status;
                            const double tick_ms = std::chrono::duration<double, std::milli>(Clock::now() - tick).count();
                            static double dbg_max_tick_ms = 0;
                            dbg_max_tick_ms = std::max(dbg_max_tick_ms, tick_ms);
                            snapshot.status += " tick_ms=" + std::to_string(static_cast<int>(tick_ms));
                            // The scan can take longer than the stale window; the frame is fresh as of publish.
                            snapshot.captured = Clock::now();
                            {
                                static int dbg_tick = 0;
                                if ((++dbg_tick % 30) == 0) {
                                    const char *tmp = std::getenv("TEMP");
                                    std::string path = std::string(tmp ? tmp : ".") + "\\goji-debug.txt";
                                    if (FILE *f = nullptr; fopen_s(&f, path.c_str(), "w") == 0 && f) {
                                        std::fprintf(f, "status: %s\nworld_ready: %d entities: %zu sample_ms: %.1f tick_max_ms: %.0f\n", snapshot.status.c_str(), int(snapshot.world_ready), snapshot.entities.size(), snapshot.sample_ms, dbg_max_tick_ms);
                                        dbg_max_tick_ms = 0;
                                        for (const auto &e : snapshot.entities) {
                                            std::fprintf(f, "entity id=%llx label=%s name=%s team=%d kind=%s rig=%u health=%.1f bones=%zu feet=(%.2f,%.2f,%.2f) head=(%.2f,%.2f,%.2f) def=%08x item=%u cat=%d tier=%d opened=%d\n",
                                                (unsigned long long)e.id, e.label.c_str(), e.name.c_str(), int(e.team), baseline::entity_kind_name(e.kind),
                                                unsigned(e.rig_bones), e.health, e.bones.size(), e.feet.x, e.feet.y, e.feet.z, e.head.x, e.head.y, e.head.z,
                                                e.def, unsigned(e.item_id), int(e.category), int(e.tier), int(e.opened));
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
                        static const bool trace_on = [] {
                            if (std::getenv("GOJI_TRACE")) return true;
                            const char *tmp = std::getenv("TEMP");
                            std::error_code ec;
                            return std::filesystem::exists(std::string(tmp ? tmp : ".") + "\\goji-trace.on", ec);
                        }();
                        if (trace_on) {
                            const char *tmp = std::getenv("TEMP");
                            std::string path = std::string(tmp ? tmp : ".") + "\\goji-trace.txt";
                            if (FILE *tf = nullptr; fopen_s(&tf, path.c_str(), "a") == 0 && tf) {
                                const auto &vp = snapshot.view_projection.m;
                                const double tms = std::chrono::duration<double, std::milli>(Clock::now().time_since_epoch()).count();
                                std::fprintf(tf, "t=%llu wr=%d ms=%.1f vp=%.5f,%.5f,%.5f,%.5f raw=", (unsigned long long)snapshot.sequence,
                                             int(snapshot.world_ready), tms, vp[0], vp[5], vp[10], vp[15]);
                                for (int i = 0; i < 16; ++i) std::fprintf(tf, "%s%.5f", i ? "," : "", raw_vp.m[i]);
                                std::fprintf(tf, " stb=");
                                for (int i = 0; i < 16; ++i) std::fprintf(tf, "%s%.5f", i ? "," : "", vp[i]);
                                std::fprintf(tf, " n=%zu", snapshot.entities.size());
                                for (const auto &e : snapshot.entities) {
                                    std::fprintf(tf, " | %llx %.3f,%.3f,%.3f", (unsigned long long)e.id, e.feet.x, e.feet.y, e.feet.z);
                                    for (const std::size_t b : {std::size_t{0}, std::size_t{3}, std::size_t{6}}) if (e.bones.size() > b)
                                        std::fprintf(tf, " b%zu=%.3f,%.3f,%.3f", b, e.bones[b].x, e.bones[b].y, e.bones[b].z);
                                }
                                std::fprintf(tf, "\n");
                                std::fclose(tf);
                            }
                        }
                        mailbox.publish(std::move(snapshot));
                        // High-rate acquisition: the camera + direct-skeleton tick takes ~3-4 ms of DMA
                        // round trips; no 16 ms floor (sleep_until/sleep_for round up to the 15.6 ms system
                        // timer tick on Windows, which capped the ESP feed at ~50 Hz and made motion
                        // step).  Yield-spin only if a tick finished early.
                        const auto next = tick + std::chrono::milliseconds(3);
                        while (running_ && Clock::now() < next) std::this_thread::yield();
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

inline std::string key_name(int key) { return baseline::aim::vk_name(key); }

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

    // ref /search-style manual mark: the acquisition thread marks the nearest unsearched loot track
    // within radius_m metres of the camera eye as opened; LootStyle::hide_opened hides it afterwards.
    void request_mark_searched(float radius_m = 3.0f) {
        acquisition.mark_search_radius.store(radius_m);
        acquisition.mark_search_request.store(true);
    }
    int mark_search_hits() const { return acquisition.mark_search_hits.load(); }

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
    // Live aim: the same pure controller stepped on the snapshot's 14-joint skeleton entity.
    baseline::aim::Controller live_ctrl;
    baseline::aim::Predictor live_predictor;
    std::uint64_t live_pred_seq = 0;
    std::optional<baseline::aim::Scene> live_pred_scene;
    baseline::aim::Output live_output;
    // ref triggerbot parity: evaluated on the same live Scene as the aim controller.
    baseline::aim::Trigger trigger_ctrl;
    baseline::aim::TriggerOutput trigger_out;
    bool trigger_mouse_down = false;
    double live_accum = 0, live_dropped_ms = 0;
    int live_frame_dx = 0, live_frame_dy = 0, live_frame_ticks = 0;
    unsigned long long live_ticks = 0;
    double live_fov_deg = 0;
    bool live_scene_ok = false;
    std::uint64_t sim_reports_seen = 0;
    std::shared_ptr<const baseline::AbcurvesModel> abc_model;
    std::unique_ptr<baseline::AbcurvesMotion> abc_motion;
    baseline::DryRunMouse abc_dry;
#ifdef GOJI_HAVE_MAKCU
    baseline::MakcuMouse abc_makcu;
    bool abc_makcu_tried = false, abc_use_makcu = false;
    std::string makcu_status = "disconnected";
    char makcu_port[24] = ""; // optional manual port (e.g. COM5); empty = SDK auto-detect
    // Ports the SDK recognises as MAKCU (CH343/CH340); empty when none is present.
    static std::string makcu_detected() {
        makcu_device_info_t found[8]{};
        const int n = makcu_find_devices(found, 8);
        std::string list;
        for (int i = 0; i < n; ++i) {
            if (!list.empty()) list += ", ";
            list += found[i].port;
        }
        return list;
    }
    bool makcu_connect(const std::string &port) {
        abc_makcu_tried = true;
        try {
            const bool ok = abc_makcu.connect(port);
            if (ok) {
                abc_use_makcu = true;
                makcu_status = "connected " + abc_makcu.port();
            } else {
                abc_use_makcu = false;
                makcu_status = "error: " + (abc_makcu.error().empty() ? std::string("no MAKCU port found - enter COM port") : abc_makcu.error());
            }
            return ok;
        } catch (const std::exception &e) {
            abc_use_makcu = false;
            makcu_status = e.what();
            return false;
        }
    }
    void makcu_disconnect() { abc_makcu.disconnect(); abc_use_makcu = false; abc_makcu_tried = false; makcu_status = "disconnected"; }
    // Try once (auto-detect or the manual COM port) to bring the MAKCU output online; the UI
    // connect button / disconnect resets the one-shot so it can be retried at any time.
    // Bring the MAKCU output online (auto-detect or the manual COM port).  A failed attempt (e.g.
    // the COM port temporarily held by another program) is retried every 2 s instead of latching
    // the failure for the rest of the session.
    void makcu_auto_connect() {
        if (abc_makcu.connected()) { abc_use_makcu = true; return; }
        static Clock::time_point last_try{};
        const auto now = Clock::now();
        if (abc_makcu_tried && now - last_try < std::chrono::seconds(2)) return;
        last_try = now;
        makcu_connect(makcu_port);
    }
    unsigned long long makcu_moves = 0, makcu_move_fail = 0;
    void makcu_nudge(int dx, int dy) {
        if (!abc_makcu.connected()) {
            makcu_status = "not connected";
            return;
        }
        if (abc_makcu.move(dx, dy)) {
            ++makcu_moves;
            char buf[64];
            std::snprintf(buf, sizeof(buf), "moved %+d,%+d on ", dx, dy);
            makcu_status = buf + abc_makcu.port();
        } else {
            ++makcu_move_fail;
            makcu_status = "move failed: " + abc_makcu.error();
        }
    }
    void makcu_test_move() { makcu_nudge(10, 10); }
#endif
    bool abc_ready = false;
    unsigned long long abc_seed = 0;
    int abc_last_dx = 0, abc_last_dy = 0;
    // ABCurves analysis history: the last 256 chronological 1 ms raw controller reports.
    // Prepared profiles are only built from a full window of real reports (never zeros).
    std::array<baseline::MouseReport, 256> abc_hist{};
    std::size_t abc_hist_pos = 0;
    std::uint64_t abc_hist_total = 0, abc_hist_prepared = 0, abc_sent = 0;
    // ABCurves visualizer trace: one sample per 1 ms shaped tick (controller intent in/out counts).
    struct AbcTraceSample { float in_x{}, in_y{}, out_x{}, out_y{}; bool shaped = false; };
    std::array<AbcTraceSample, 256> abc_trace{};
    std::size_t abc_trace_pos = 0;
    std::uint64_t abc_trace_total = 0;
    void abc_trace_push(double ix, double iy, double ox, double oy, bool shaped) {
        abc_trace[abc_trace_pos] = {static_cast<float>(ix), static_cast<float>(iy), static_cast<float>(ox), static_cast<float>(oy), shaped};
        abc_trace_pos = (abc_trace_pos + 1) % abc_trace.size();
        ++abc_trace_total;
    }
    void abc_trace_clear() { abc_trace_pos = 0; abc_trace_total = 0; }
    bool aim_latched = false, ads = false;
    // Real per-frame aim output telemetry for the Misc monitor: |dx|+|dy| of the last 60 frames.
    std::array<int, 60> out_hist{};
    std::size_t out_hist_pos = 0;
    int out_frame_dx = 0, out_frame_dy = 0;
    float relay_x = 0, relay_y = 0;

    // Custom key capture: the next real key press (polled from GetAsyncKeyState by the UI loop)
    // is stored as a Windows VK code into *target. Settings hotkeys must differ from c1/c2.
    struct KeyCapture {
        int *target = nullptr;
        const int *c1 = nullptr, *c2 = nullptr;
        bool lab = false;
    } key_capture;
    void begin_key_capture(int &key, bool lab_aim, const int *conflict1 = nullptr, const int *conflict2 = nullptr) {
        key_capture = {&key, conflict1, conflict2, lab_aim};
    }
    bool capturing() const { return key_capture.target != nullptr; }
    void poll_key_capture(const std::array<bool, 256> &pressed) {
        if (!key_capture.target) return;
        int vk = 0;
        for (int k = 1; k < 255; ++k) {
            if (!pressed[k]) continue;
            if (k == 0x10 || k == 0x11 || k == 0x12) continue; // generic modifiers: prefer the left/right VK below
            vk = k;
            break;
        }
        if (!vk) return;
        if (vk == 0x1B) { key_capture = {}; return; } // Esc cancels
        int *t = key_capture.target;
        if (key_capture.lab) {
            // Aim activation key: any VK including the main-PC mouse buttons
            // (Mouse 1 = VK_LBUTTON 0x01, Mouse 2 = 0x02, Mouse 3 = 0x04, side buttons 0x05/0x06).
            if (vk < 1 || vk > 254 || vk == 0x03) return;
        } else if (!baseline::ui::valid_key(vk)) {
            return;
        }
        if (vk == *t) { key_capture = {}; return; }
        if (key_capture.c1 && vk == *key_capture.c1) { notice = std::string("Key ") + key_name(vk) + " is already used by another action"; return; }
        if (key_capture.c2 && vk == *key_capture.c2) { notice = std::string("Key ") + key_name(vk) + " is already used by another action"; return; }
        *t = vk;
        notice = std::string("Bound ") + key_name(vk);
        key_capture = {};
    }

    Runtime(std::filesystem::path config_root, baseline::Profile profile, bool demo_mode,
            bool inspect_mode, bool preview_mode, std::string runtime_folder)
        : game_profile(std::move(profile)), demo(demo_mode), inspection_only(inspect_mode),
          preview(preview_mode), runtime_dir(std::move(runtime_folder)), root(std::move(config_root)),
          presets(root / "presets"),
          diagnostics(root, game_profile.process, game_profile.module, game_profile.build),
          camera_check(game_profile.process, game_profile.module), guided_panel(root) {
        std::filesystem::create_directories(root / "feature-presets");
        // Editable ref settings mirror (ref-overrides.json): load + persist helpers.
        if (std::filesystem::exists(root / "ref-overrides.json")) try {
            ref_overrides.load(diag::read_document(root / "ref-overrides.json", 256 * 1024));
        } catch (const std::exception &e) { notice = e.what(); }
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
        // Config state (auto-save toggle) and the global loot catalogue memory (on/off overrides,
        // favourites + colours).  loot-config.json is loaded for every profile and auto-saved on
        // change when auto-save is on, so selections persist across sessions and games.
        if (std::filesystem::exists(root / "config-state.json")) try {
            const auto j = diag::read_document(root / "config-state.json", 4096);
            auto_save_enabled = j.value("auto_save", true);
            config_state_saved = j.dump();
        } catch (const std::exception& e) { notice = e.what(); }
        if (auto_save_enabled && std::filesystem::exists(root / "loot-config.json")) try {
            const auto j = diag::read_document(root / "loot-config.json", 512 * 1024);
            auto ls = visuals::loot_style(j);
            visuals::Settings chk;
            chk.loot_style = ls;
            visuals::validate(chk);
            for (auto &pr : profiles) pr.visuals.loot_style = ls;
            loot_cfg_saved = visuals::encode(ls).dump();
        } catch (const std::exception& e) { notice = e.what(); }
        apply_ref_overrides_to_profiles();
        refresh_monitors();
    }

    // Apply the editable ref settings mirror (ref-overrides.json) to every profile's implemented
    // settings (radar/crosshair/outline/facing/combat hides/fps/hide mouse/world markers/...).
    void apply_ref_overrides_to_profiles() {
        for (auto &pr : profiles) {
            auto v = pr.visuals; auto u = pr.settings;
            baseline::ui::apply_ref_overrides(ref_overrides, u, v);
            try { baseline::visuals::validate(v); baseline::ui::validate(u); pr.visuals = v; pr.settings = u; } catch (const std::exception &e) { notice = e.what(); }
        }
    }

    std::string loot_cfg_saved, config_state_saved;
    baseline::ui::REFOverrides ref_overrides;
    void persist_ref_overrides() { try { diag::write_document(root / "ref-overrides.json", ref_overrides.save()); } catch (const std::exception &e) { notice = e.what(); } }
    // Set / clear an ref setting override (empty value clears); persisted to ref-overrides.json.
    bool set_ref_override(const std::string &key, const std::string &value) {
        if (!ref_overrides.set(key, value)) { notice = "Unknown ref setting or value too long: " + key; return false; }
        persist_ref_overrides();
        apply_ref_overrides_to_profiles();
        notice = value.empty() ? ("ref override cleared: " + key) : ("ref override set: " + key + " = " + value);
        return true;
    }
    bool auto_save_enabled = true;
    // Auto-save the loot catalogue config whenever it changes (remembered across games/sessions)
    // when auto-save is enabled; the toggle itself is always remembered in config-state.json.
    void persist_loot_config(int profile_idx) {
        if (profile_idx < 0 || profile_idx > 2) return;
        try {
            const auto stj = baseline::Json{{"auto_save", auto_save_enabled}};
            const std::string sts = stj.dump();
            if (sts != config_state_saved) {
                diag::write_document(root / "config-state.json", stj);
                config_state_saved = sts;
            }
        } catch (const std::exception&) {
        }
        if (!auto_save_enabled) return;
        try {
            const auto j = visuals::encode(profiles[profile_idx].visuals.loot_style);
            const std::string s = j.dump();
            if (s == loot_cfg_saved) return;
            diag::write_document(root / "loot-config.json", j);
            loot_cfg_saved = s;
        } catch (const std::exception&) {
        }
    }

    // ---- Configs page support: full-config save / load / share (settings + visuals incl. loot
    // catalogue + aim) as one shareable JSON document, plus named configs under configs\<name>.json.
    baseline::Json config_json(const UiProfile& p) const {
        return baseline::Json{{"format", "gojiware-config"}, {"version", 1},
                              {"settings", baseline::ui::encode(p.settings)},
                              {"visuals", visuals::encode(p.visuals)},
                              {"aim", aim::encode(p.aim)}};
    }
    void apply_config_json(UiProfile& p, const baseline::Json& j) {
        if (!j.is_object() || j.value("format", std::string()) != "gojiware-config" || j.value("version", 0) != 1)
            throw std::invalid_argument("Not a GojiWare config (bad format / version)");
        auto st = baseline::ui::decode(j.at("settings"));
        auto vi = visuals::decode(j.at("visuals"));
        auto ai = aim::decode(j.at("aim"));
        p.settings = std::move(st);
        p.visuals = std::move(vi);
        p.aim = std::move(ai);
        suspend_aim();
    }
    static bool valid_config_name(const char* name) { return baseline::ui::valid_name(name); }
    void save_named_config(const UiProfile& p, const char* name) {
        if (!valid_config_name(name)) throw std::invalid_argument("Use a valid config name (letters, digits, - _)");
        std::filesystem::create_directories(root / "configs");
        diag::write_document(root / "configs" / (std::string(name) + ".json"), config_json(p));
        notice = std::string("Saved config ") + name;
    }
    void load_named_config(UiProfile& p, const std::string& name) {
        if (!valid_config_name(name.c_str())) throw std::invalid_argument("Invalid config name");
        apply_config_json(p, diag::read_document(root / "configs" / (name + ".json"), 2 * 1024 * 1024));
        notice = "Loaded config " + name;
    }
    std::vector<std::string> named_configs() const {
        std::vector<std::string> out;
        std::error_code ec;
        const auto dir = root / "configs";
        if (std::filesystem::exists(dir, ec))
            for (const auto& e : std::filesystem::directory_iterator(dir, ec))
                if (e.is_regular_file() && e.path().extension() == ".json" && valid_config_name(e.path().stem().string().c_str()))
                    out.push_back(e.path().stem().string());
        std::sort(out.begin(), out.end());
        return out;
    }
    void delete_named_config(const std::string& name) {
        if (!valid_config_name(name.c_str())) throw std::invalid_argument("Invalid config name");
        std::error_code ec;
        std::filesystem::remove(root / "configs" / (name + ".json"), ec);
        notice = "Deleted config " + name;
    }
    std::string export_config_text(const UiProfile& p) const { return config_json(p).dump(2); }
    void import_config_text(UiProfile& p, const char* text) {
        if (!text || !*text) throw std::invalid_argument("Paste a shared config JSON first");
        auto j = baseline::Json::parse(text);
        apply_config_json(p, j);
        notice = "Config imported";
    }
    void copy_config_to_clipboard(const UiProfile& p) {
        ImGui::SetClipboardText(export_config_text(p).c_str());
        notice = "Current config copied to clipboard - share it anywhere";
    }
    void import_config_clipboard(UiProfile& p) {
        const char* cb = ImGui::GetClipboardText();
        if (!cb || !*cb) throw std::runtime_error("Clipboard is empty");
        import_config_text(p, cb);
    }

    void reset_profile(int i) {
        if (i < 0 || i > 2) return;
        profiles[i] = UiProfile{};
        auto& p = profiles[i];
        p.settings.box_thickness = 1.5f;
        p.settings.filled = true;
        p.settings.corner_boxes = true;
        p.settings.health_bars = true;
        p.settings.labels = true;
        p.settings.skeletons = true; // draw the 14-joint skeleton feed on the fuser display
        p.settings.stale_ms = 1500;  // tolerate an occasional slow DMA read without hiding the ESP
        p.settings.font_px = 14.f;
        // Visuals > Players / AI start in sync with the Snapshot tab: both categories are drawn
        // with the same defaults until the user changes a category tab (real live filters).
        for (auto* a : {&p.visuals.players, &p.visuals.team, &p.visuals.ai}) {
            a->enabled = true;
            a->box = p.settings.boxes;
            a->corner = p.settings.corner_boxes;
            a->fill = p.settings.filled;
            a->name = p.settings.labels;
            a->distance = false;
            a->health = p.settings.health_bars;
            a->skeleton = p.settings.skeletons;
            a->shell_icons = false;
            a->shell_names = false;
            a->backpack = false;
            a->shield = false;
            a->custom_color = false;
            a->color = p.settings.box_color;
            a->box_thickness = 1.5f;
            a->skeleton_thickness = 1.5f;
            a->label_size = 14.f;
        }
        p.visuals.ai.corner = false;
        p.visuals.team.color = {0.38f, 1.f, 0.55f, 1.f}; // teammates default green
        p.aim.aim.enabled = false;
        p.aim.key = baseline::aim::vk_lbutton; // hold left mouse button (Mouse 1) to aim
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
            for (auto* a : {&p.visuals.players, &p.visuals.team, &p.visuals.ai}) {
                a->health = false;
                a->distance = false;
                a->skeleton = false;
                a->box_thickness = 1.f;
            }
            p.settings.health_bars = false;
            p.settings.skeletons = false;
            p.settings.box_thickness = 1.f;
        } else if (i == 2) {
            for (auto* a : {&p.visuals.players, &p.visuals.team, &p.visuals.ai}) {
                a->box_thickness = 2.f;
                a->fill = true;
                a->skeleton = true;
                a->distance = true;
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
        live_ctrl.reset();
        live_accum = 0;
        live_frame_dx = live_frame_dy = live_frame_ticks = 0;
        live_output = {};
        live_output.status = baseline::aim::Status::Inactive;
        sim_reports_seen = aim_sim.report_total;
        live_predictor.reset();
        live_pred_seq = 0;
        live_pred_scene.reset();
        if (abc_motion) abc_motion->stop();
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

    // ABCurves analysis history ring: observe one raw controller report per 1 ms tick.
    void abc_observe(int dx, int dy) {
        abc_hist[abc_hist_pos] = {static_cast<std::int16_t>(std::clamp(dx, -32768, 32767)),
                                  static_cast<std::int16_t>(std::clamp(dy, -32768, 32767))};
        abc_hist_pos = (abc_hist_pos + 1) % abc_hist.size();
        ++abc_hist_total;
    }
    std::vector<baseline::MouseReport> abc_history() const {
        std::vector<baseline::MouseReport> out;
        out.reserve(abc_hist.size());
        for (std::size_t i = 0; i < abc_hist.size(); ++i)
            out.push_back(abc_hist[(abc_hist_pos + i) % abc_hist.size()]);
        return out;
    }
    int abc_history_ready() const {
        return static_cast<int>(std::min<std::uint64_t>(256, abc_hist_total - std::min(abc_hist_total, abc_hist_prepared)));
    }

    void ensure_abc() {
        if (abc_ready) return;
        try {
            std::error_code ec;
            const auto cwd = std::filesystem::current_path(ec);
            const auto candidates = {cwd / "models/renderer_global_h80.bin",
                                     cwd / "vendor/abcurves/models/renderer_global_h80.bin",
                                     root / "models/renderer_global_h80.bin",
                                     root / "vendor/abcurves/models/renderer_global_h80.bin"};
            for (const auto &cand : candidates) {
                if (std::filesystem::exists(cand)) {
                    abc_model = baseline::AbcurvesModel::load(cand.string());
                    break;
                }
            }
            if (!abc_model) {
                notice = "ABCurves model not found: place renderer_global_h80.bin in models\\ next to GojiWare.exe";
                return;
            }
            abc_motion = std::make_unique<baseline::AbcurvesMotion>(abc_model);
            abc_ready = true;
        } catch (const std::exception &e) {
            notice = e.what();
            abc_ready = false;
        }
    }

    // Shape one raw controller tick report through ABCurves (when enabled and a full window of
    // real 1 ms reports has been observed) and dispatch it to MAKCU (or the dry-run transport).
    // Called from the render tick only; the MAKCU wrapper owns the serial device.
    void aim_dispatch(const baseline::aim::LabConfig &cfg, int dx, int dy) {
        if (dx == 0 && dy == 0) {
            if (cfg.abc_enabled) abc_trace_push(0, 0, 0, 0, false);
            if (abc_motion && abc_motion->active()) abc_motion->stop();
            return;
        }
        if (!abc_dry.connected()) abc_dry.connect("");
#ifdef GOJI_HAVE_MAKCU
        makcu_auto_connect();
        abc_use_makcu = abc_makcu.connected();
        baseline::Mouse &out = abc_use_makcu ? static_cast<baseline::Mouse &>(abc_makcu)
                                             : static_cast<baseline::Mouse &>(abc_dry);
#else
        baseline::Mouse &out = abc_dry;
#endif
        double sx = dx, sy = dy;
        if (cfg.abc_enabled) {
            ensure_abc();
            if (abc_ready && abc_motion) {
                // Re-prepare only from a complete window of 256 new real reports while idle.
                if (!abc_motion->active() && abc_hist_total - abc_hist_prepared >= abc_hist.size()) {
                    try {
                        abc_motion->prepare(abc_history());
                        abc_hist_prepared = abc_hist_total;
                    } catch (const std::exception &e) {
                        notice = e.what();
                    }
                }
                if (abc_hist_prepared > 0) {
                    try {
                        if (!abc_motion->active()) abc_motion->begin(++abc_seed);
                        const double ang = cfg.abc_curve * 0.5;
                        // Linked strength: ABCurves shaping follows the aim Response strength.
                        const double abc_strength = cfg.abc_link_strength ? cfg.aim.strength : cfg.abc_strength;
                        const double k = abc_strength * (1.0 - 0.5 * cfg.abc_smoothing);
                        sx = (dx * std::cos(ang) - dy * std::sin(ang)) * k;
                        sy = (dx * std::sin(ang) + dy * std::cos(ang)) * k;
                        if (cfg.abc_jitter > 0) {
                            // Micro variation: deterministic pseudo-noise per 1 ms report, +-2.5 counts at jitter = 1.
                            static std::uint32_t js = 0x9E3779B9u;
                            js = js * 1664525u + 1013904223u;
                            const double nx = double(int(js >> 16) - 32768) / 32768.0;
                            const double ny = double(int(js & 0xFFFF) - 32768) / 32768.0;
                            sx += nx * cfg.abc_jitter * 2.5;
                            sy += ny * cfg.abc_jitter * 2.5;
                        }
                        const auto rep = abc_motion->step_and_send(out, baseline::MotionIntent{sx, sy});
                        abc_last_dx = rep.dx;
                        abc_last_dy = rep.dy;
                        ++abc_sent;
                        abc_trace_push(dx, dy, rep.dx, rep.dy, true);
                        return;
                    } catch (const std::exception &e) {
                        notice = e.what();
                        abc_motion->stop();
                        return;
                    }
                }
                // Fewer than 256 real reports so far: pass the raw controller counts through.
            }
        }
        const int ix = std::clamp(static_cast<int>(std::lround(sx)), -32767, 32767);
        const int iy = std::clamp(static_cast<int>(std::lround(sy)), -32767, 32767);
        if (ix == 0 && iy == 0) {
            if (cfg.abc_enabled) abc_trace_push(dx, dy, 0, 0, false);
            return;
        }
        if (!out.move(ix, iy)) {
            if (cfg.abc_enabled) abc_trace_push(dx, dy, 0, 0, false);
            notice = "move failed: " + out.error();
#ifdef GOJI_HAVE_MAKCU
            if (abc_use_makcu) ++makcu_move_fail;
#endif
        } else {
            abc_last_dx = ix;
            abc_last_dy = iy;
            ++abc_sent;
            if (cfg.abc_enabled) abc_trace_push(dx, dy, ix, iy, false);
#ifdef GOJI_HAVE_MAKCU
            if (abc_use_makcu) ++makcu_moves;
#endif
        }
    }

    // Advance the live controller on the snapshot skeleton at 1 ms logical ticks (max 50/frame).
    // scene_from_snapshot (include/baseline/aim/live_scene.hpp) converts the view-projection
    // matrix and the 14-joint skeleton entity into the controller's camera frame (6 aim bones).
    // Vischeck (ref aimbot_vischeck): optional MVIS map loaded from UiProfile::settings.vis_map.
    std::string vis_map_setting, vis_map_loaded, vis_map_loading;
    std::shared_ptr<baseline::vischeck::Scene> vis_scene;
    // Background MVIS loader: parsing a 20-36 MB .vis map takes 0.1-1 s (perimeter 34 MB), so it runs
    // on a detached worker thread (no DMA involved) instead of stalling the render/aim tick.
    struct VisLoad { std::shared_ptr<baseline::vischeck::Scene> scene; std::string error; std::atomic<int> state{0}; }; // state 0 loading, 1 ok, 2 failed
    std::shared_ptr<VisLoad> vis_load;
    // Budgeted vischeck cache: entity id -> {checked_ms, visible}.  At most 4 occlusion rays per frame
    // (~0.5 ms worst case on the 34 MB perimeter map), each result reused for 150 ms.
    std::unordered_map<std::uint64_t, std::pair<double, bool>> vis_vis_cache;
    void tick_live_aim(const baseline::aim::LabConfig &cfg, double frame_ms, bool active, bool ads_on,
                       std::vector<std::pair<int, int>> &intents, bool trigger_active = false) {
        intents.clear();
        live_frame_dx = live_frame_dy = live_frame_ticks = 0;
        baseline::aim::Scene scene;
        double hfov = 0;
        if (vis_map_setting.empty()) { vis_scene.reset(); vis_map_loaded.clear(); vis_map_loading.clear(); vis_load.reset(); }
        else if (!vis_scene || vis_map_loaded != vis_map_setting) {
            if (vis_map_loading != vis_map_setting) {
                // start a background load for the newly selected map
                auto st = std::make_shared<VisLoad>();
                vis_load = st; vis_map_loading = vis_map_setting;
                const std::string path = vis_map_setting;
                std::thread([st, path]() {
                    auto sc = std::make_shared<baseline::vischeck::Scene>();
                    std::string err;
                    if (baseline::vischeck::load_file(path, *sc, &err)) { st->scene = sc; st->state.store(1, std::memory_order_release); }
                    else { st->error = err.empty() ? "load failed" : err; st->state.store(2, std::memory_order_release); }
                }).detach();
                notice = "vischeck map loading: " + path;
            } else if (vis_load && vis_load->state.load(std::memory_order_acquire) == 1) {
                vis_scene = vis_load->scene; vis_map_loaded = vis_map_setting; notice = "vischeck map loaded: " + vis_map_setting;
            } else if (vis_load && vis_load->state.load(std::memory_order_acquire) == 2) {
                vis_scene.reset(); vis_map_loaded = vis_map_setting; notice = "vischeck map failed: " + vis_load->error;
            }
        }
        live_scene_ok = snapshot && snapshot->world_ready && aim::scene_from_snapshot(*snapshot, scene, hfov);
        live_fov_deg = hfov;
        // Budgeted vischeck (ref aimbot_vischeck): at most 4 occlusion rays per frame, cached 150 ms
        // per entity id; visibility is applied to the aim/trigger scene targets for the aim controller.
        if (live_scene_ok && vis_scene && snapshot) {
            baseline::Vec3 vis_eye{};
            if (baseline::skeleton::camera_eye_from_vp(snapshot->view_projection, vis_eye)) {
                const double now_ms = std::chrono::duration<double, std::milli>(Clock::now().time_since_epoch()).count();
                if (vis_vis_cache.size() > 128) vis_vis_cache.clear();
                int vis_budget = 4;
                for (auto &t : scene.targets) {
                    auto it = vis_vis_cache.find(t.id);
                    const bool fresh = it != vis_vis_cache.end() && now_ms - it->second.first < 150.0;
                    if (!fresh && vis_budget > 0) {
                        for (const auto &e : snapshot->entities) {
                            if (e.id != t.id || e.bones.size() <= 3) continue;
                            const auto &h = e.bones[3];
                            const bool ok = !vis_scene->occluded({static_cast<float>(vis_eye.x), static_cast<float>(vis_eye.y), static_cast<float>(vis_eye.z)},
                                                                 {static_cast<float>(h.x), static_cast<float>(h.y), static_cast<float>(h.z)});
                            it = vis_vis_cache.insert_or_assign(t.id, std::make_pair(now_ms, ok)).first;
                            --vis_budget;
                            break;
                        }
                    }
                    if (it != vis_vis_cache.end()) t.visible = it->second.second;
                }
            }
        }
        if (live_scene_ok) {
            // Predict target motion once per newly captured snapshot (extrapolate bones by their
            // estimated velocity); later render frames of the same snapshot reuse that scene with
            // the refreshed snapshot age so the velocity estimate is never fed duplicate frames.
            if (snapshot->sequence != live_pred_seq) {
                const double ms = std::chrono::duration<double, std::milli>(snapshot->captured.time_since_epoch()).count();
                live_predictor.apply(scene, cfg.aim, ms);
                live_pred_seq = snapshot->sequence;
                live_pred_scene = scene;
            } else if (live_pred_scene) {
                scene = *live_pred_scene;
                scene.age_ms = std::chrono::duration<double, std::milli>(Clock::now() - snapshot->captured).count();
            }
        } else {
            live_pred_scene.reset();
            live_pred_seq = 0;
        }
        // Triggerbot: target bone inside hit_radius_px of the screen centre + max distance + FOV gate,
        // reaction_time dwell, fire_delay spacing, continuous_fire / always_on / key held semantics.
        if (live_scene_ok) trigger_out = trigger_ctrl.step(scene, cfg.trigger, std::clamp(frame_ms, 1.0, 500.0) / 1000.0, trigger_active, ads_on);
        else { trigger_ctrl.reset(); trigger_out = {}; }
        const bool want_click = cfg.trigger.enabled && trigger_out.fire;
#ifdef GOJI_HAVE_MAKCU
        // MAKCU pulse on fire: the click is released at the next frame without a fire event.
        if (cfg.live_aim && cfg.trigger.enabled && abc_makcu.connected()) {
            if (want_click && !trigger_mouse_down) { abc_makcu.down(baseline::Button::Left); trigger_mouse_down = true; }
            else if (!want_click && trigger_mouse_down) { abc_makcu.up(baseline::Button::Left); trigger_mouse_down = false; }
        } else if (trigger_mouse_down) { abc_makcu.up(baseline::Button::Left); trigger_mouse_down = false; }
#endif
        if (!live_scene_ok || !cfg.aim.enabled || !active) {
            live_ctrl.reset();
            live_accum = 0;
            live_output = {};
            live_output.status = !cfg.aim.enabled ? baseline::aim::Status::Disabled
                               : !active           ? baseline::aim::Status::Inactive
                                                   : baseline::aim::Status::NoTarget;
            return;
        }
        if (!std::isfinite(frame_ms) || frame_ms < 0) {
            live_ctrl.reset();
            live_accum = 0;
            return;
        }
        const double admitted = std::min(frame_ms, 50.0);
        live_dropped_ms += frame_ms - admitted;
        live_accum += admitted;
        while (live_accum >= 1.0 && live_frame_ticks < 50) {
            live_output = live_ctrl.step(scene, cfg.aim, 0.001, true, true, ads_on);
            live_accum -= 1.0;
            ++live_frame_ticks;
            ++live_ticks;
            live_frame_dx += live_output.dx;
            live_frame_dy += live_output.dy;
            intents.emplace_back(live_output.dx, live_output.dy);
        }
    }

    // Advance the aim controllers for this render frame: the synthetic lab simulation always
    // runs (it feeds the reticle preview); the live controller runs when live aim is enabled.
    // The selected controller's per-tick raw reports are observed for ABCurves history and
    // dispatched to the MAKCU mouse wrapper (when connected) or the dry-run transport.
    void tick_aim(double frame_ms, int profile_idx, bool focused, bool allow_input,
                  const std::array<bool, 256>& down, const std::array<bool, 256>& pressed) {
        if (profile_idx < 0 || profile_idx > 2) return;
        persist_loot_config(profile_idx);
        auto& cfg = profiles[profile_idx].aim;
        auto before = aim::encode(cfg);
        // Activation key = captured Windows VK code, read from the global key poll
        // (GetAsyncKeyState). Live aim therefore works while the game - not GojiWare - is the
        // focused window; the fixture lab stays local to this window.
        const bool capturing = key_capture.target != nullptr;
        bool allow = allow_input && !capturing && (focused || cfg.live_aim);
        if (!allow) aim_latched = false;
        const int key = std::clamp(cfg.key, 0, 255);
        std::array<bool, 256> key_down = down, key_pressed = pressed;
#ifdef GOJI_HAVE_MAKCU
        // Live aim: bring the MAKCU output online as soon as the aimbot is enabled so the Aim
        // page shows the real connection state (never a silent dry-run).
        if (cfg.live_aim && cfg.aim.enabled && !capturing) makcu_auto_connect();
        // MAKCU hardware buttons: the mouse used on the game PC is plugged into the MAKCU device
        // and its five buttons are reported through the SDK's serial button monitor
        // (km.buttons(1), cached in the button mask).  GetAsyncKeyState only sees this PC's
        // mouse, so the aim activation key (e.g. Mouse 1 = VK_LBUTTON) never fired from the
        // MAKCU mouse; merge the MAKCU button edges into the VK state used for activation.
        if (cfg.live_aim && abc_makcu.connected()) {
            constexpr baseline::Button btn[5] = {baseline::Button::Left, baseline::Button::Right, baseline::Button::Middle,
                                                 baseline::Button::Side1, baseline::Button::Side2};
            constexpr int vk[5] = {0x01, 0x02, 0x04, 0x05, 0x06}; // VK_LBUTTON, RBUTTON, MBUTTON, XBUTTON1/2
            static std::array<bool, 5> prev{};
            for (int i = 0; i < 5; ++i) {
                bool st = false;
                const bool ok = abc_makcu.state(btn[i], st);
                const bool now_down = ok && st;
                if (now_down) key_down[vk[i]] = true;
                if (now_down && !prev[i]) key_pressed[vk[i]] = true;
                prev[i] = now_down;
            }
            // Fallback for firmware that does not push button-monitor events: the SDK's latched
            // catch command (km.catch_ml() etc.) reports a press since the previous call.  Poll it
            // for the bound mouse-button key at most every 8 ms.
            const int mi = key == 0x01 ? 0 : key == 0x02 ? 1 : key == 0x04 ? 2 : key == 0x05 ? 3 : key == 0x06 ? 4 : -1;
            static Clock::time_point last_catch{};
            const auto now = Clock::now();
            if (mi >= 0 && now - last_catch >= std::chrono::milliseconds(8)) {
                last_catch = now;
                if (abc_makcu.catch_press(btn[mi]) == 1) {
                    key_pressed[vk[mi]] = true;
                    key_down[vk[mi]] = true;
                }
            }
        }
#endif
        if (allow && cfg.activation == 1 && key_pressed[key]) aim_latched = !aim_latched;
        bool active = allow && (cfg.activation == 2 || (cfg.activation == 1 ? aim_latched : key_down[key]));
        aim_sim.camera.horizontal_fov = ads ? cfg.ads_fov : cfg.hip_fov;
        aim_sim.camera.width = 389;
        aim_sim.camera.height = 205;
        if (before != aim::encode(cfg)) suspend_aim();
        aim_sim.advance(frame_ms, cfg.aim, active, allow, ads);
        std::vector<std::pair<int, int>> synthetic, live;
        aim_sim.drain_reports(sim_reports_seen, synthetic);
        vis_map_setting = profiles[profile_idx].settings.vis_map;
        // Trigger activation: always_on or either bound trigger key held.
        const bool trigger_active = cfg.trigger.always_on ||
            (cfg.trigger.key > 0 && cfg.trigger.key < 256 && key_down[cfg.trigger.key]) ||
            (cfg.trigger.second_key > 0 && cfg.trigger.second_key < 256 && key_down[cfg.trigger.second_key]);
        if (cfg.live_aim) tick_live_aim(cfg, frame_ms, active, ads, live, trigger_active);
        else {
            live_ctrl.reset();
            live_accum = 0;
            live_frame_dx = live_frame_dy = live_frame_ticks = 0;
            live_output = {};
            live_output.status = baseline::aim::Status::Disabled;
            trigger_ctrl.reset(); trigger_out = {};
#ifdef GOJI_HAVE_MAKCU
            if (trigger_mouse_down) { abc_makcu.up(baseline::Button::Left); trigger_mouse_down = false; }
#endif
        }
        const auto &intents = cfg.live_aim ? live : synthetic;
        for (const auto &[dx, dy] : intents) abc_observe(dx, dy);
        out_frame_dx = out_frame_dy = 0;
        for (const auto &[dx, dy] : intents) {
            out_frame_dx += dx;
            out_frame_dy += dy;
        }
        out_hist[out_hist_pos++ % out_hist.size()] = std::abs(out_frame_dx) + std::abs(out_frame_dy);
        if (cfg.abc_enabled) {
            // ABCurves shapes each 1 ms controller report individually.
            for (const auto &[dx, dy] : intents) aim_dispatch(cfg, dx, dy);
        } else {
            // Raw output: sum the 1 ms controller ticks of this frame into ONE mouse move, so the
            // MAKCU serial link gets one short command per frame instead of up to 50.
            int sx = 0, sy = 0;
            for (const auto &[dx, dy] : intents) {
                sx += dx;
                sy += dy;
            }
            aim_dispatch(cfg, std::clamp(sx, -32767, 32767), std::clamp(sy, -32767, 32767));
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

// Presentation-only ESP painter shared by the Visuals previews and the overlay/fuser.
// Coordinates come exclusively from the completed snapshot already in memory.
// `cfg` carries the global snapshot settings (stale window, label color, default box color);
// `vis` (Visuals > Players / AI) holds the per-category style and the category filter:
//   * vis.players.enabled / vis.ai.enabled hide a whole category;
//   * per category: box / corner / fill / box_thickness / custom color / name / distance /
//     health bar / skeleton / skeleton_thickness / label size.
// The Snapshot tab (cfg.boxes / skeleton / labels ...) acts as the master enable gate.
inline void draw_entities(ImDrawList* draw, const Snapshot* s, const baseline::ui::Settings& cfg,
                          const baseline::visuals::Settings* vis, bool enabled, ImVec2 origin, ImVec2 size,
                          float scale = 1.f) {
    if (!enabled || !s || !s->world_ready) return;
    if (std::chrono::duration<double, std::milli>(Clock::now() - s->captured).count() > cfg.stale_ms) return;
    draw->PushClipRect(origin, ImVec2(origin.x + size.x, origin.y + size.y), true);
    // ref crosshair overlay (Settings > crosshair_*, defaults from ref Marathon.ini): drawn at the
    // centre of the overlay region when enabled; stays behind the entity ESP.
    if (vis && vis->crosshair_enabled) {
        const float cx = origin.x + size.x * 0.5f, cy = origin.y + size.y * 0.5f;
        const float sz = std::clamp(vis->crosshair_size, 2.f, 100.f) * scale;
        const float gap = std::clamp(vis->crosshair_gap, 0.f, 50.f) * scale;
        const float th = std::clamp(vis->crosshair_thickness, 0.5f, 10.f) * scale;
        const int style = std::clamp(vis->crosshair_style, 0, 2);
        const float a = std::clamp(vis->crosshair_opacity, 0.f, 1.f);
        const ImU32 cc = ImGui::ColorConvertFloat4ToU32(ImVec4(1.f, 1.f, 1.f, a));
        const float ow = std::clamp(vis->crosshair_outline_width, 0.5f, 5.f) * scale;
        const ImU32 oc = ImGui::ColorConvertFloat4ToU32(ImVec4(0.f, 0.f, 0.f, a));
        auto seg = [&](float x0, float y0, float x1, float y1) {
            if (vis->crosshair_outline) draw->AddLine(ImVec2(x0, y0), ImVec2(x1, y1), oc, th + 2.f * ow);
            draw->AddLine(ImVec2(x0, y0), ImVec2(x1, y1), cc, th);
        };
        if (style != 2) {
            seg(cx - gap - sz, cy, cx - gap, cy);
            seg(cx + gap, cy, cx + gap + sz, cy);
            seg(cx, cy - gap - sz, cx, cy - gap);
            seg(cx, cy + gap, cx, cy + gap + sz);
        }
        if (vis->crosshair_center_dot || style == 2) {
            const float r = std::max(1.f, th * 1.1f);
            if (vis->crosshair_outline) draw->AddCircleFilled(ImVec2(cx, cy), r + ow, oc, 12);
            draw->AddCircleFilled(ImVec2(cx, cy), r, cc, 12);
        }
    }
    auto color = [](const std::array<float, 4>& c) {
        return ImGui::ColorConvertFloat4ToU32(ImVec4(c[0], c[1], c[2], c[3]));
    };
    Vec3 eye{};
    const bool have_eye = skeleton::camera_eye_from_vp(s->view_projection, eye);
    // Looser projection for drawing: joints just outside the viewport still connect (the draw
    // list clips lines to the rectangle) instead of dropping the bone; points behind the near
    // plane or wildly off screen are rejected.
    auto loose = [&](Vec3 p) -> std::optional<Point> {
        const auto& m = s->view_projection.m;
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return {};
        const double x = m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3];
        const double y = m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7];
        const double w = m[12] * p.x + m[13] * p.y + m[14] * p.z + m[15];
        if (!(w > 1e-4) || !std::isfinite(w)) return {};
        const double nx = x / w, ny = y / w;
        if (!std::isfinite(nx) || !std::isfinite(ny) || std::abs(nx) > 3.0 || std::abs(ny) > 3.0) return {};
        return Point{(nx + 1) * size.x / 2, (1 - ny) * size.y / 2};
    };
    std::size_t index = 0;
    for (const auto& e : s->entities) {
        if (e.kind == EntityKind::Loot) {
            // Loot / container markers: per-item on/off overrides, favourites with custom colour/size/
            // style, otherwise the category / tier / item-container-object filters.
            if (!vis || !vis->loot_style.enabled) continue;
            const auto &ls = vis->loot_style;
            const std::uint64_t key = (e.is_item && e.item_id) ? loot::item_key(e.item_id) : (e.def ? loot::def_key(e.def) : 0);
            const auto *fav = key ? ls.find_fav(key) : nullptr;
            if (!fav) {
                if (key && baseline::visuals::LootStyle::has_key(ls.on, key)) {
                    // explicitly enabled in the catalogue: beats category / tier rules
                } else if (key && baseline::visuals::LootStyle::has_key(ls.off, key)) {
                    continue;
                } else {
                    if (e.is_item) { if (!ls.items) continue; }
                    else if (e.def) { if (!ls.containers) continue; }
                    else { if (!ls.objects) continue; }
                    if (e.category < 5 && !ls.category_on[e.category]) continue;
                    if (e.tier < ls.min_tier) continue;
                }
            }
            if (ls.hide_opened && e.opened) continue;
            double dist = 0;
            if (have_eye) {
                const double dx = e.feet.x - eye.x, dy = e.feet.y - eye.y, dz = e.feet.z - eye.z;
                dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            }
            if (dist > ls.max_distance) continue;
            auto p = project(e.head, s->view_projection, size.x, size.y);
            if (!p) continue;
            const std::array<float, 4> cc = fav ? fav->color
                : ((ls.color_by_category && e.category < 5) ? ls.category_colors[e.category] : ls.color);
            const ImU32 lc = color(cc);
            const float mscale = fav ? std::clamp(fav->size, 0.5f, 3.f) : 1.f;
            const int style = fav ? std::clamp(fav->style, 0, 2) : 0;
            const ImVec2 sp(origin.x + static_cast<float>(p->x), origin.y + static_cast<float>(p->y));
            if (ls.marker) {
                const float r = 4.5f * scale * mscale;
                const ImTextureID ltex = esp_icon(loot_icon_name(e.category, e.is_item, e.def != 0));
                if (ltex) {
                    const float isz = 22.f * scale * mscale;
                    draw->AddImage(ltex, ImVec2(sp.x - isz * 0.5f, sp.y - isz * 0.5f), ImVec2(sp.x + isz * 0.5f, sp.y + isz * 0.5f), ImVec2(0, 0), ImVec2(1, 1), lc);
                    if (style == 2) draw->AddCircle(sp, isz * 0.75f, lc, 20, 1.5f * scale);
                } else if (style == 1) {
                    // cross / X marker
                    const float d = r * 0.85f;
                    draw->AddLine(ImVec2(sp.x - d, sp.y - d), ImVec2(sp.x + d, sp.y + d), lc, 1.8f * scale);
                    draw->AddLine(ImVec2(sp.x - d, sp.y + d), ImVec2(sp.x + d, sp.y - d), lc, 1.8f * scale);
                    draw->AddCircleFilled(sp, r * 0.38f, lc, 12);
                } else {
                    draw->AddCircleFilled(sp, r, lc, 16);
                    if (style == 2) draw->AddCircle(sp, r * 1.25f, lc, 20, 1.5f * scale);
                    else draw->AddCircle(sp, r * 1.55f, lc, 16, 1.5f * scale);
                }
            }
            if (ls.label) {
                std::string lab = e.name.empty() ? std::string("Loot") : e.name;
                if (ls.distance) {
                    char b[32];
                    std::snprintf(b, sizeof(b), " | %.0f m", dist);
                    lab += b;
                }
                const float fs = 13.f * scale * (fav ? 0.85f + 0.15f * mscale : 1.f);
                draw->AddText(nullptr, fs, ImVec2(sp.x + 10 * scale, sp.y - fs * 0.5f), lc, lab.c_str());
            }
            continue;
        }
        const bool stagger = (index++ & 1) != 0;
        const baseline::visuals::ActorStyle* a =
            vis ? (e.kind == EntityKind::AI ? &vis->ai : (e.team ? &vis->team : &vis->players)) : nullptr;
        if (a && !a->enabled) continue; // category filter
        if (vis && vis->hide_team_esp && a == &vis->team) continue; // ref hide_team_esp
        // ref ESP interpolation (esp_interp_enabled / esp_smooth_extra_ms): exponential smoothing of the
        // world feet/head position per entity id across render frames (presentation only).
        Vec3 efeet = e.feet, ehead = e.head;
        if (vis && vis->esp_interp_enabled && e.kind != EntityKind::Loot) {
            struct Sm { Vec3 f, h; Clock::time_point t; };
            static std::unordered_map<std::uint64_t, Sm> sm;
            const auto now_t = Clock::now();
            if (sm.size() > 128) { // prune entities that vanished (session change / new ids)
                for (auto p = sm.begin(); p != sm.end();) {
                    if (std::chrono::duration<double>(now_t - p->second.t).count() > 2.0) p = sm.erase(p); else ++p;
                }
            }
            auto it = sm.find(e.id);
            if (it == sm.end()) sm.emplace(e.id, Sm{e.feet, e.head, now_t});
            else {
                const double dt = std::chrono::duration<double>(now_t - it->second.t).count();
                const double tau = (std::clamp(double(vis->esp_smooth_extra_ms), 0.0, 250.0) + 16.67) / 1000.0;
                const double k = dt > 0 ? 1.0 - std::exp(-dt / tau) : 1.0;
                it->second.f.x += (e.feet.x - it->second.f.x) * k; it->second.f.y += (e.feet.y - it->second.f.y) * k; it->second.f.z += (e.feet.z - it->second.f.z) * k;
                it->second.h.x += (e.head.x - it->second.h.x) * k; it->second.h.y += (e.head.y - it->second.h.y) * k; it->second.h.z += (e.head.z - it->second.h.z) * k;
                it->second.t = now_t; efeet = it->second.f; ehead = it->second.h;
            }
        }
        const bool show_box = cfg.boxes && (!a || a->box);
        const bool show_fill = a ? a->fill : cfg.filled;
        const bool show_corner = a ? a->corner : cfg.corner_boxes;
        const float box_w = (a ? a->box_thickness : cfg.box_thickness) * scale;
        const ImU32 box_col = (a && a->custom_color) ? color(a->color) : color(cfg.box_color);
        const bool show_skeleton = cfg.skeletons && (!a || a->skeleton);
        const float skel_w = (a ? a->skeleton_thickness : cfg.box_thickness) * scale;
        const ImU32 skel_col = (a && a->custom_skeleton_color) ? color(a->skeleton_color) : color(cfg.text_color);
        const bool show_health = cfg.health_bars && (!a || a->health);
        const bool show_name = a ? a->name : cfg.labels;
        const bool show_dist = a && a->distance;
        const bool show_label = cfg.labels && (show_name || show_dist);
        const float font_px = a ? a->label_size : cfg.font_px;
        // Stat-table driven dead-body hiding for players: health 0 (set by the stat-table reader) hides the box/skeleton.
        if (e.kind == EntityKind::Player && e.health == 0.f) continue;
        const bool skeleton_entity = e.bones.size() == bone_parents.size();
        std::array<std::optional<Point>, 14> pts{};
        if (skeleton_entity)
            for (std::size_t i = 0; i < e.bones.size(); ++i) pts[i] = loose(e.bones[i]);
        const bool outline_on = vis && vis->esp_outline;
        const ImU32 outline_col = outline_on ? color(vis->esp_outline_color) : 0;
        if (show_skeleton && skeleton_entity)
            for (std::size_t i = 1; i < bone_parents.size(); ++i) {
                const auto& pa = pts[i];
                const auto& pb = pts[bone_parents[i]];
                if (pa && pb) {
                    const ImVec2 p0(origin.x + static_cast<float>(pa->x), origin.y + static_cast<float>(pa->y));
                    const ImVec2 p1(origin.x + static_cast<float>(pb->x), origin.y + static_cast<float>(pb->y));
                    if (outline_on && vis->esp_skel_outline_px > 0.f)
                        draw->AddLine(p0, p1, outline_col, skel_w + 2.f * vis->esp_skel_outline_px * scale);
                    draw->AddLine(p0, p1, skel_col, skel_w);
                }
            }
        // ref facing line: horizontal forward from the chest, perpendicular to the shoulder line
        // (l_sh -> r_sh) x world up.  Only for 14-joint skeleton entities.
        if (vis && vis->facing_enabled && skeleton_entity && e.bones.size() == 14) {
            const Vec3 &ls = e.bones[4], &rs = e.bones[7], &chest = e.bones[1];
            const double rx = rs.x - ls.x, ry = rs.y - ls.y;
            double fxv = ry, fyv = -rx;
            const double fl = std::sqrt(fxv * fxv + fyv * fyv);
            if (fl > 1e-6) {
                fxv /= fl; fyv /= fl;
                const double ln = std::clamp(double(vis->facing_length), 0.2, 5.0);
                const Vec3 tip{chest.x + fxv * ln, chest.y + fyv * ln, chest.z};
                auto pc = loose(chest), ptip = loose(tip);
                if (pc && ptip) {
                    const ImVec2 q0(origin.x + static_cast<float>(pc->x), origin.y + static_cast<float>(pc->y));
                    const ImVec2 q1(origin.x + static_cast<float>(ptip->x), origin.y + static_cast<float>(ptip->y));
                    if (outline_on) draw->AddLine(q0, q1, outline_col, 3.5f * scale);
                    draw->AddLine(q0, q1, skel_col, 1.5f * scale);
                }
            }
        }
        // Box from head/feet. For the skeleton feed these are the rig root and root + 1.66 m
        // (fixed standing height; 2.27 m for collapsed / 2.2 m rigs), so the box does not wobble
        // with the animated limb joints.
        auto head = project(ehead, s->view_projection, size.x, size.y);
        auto feet = project(efeet, s->view_projection, size.x, size.y);
        if (!head || !feet) continue;
        const float height = static_cast<float>(std::abs(head->y - feet->y));
        if (height < 2 * scale) continue;
        const ImVec2 a0(origin.x + static_cast<float>(feet->x) - height * .25f,
                        origin.y + static_cast<float>(std::min(head->y, feet->y)));
        const ImVec2 b0(a0.x + height * .5f, a0.y + height);
        if (show_box && show_fill)
            draw->AddRectFilled(a0, b0, (box_col & 0x00ffffffu) | 0x25000000u);
        if (show_box) {
            if (outline_on && vis->esp_box_outline_px > 0.f) {
                const float ow = box_w + 2.f * vis->esp_box_outline_px * scale;
                if (show_corner) baseline::ui::goji::corners(draw, a0, b0, outline_col, ow);
                else draw->AddRect(a0, b0, outline_col, 0, 0, ow);
            }
            if (show_corner) baseline::ui::goji::corners(draw, a0, b0, box_col, box_w);
            else draw->AddRect(a0, b0, box_col, 0, 0, box_w);
        }
        if (show_health) {
            draw->AddRectFilled(ImVec2(a0.x - 7 * scale, a0.y), ImVec2(a0.x - 3 * scale, b0.y), IM_COL32(32, 44, 56, 255));
            draw->AddRectFilled(ImVec2(a0.x - 7 * scale, b0.y - height * std::clamp(e.health / 100.f, 0.f, 1.f)),
                                ImVec2(a0.x - 3 * scale, b0.y), box_col);
        }
        // Shield bar (ActorStyle::shield, Entity.shield 0..1 from the stat-table probe).
        if (a && a->shield && e.shield > 0.f) {
            draw->AddRectFilled(ImVec2(a0.x - 12 * scale, a0.y), ImVec2(a0.x - 8 * scale, b0.y), IM_COL32(32, 44, 56, 255));
            draw->AddRectFilled(ImVec2(a0.x - 12 * scale, b0.y - height * std::clamp(e.shield, 0.f, 1.f)),
                                ImVec2(a0.x - 8 * scale, b0.y), IM_COL32(90, 200, 255, 255));
        }
        if (show_label) {
            std::string label;
            if (show_name) {
                label = e.name.empty() ? e.label : e.name;
                label += " | " + std::to_string(static_cast<int>(std::clamp(e.health, 0.f, 1000000.f))) + " HP";
                if (e.downed) label += " [DOWNED]";
                // ref shell / backpack / held-weapon presentation (ActorStyle::shell_names / backpack).
                if (a && a->shell_names && !e.shell_name.empty()) label += " | " + e.shell_name;
                if (a && a->backpack && e.have_backpack && !e.backpack_name.empty()) label += " | " + e.backpack_name;
                if (a && a->shell_names && !e.held_weapon_name.empty()) label += " | " + e.held_weapon_name;
            }
            if (show_dist) {
                double dist = 0;
                if (have_eye) {
                    const double dx = e.feet.x - eye.x, dy = e.feet.y - eye.y, dz = e.feet.z - eye.z;
                    dist = std::sqrt(dx * dx + dy * dy + dz * dz);
                }
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%.0f m", dist);
                if (!label.empty()) label += " | ";
                label += buf;
            }
            const float fs = font_px * scale;
            const float width = static_cast<float>(label.size()) * fs * 0.56f;
            const float lx = std::clamp((a0.x + b0.x) * .5f - width * .5f, origin.x + 2.f, origin.x + size.x - width - 2.f);
            draw->AddText(nullptr, fs, ImVec2(lx, a0.y - (font_px + 4) * scale - (stagger ? fs * 1.15f : 0.f)),
                          color(cfg.text_color), label.c_str());
        }
        // ref shell icon badge (ActorStyle::shell_icons): first letter of the shell name in a small tag.
        if (a && a->shell_icons && !e.shell_name.empty()) {
            const float bs = 15.f * scale;
            const ImVec2 p1(b0.x, a0.y);
            draw->AddRectFilled(ImVec2(p1.x, p1.y), ImVec2(p1.x + bs, p1.y + bs), (box_col & 0x00ffffffu) | 0x66000000u, 3.f);
            char ch[2] = {e.shell_name[0], 0};
            draw->AddText(nullptr, bs * 0.75f, ImVec2(p1.x + 3.f * scale, p1.y + 1.f * scale), box_col, ch);
        }
        // ref AI icon badge (Settings.ai_icons / ai_icon_size, ref default 18.4324).
        if (vis && vis->ai_icons && e.kind == EntityKind::AI) {
            const float bs = std::clamp(vis->ai_icon_size, 8.f, 48.f) * scale;
            const ImVec2 p1(b0.x, a0.y);
            ImTextureID atex = esp_icon("monster_generic");
            if (!atex) atex = esp_icon("monster_human");
            if (atex) draw->AddImage(atex, ImVec2(p1.x, p1.y), ImVec2(p1.x + bs, p1.y + bs));
            else {
                draw->AddRectFilled(ImVec2(p1.x, p1.y), ImVec2(p1.x + bs, p1.y + bs), IM_COL32(20, 26, 36, 190), 3.f);
                draw->AddRect(ImVec2(p1.x, p1.y), ImVec2(p1.x + bs, p1.y + bs), color(cfg.text_color), 3.f, 0, 1.f * scale);
                draw->AddText(nullptr, bs * 0.55f, ImVec2(p1.x + bs * 0.22f, p1.y + bs * 0.18f), color(cfg.text_color), "AI");
            }
        }
    }
    draw->PopClipRect();
}


// Overlay player list: every player in the snapshot (non-AI), grouped by squad (team id from
// PlayerArray slot +0x130, i.e. the squad they loaded in with), local squad first, then other
// squads, players sorted by distance inside each squad.
inline void draw_player_list(ImDrawList* draw, const Snapshot* s, const baseline::ui::Settings& cfg,
                             const baseline::visuals::Settings* vis, ImVec2 origin, float scale = 1.f) {
    if (!s || !s->world_ready) return;
    if (std::chrono::duration<double, std::milli>(Clock::now() - s->captured).count() > cfg.stale_ms) return;
    Vec3 eye{};
    const bool have_eye = skeleton::camera_eye_from_vp(s->view_projection, eye);
    struct Row {
        const Entity* e;
        double dist;
    };
    std::vector<Row> rows;
    for (const auto& e : s->entities) {
        if (e.kind != EntityKind::Player) continue;
        double dist = 0;
        if (have_eye) {
            const double dx = e.feet.x - eye.x, dy = e.feet.y - eye.y, dz = e.feet.z - eye.z;
            dist = std::sqrt(dx * dx + dy * dy + dz * dz);
        }
        rows.push_back({&e, dist});
    }
    std::uint32_t local_tid = 0;
    bool have_local = false;
    for (const auto& r : rows)
        if (r.e->team) { local_tid = r.e->team_id; have_local = true; break; }
    // Squad order: local squad first, then other known squads ascending, unknown (0) last.
    std::vector<std::uint32_t> order;
    for (const auto& r : rows)
        if (std::find(order.begin(), order.end(), r.e->team_id) == order.end()) order.push_back(r.e->team_id);
    auto is_local = [&](std::uint32_t tid) { for (const auto& r : rows) if (r.e->team && r.e->team_id == tid) return true; return false; };
    std::sort(order.begin(), order.end(), [&](std::uint32_t a, std::uint32_t b) {
        const bool la = is_local(a), lb = is_local(b);
        if (la != lb) return la;
        if ((a == 0) != (b == 0)) return b == 0;
        return a < b;
    });
    const float fs = 14.f * scale, line = 20.f * scale, hfs = 12.f * scale;
    const float width = 250.f * scale;
    const float h = (30.f + (rows.size() + order.size()) * 20.f + 8.f) * scale;
    draw->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + h), IM_COL32(8, 12, 18, 190), 6.f * scale);
    draw->AddRect(origin, ImVec2(origin.x + width, origin.y + h), IM_COL32(70, 80, 100, 160), 6.f * scale);
    char hd[48];
    std::snprintf(hd, sizeof hd, "PLAYERS %d  |  SQUADS %d", static_cast<int>(rows.size()), static_cast<int>(order.size()));
    draw->AddText(nullptr, fs, ImVec2(origin.x + 10.f * scale, origin.y + 6.f * scale), IM_COL32(255, 255, 255, 235), hd);
    float y = origin.y + 30.f * scale;
    for (const std::uint32_t tid : order) {
        const bool mine = is_local(tid);
        const ImU32 hc = mine ? ((vis && vis->team.custom_color)
                                     ? ImGui::ColorConvertFloat4ToU32(ImVec4(vis->team.color[0], vis->team.color[1], vis->team.color[2], 1.f))
                                     : IM_COL32(97, 255, 140, 255))
                              : ((vis && vis->players.custom_color)
                                     ? ImGui::ColorConvertFloat4ToU32(ImVec4(vis->players.color[0], vis->players.color[1], vis->players.color[2], 1.f))
                                     : IM_COL32(255, 94, 172, 255));
        std::string head = mine ? "YOUR SQUAD" : (tid == 0 ? std::string("UNKNOWN SQUAD") : "SQUAD " + std::to_string(tid));
        if (tid != 0) head += "  (team " + std::to_string(tid) + ")";
        int cnt = 0;
        for (const auto& r : rows) if (r.e->team_id == tid) ++cnt;
        head += "  " + std::to_string(cnt);
        draw->AddLine(ImVec2(origin.x + 8.f * scale, y + line * 0.5f), ImVec2(origin.x + width - 8.f * scale, y + line * 0.5f),
                      (hc & 0x00ffffffu) | 0x40000000u, 1.f * scale);
        draw->AddText(nullptr, hfs, ImVec2(origin.x + 10.f * scale, y + 4.f * scale), hc, head.c_str());
        y += line;
        for (const auto& r : rows) {
            if (r.e->team_id != tid) continue;
            const Entity& e = *r.e;
            const ImU32 c = hc;
            draw->AddCircleFilled(ImVec2(origin.x + 20.f * scale, y + fs * 0.5f), 3.3f * scale, c);
            const std::string nm = e.name.empty() ? "player" : e.name;
            draw->AddText(nullptr, fs, ImVec2(origin.x + 30.f * scale, y), c, nm.c_str());
            char tail[40];
            std::snprintf(tail, sizeof tail, "%.0f HP  %.0fm", e.health, r.dist);
            const float tw = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0, tail).x;
            draw->AddText(nullptr, fs, ImVec2(origin.x + width - 10.f * scale - tw, y), IM_COL32(230, 235, 245, 230), tail);
            y += line;
        }
    }
}

} // namespace goji_app
