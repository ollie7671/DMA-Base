#pragma once
// ref triggerbot parity (trigger_* keys in docs/ref-ini-defaults.json):
//   trigger_enabled, trigger_key (VK code, ref default 6 = VK_XBUTTON2), trigger_second_key (0),
//   trigger_always_on (false), trigger_continuous_fire (true), trigger_prediction (false),
//   trigger_hit_radius (5 px around the crosshair), trigger_max_distance (186 m),
//   trigger_reaction_time (0.027 s), trigger_fire_delay (0.003 s), trigger_use_fov (true),
//   trigger_fov (50 deg), trigger_zoom_fov (true), trigger_bone (5), trigger_bone_mask (1).
// The GojiWare Trigger evaluates the aim Scene (camera + targets, same frame as the aim controller)
// and decides when a shot should be fired: a target bone must be within hit_radius_px of the
// screen centre, within max_distance and (when use_fov) within the trigger FOV; after the target
// has been inside the window for reaction_time, fire every fire_delay (or once until release when
// continuous_fire is off).  Friendly targets are skipped; Target::visible is not gated (ref has no
// trigger vischeck setting).
#include "baseline/aim/controller.hpp"
#include <cmath>
#include <cstdint>

namespace baseline::aim {

struct TriggerConfig {
    bool enabled = false;              // opt-in (ref ships trigger_enabled=true)
    int key = 6, second_key = 0;       // Windows VK codes, 0 = unbound (ref trigger_key=6)
    bool always_on = false, continuous_fire = true, prediction = false;
    double hit_radius_px = 5.0;
    double max_distance = 186.0;
    double reaction_time_s = 0.027;
    double fire_delay_s = 0.003;
    bool use_fov = true;
    double fov_deg = 50.0;
    bool zoom_fov = true;
    int bone = 5;                      // controller Bone index (0 Head .. 5 LeftShoulder)
    auto values() const {
        return std::tie(enabled, key, second_key, always_on, continuous_fire, prediction, hit_radius_px,
                        max_distance, reaction_time_s, fire_delay_s, use_fov, fov_deg, zoom_fov, bone);
    }
    bool operator==(const TriggerConfig &b) const { return values() == b.values(); }
};

inline void validate(const TriggerConfig &c) {
    auto in = [](double v, double lo, double hi) { return std::isfinite(v) && v >= lo && v <= hi; };
    if (c.key < 0 || c.key > 255 || c.second_key < 0 || c.second_key > 255 || c.bone < 0 || c.bone > 5 ||
        !in(c.hit_radius_px, 0.5, 100) || !in(c.max_distance, 1, 1000) || !in(c.reaction_time_s, 0, 1) ||
        !in(c.fire_delay_s, 0, 1) || !in(c.fov_deg, 0.5, 90))
        throw std::invalid_argument("Trigger setting outside supported range");
}

struct TriggerOutput {
    bool fire = false;          // a shot should be fired this frame
    bool on_target = false;     // a target is inside the hit window
    double angle_deg = 0, distance = 0;
    std::uint64_t target = 0;
    double dwell_s = 0;         // time the current target has been inside the window
};

class Trigger {
    double clock_{}, acquired_at_{}, last_fire_{};
    std::uint64_t target_{};
    bool need_release_{};
public:
    void reset() { clock_ = acquired_at_ = last_fire_ = 0; target_ = 0; need_release_ = false; }
    // dt in seconds (frame time); active = trigger key held (or always_on).
    TriggerOutput step(const Scene &scene, const TriggerConfig &cfg, double dt, bool active, bool ads) {
        TriggerOutput out;
        try { validate(cfg); } catch (const std::exception &) { reset(); return out; }
        if (!cfg.enabled) { reset(); return out; }
        if (!(dt > 0) || dt > 0.5) { reset(); return out; }
        if (!valid(scene.camera) || scene.targets.size() > 256) { reset(); return out; }
        clock_ += dt;
        const double cx = scene.camera.width * 0.5, cy = scene.camera.height * 0.5;
        const double fov = cfg.use_fov ? (ads && cfg.zoom_fov ? cfg.fov_deg * 0.6 : cfg.fov_deg) : 180.0;
        std::optional<Measurement> best;
        std::uint64_t best_id = 0;
        const unsigned bi = static_cast<unsigned>(cfg.bone);
        for (const auto &target : scene.targets) {
            if (target.id == 0 || !target.alive || target.friendly) continue;
            if (!target.bones[bi]) continue;
            auto m = measure(scene.camera, *target.bones[bi]);
            if (!m || m->distance > cfg.max_distance || m->angle > fov) continue;
            if (std::hypot(m->x - cx, m->y - cy) > cfg.hit_radius_px) continue;
            if (!best || m->angle < best->angle) { best = m; best_id = target.id; }
        }
        if (!best) { target_ = 0; need_release_ = false; return out; }
        if (best_id != target_) { target_ = best_id; acquired_at_ = clock_; }
        out.on_target = true;
        out.target = best_id;
        out.angle_deg = best->angle;
        out.distance = best->distance;
        out.dwell_s = clock_ - acquired_at_;
        if (out.dwell_s < cfg.reaction_time_s) return out;
        if (!active) { need_release_ = false; return out; }
        if (need_release_) return out; // continuous_fire=false: wait for the key release
        if (clock_ - last_fire_ < cfg.fire_delay_s) return out;
        out.fire = true;
        last_fire_ = clock_;
        if (!cfg.continuous_fire) need_release_ = true;
        return out;
    }
};

} // namespace baseline::aim
