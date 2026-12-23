#pragma once
// Live-scene adapter: turns a completed Snapshot (view @ projection + 14-joint skeleton
// entity) into the pure controller's camera frame. No memory reads or device access here.
#include "baseline/aim/controller.hpp"
#include "baseline/core/snapshot.hpp"
#include "baseline/games/vischeck.hpp"
#include <unordered_map>
#include <chrono>
#include <cmath>

namespace baseline::aim {

// Snapshot::view_projection is M = transpose(view * projection): clip = M * [x,y,z,1]^T.
// In the row-vector perspective convention the rows of M are already camera-space axes:
//   row0 = p00 * (R, t.x),  row1 = p11 * (U, t.y),  row3 = (F, -t.z) = (F, -eye.F)
// so x_cam = row0 . p / p00,  y_cam = row1 . p / p11 and w = forward = row3 . p.
// The controller camera is placed at the origin, yaw = pitch = 0, +Z forward; its horizontal
// FOV is recovered from the projection focal term p00 = sqrt(row0.xyz^2) as 2 atan(1 / p00).
// Bones: the 14-joint contract (bone_parents order) maps to the six controller bones
// Head=3, Chest=1, Pelvis=0, Neck=2, RightShoulder=7, LeftShoulder=4.
inline bool scene_from_snapshot(const Snapshot &s, Scene &scene, double &hfov_deg,
                                const baseline::vischeck::Scene *vis = nullptr,
                                const baseline::Vec3 *eye_world = nullptr) {
    const auto &m = s.view_projection.m;
    const double p00 = std::sqrt(double(m[0]) * m[0] + double(m[1]) * m[1] + double(m[2]) * m[2]);
    const double p11 = std::sqrt(double(m[4]) * m[4] + double(m[5]) * m[5] + double(m[6]) * m[6]);
    if (!(p00 > 0.05) || !(p11 > 0.05) || !std::isfinite(p00) || !std::isfinite(p11)) return false;
    const double hfov = 2.0 * std::atan(1.0 / p00) * 180.0 / 3.14159265358979323846;
    if (!(hfov >= 10.0 && hfov <= 150.0)) return false;
    hfov_deg = hfov;
    scene = Scene{};
    scene.camera.eye = {0, 0, 0};
    scene.camera.yaw = 0;
    scene.camera.pitch = 0;
    scene.camera.horizontal_fov = hfov;
    scene.camera.width = 1920;
    scene.camera.height = 1080;
    scene.generation = 1;
    scene.age_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s.captured).count();
    // World-space basis for motion prediction: the camera-space bones rotate with the view, so
    // the predictor measures velocity from the world-space bones and maps the lead back through w2c.
    scene.world_basis = true;
    scene.w2c = {{{m[0] / p00, m[1] / p00, m[2] / p00}, {m[4] / p11, m[5] / p11, m[6] / p11}, {m[12], m[13], m[14]}}};
    static constexpr int joint_of[6] = {3, 1, 0, 2, 7, 4};
    for (const auto &e : s.entities) {
        if (e.bones.size() != bone_parents.size()) continue; // only the 14-joint skeleton contract
        Target t;
        t.id = e.id;
        t.alive = true;
        t.visible = true;
        t.friendly = e.team; // teammates (Entity.team from PlayerArray slot +0x130) enable skip_friendly
        t.downed = e.downed; // ref aimbot_ignore_downed uses the stat-table downed flag
        // Vischeck (ref aimbot_vischeck / vischeck_enabled): ray from the camera eye to the head bone
        // against the MVIS map (vischeck::Scene, own BVH + Moller-Trumbore).  No map -> always visible.
        if (vis && eye_world && e.bones.size() > 3) {
            // Occlusion is cached per snapshot sequence + entity id: scene_from_snapshot runs every render
            // frame while the same snapshot is reused, so each target is ray-tested once per snapshot.
            static std::uint64_t cache_seq = ~0ULL;
            static std::unordered_map<std::uint64_t, bool> cache_vis;
            if (cache_seq != s.sequence) { cache_seq = s.sequence; cache_vis.clear(); }
            auto cv = cache_vis.find(e.id);
            if (cv == cache_vis.end()) {
                const baseline::Vec3 &head = e.bones[3];
                const bool ok = !vis->occluded({static_cast<float>(eye_world->x), static_cast<float>(eye_world->y), static_cast<float>(eye_world->z)},
                                               {static_cast<float>(head.x), static_cast<float>(head.y), static_cast<float>(head.z)});
                cv = cache_vis.emplace(e.id, ok).first;
            }
            t.visible = cv->second;
        }
        auto to_cam = [&](const baseline::Vec3 &p, Vec3 &out) {
            const double cx = m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3];
            const double cy = m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7];
            const double forward = m[12] * p.x + m[13] * p.y + m[14] * p.z + m[15];
            if (!(forward > 1e-4)) return false; // behind the camera / near plane
            out = {cx / p00, cy / p11, forward};
            return finite(out);
        };
        for (unsigned b = 0; b < bone_count; ++b) {
            const baseline::Vec3 &wp = e.bones[static_cast<std::size_t>(joint_of[b])];
            Vec3 v;
            if (to_cam(wp, v)) { t.bones[b] = v; t.world[b] = Vec3{wp.x, wp.y, wp.z}; }
        }
        scene.targets.push_back(t);
    }
    return !scene.targets.empty();
}

} // namespace baseline::aim
