#pragma once
// Target motion prediction: estimates each target bone's world velocity from successive
// captured scenes and extrapolates the bones ahead by a configurable lead time. Applying
// this to a Scene before Controller::step makes the aim point lead a moving target instead
// of lagging behind it (the response smoothing has a finite time constant, so an unpredicted
// crosshair settles behind anything that moves at constant velocity).
#include "baseline/aim/controller.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace baseline::aim {

class Predictor {
public:
    // Plausibility bounds: a humanoid in Marathon moves at most ~10-12 m/s; a larger
    // per-frame jump is treated as a teleport/respawn and the velocity is reset.
    static constexpr double max_target_speed_mps = 20.0;
    // The total lead is capped so a stale scene or an extreme setting cannot aim far ahead.
    static constexpr double max_lead_ms = 300.0;
    static constexpr double max_lead_metres = 2.0;
    static constexpr double min_speed_deadband_mps = 0.08;

    struct Track {
        std::array<Vec3, bone_count> velocity{};
        std::array<Vec3, bone_count> last{};
        std::array<Vec3, bone_count> last_w{}; // previous world-space bone positions
        std::array<bool, bone_count> valid{};
        double last_ms{};
        double speed_mps{};  // fastest bone velocity after smoothing (UI telemetry)
        double lead_m{};     // largest extrapolation displacement applied (UI telemetry)
        bool seen{};
    };

    // Update velocity estimates from `scene` (call once per newly captured scene with a
    // monotonic millisecond timestamp) and extrapolate every bone by
    // lead = predict_ms + scene.age_ms. Disabled prediction leaves the scene untouched.
    // When the scene carries a world-space basis (live scene adapter), velocity is measured from
    // the world-space bones and the lead is mapped back into the camera frame - the camera-space
    // bones move whenever the view rotates (mouse movement feeds back into the estimate), so
    // camera-space velocity only works while the view is still.  Without world bones the legacy
    // camera-space path is used.
    void apply(Scene &scene, const Config &cfg, double timestamp_ms) {
        if (!cfg.predict || !std::isfinite(timestamp_ms)) {
            reset();
            return;
        }
        const double lead_s = std::clamp((cfg.predict_ms + std::max(0.0, scene.age_ms)) * 0.001, 0.0, max_lead_ms * 0.001);
        // Velocity time constant: 10 ms (smoothing 0, raw frame-to-frame velocity) .. 110 ms (smoothing 1).
        const double tau = 0.01 + 0.10 * std::clamp(cfg.predict_smoothing, 0.0, 1.0);
        const bool wb = scene.world_basis;
        for (auto &t : scene.targets) {
            if (t.id == 0) continue;
            Track &tr = tracks_[t.id];
            const double dt = (timestamp_ms - tr.last_ms) * 0.001;
            const bool fresh = tr.seen && dt >= 0.00025 && dt <= 0.25;
            const double a = fresh ? 1.0 - std::exp(-dt / tau) : 0.0;
            std::array<Vec3, bone_count> raw{};
            std::array<Vec3, bone_count> vel{};
            for (unsigned b = 0; b < bone_count; ++b) {
                if (t.bones[b]) raw[b] = *t.bones[b];
                Vec3 v{};
                if (wb) {
                    if (t.world[b]) {
                        const Vec3 wp = *t.world[b];
                        if (fresh && tr.valid[b]) {
                            const double inv = 1.0 / dt;
                            const Vec3 d{(wp.x - tr.last_w[b].x) * inv, (wp.y - tr.last_w[b].y) * inv, (wp.z - tr.last_w[b].z) * inv};
                            const double speed = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
                            if (std::isfinite(speed) && speed <= max_target_speed_mps) {
                                const Vec3 &p = tr.velocity[b];
                                v = {p.x + (d.x - p.x) * a, p.y + (d.y - p.y) * a, p.z + (d.z - p.z) * a};
                            }
                        }
                        tr.last_w[b] = wp;
                        tr.valid[b] = true;
                    } else {
                        tr.valid[b] = false;
                    }
                } else {
                    if (fresh && t.bones[b] && tr.valid[b]) {
                        const double inv = 1.0 / dt;
                        const Vec3 d{(raw[b].x - tr.last[b].x) * inv, (raw[b].y - tr.last[b].y) * inv, (raw[b].z - tr.last[b].z) * inv};
                        const double speed = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
                        if (std::isfinite(speed) && speed <= max_target_speed_mps) {
                            const Vec3 &p = tr.velocity[b];
                            v = {p.x + (d.x - p.x) * a, p.y + (d.y - p.y) * a, p.z + (d.z - p.z) * a};
                        }
                    }
                    tr.last[b] = raw[b];
                    tr.valid[b] = static_cast<bool>(t.bones[b]);
                }
                tr.velocity[b] = v;
                vel[b] = v;
            }
            double fastest = 0, largest_lead = 0;
            for (unsigned b = 0; b < bone_count; ++b) {
                if (!t.bones[b] || !tr.valid[b]) continue;
                const Vec3 v = vel[b];
                const double speed = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
                fastest = std::max(fastest, speed);
                if (speed < min_speed_deadband_mps || lead_s <= 0) continue;
                double dx = v.x * lead_s, dy = v.y * lead_s, dz = v.z * lead_s;
                const double disp = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (disp > max_lead_metres) {
                    const double k = max_lead_metres / disp;
                    dx *= k; dy *= k; dz *= k;
                }
                if (wb) {
                    const auto &r0 = scene.w2c[0], &r1 = scene.w2c[1], &r2 = scene.w2c[2];
                    t.bones[b] = Vec3{raw[b].x + r0[0] * dx + r0[1] * dy + r0[2] * dz,
                                      raw[b].y + r1[0] * dx + r1[1] * dy + r1[2] * dz,
                                      raw[b].z + r2[0] * dx + r2[1] * dy + r2[2] * dz};
                } else {
                    t.bones[b] = Vec3{raw[b].x + dx, raw[b].y + dy, raw[b].z + dz};
                }
                largest_lead = std::max(largest_lead, std::min(disp, max_lead_metres));
            }
            tr.speed_mps = fastest;
            tr.lead_m = largest_lead;
            tr.last_ms = timestamp_ms;
            tr.seen = true;
        }
        if (tracks_.size() > 512) {
            for (auto it = tracks_.begin(); it != tracks_.end();) {
                if (timestamp_ms - it->second.last_ms > 1000.0) it = tracks_.erase(it);
                else ++it;
            }
        }
    }

    void reset() noexcept { tracks_.clear(); }

    // Telemetry for the UI: smoothed speed (m/s) and lead (m) of the given target id.
    double speed(uint64_t id) const {
        const auto it = tracks_.find(id);
        return it == tracks_.end() ? 0.0 : it->second.speed_mps;
    }
    double lead(uint64_t id) const {
        const auto it = tracks_.find(id);
        return it == tracks_.end() ? 0.0 : it->second.lead_m;
    }

private:
    std::unordered_map<std::uint64_t, Track> tracks_;
};

} // namespace baseline::aim
