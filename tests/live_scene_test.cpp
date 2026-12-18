#include "baseline/aim/live_scene.hpp"
#include "baseline/core/camera.hpp"
#include "baseline/games/skeleton_feed.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

#define CHECK(x) do { if(!(x)) throw std::runtime_error(std::string("Check failed: ")+ #x); } while(false)
using namespace baseline;

namespace {
struct Cam {
    double eye[3], right[3], up[3], forward[3];
};
Snapshot make_snapshot(const Cam &c, double hfov_deg) {
    // Row-vector view: [p,1] @ view = camera space, so the columns are R, U, -F and the bottom
    // row is t = (-eye.R, -eye.U, eye.F); perspective looking down camera -Z.
    const double p00 = 1.0 / std::tan(hfov_deg * 3.14159265358979323846 / 360.0);
    const double p11 = p00 * 16.0 / 9.0;
    CameraMatrices m{};
    for (int k = 0; k < 3; ++k) {
        m.view[k] = c.right[k];
        m.view[4 + k] = c.up[k];
        m.view[8 + k] = -c.forward[k];
    }
    // The loop above filled rows; transpose the rotation block to columns R, U, -F.
    CameraMatrices r{};
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r.view[i * 4 + j] = m.view[j * 4 + i];
    m.view = r.view;
    m.view[12] = -(c.eye[0] * c.right[0] + c.eye[1] * c.right[1] + c.eye[2] * c.right[2]);
    m.view[13] = -(c.eye[0] * c.up[0] + c.eye[1] * c.up[1] + c.eye[2] * c.up[2]);
    m.view[14] = c.eye[0] * c.forward[0] + c.eye[1] * c.forward[1] + c.eye[2] * c.forward[2];
    m.view[15] = 1.0;
    m.projection[0] = p00;
    m.projection[5] = p11;
    m.projection[10] = -1.0;   // z' = -z_cam + p32
    m.projection[11] = -1.0;   // w' = -z_cam
    m.projection[14] = -0.1;   // depth (z'/w') in (0,1) for forward > 0.1
    Snapshot s;
    s.process_connected = true;
    s.world_ready = true;
    s.captured = std::chrono::steady_clock::now();
    s.view_projection = column_view_projection(m);
    return s;
}
bool near(double a, double b, double eps = 1e-4) { return std::abs(a - b) <= eps; }
}

int main() {
    try {
        // Camera at (10,2,3) looking along +X, up +Y, right = F x U = (0,0,1).
        const Cam cam{{10, 2, 3}, {0, 0, 1}, {0, 1, 0}, {1, 0, 0}};
        const double hfov = 100.0;
        auto snap = make_snapshot(cam, hfov);
        // The camera eye is recoverable from the snapshot view-projection (used for the local-player filter).
        {
            baseline::Vec3 eye;
            CHECK(skeleton::camera_eye_from_vp(snap.view_projection, eye));
            CHECK(near(eye.x, cam.eye[0]) && near(eye.y, cam.eye[1]) && near(eye.z, cam.eye[2]));
            baseline::Matrix ident;
            baseline::Vec3 none;
            CHECK(!skeleton::camera_eye_from_vp(ident, none));
        }
        auto world = [&](double fwd, double r, double u) {
            return Vec3{cam.eye[0] + cam.forward[0] * fwd + cam.right[0] * r + cam.up[0] * u,
                        cam.eye[1] + cam.forward[1] * fwd + cam.right[1] * r + cam.up[1] * u,
                        cam.eye[2] + cam.forward[2] * fwd + cam.right[2] * r + cam.up[2] * u};
        };
        Entity e;
        e.id = 0x534B454C;
        e.label = "skeleton";
        e.health = 100;
        for (int j = 0; j < 14; ++j) e.bones.push_back(world(20.0, 0, 0)); // all joints at one point
        e.bones[3] = world(20.0, 2.0, 1.0);   // head -> target point
        e.bones[1] = world(20.0, -1.0, 0.5);  // chest
        e.bones[0] = world(20.0, 0.0, 0.0);   // pelvis
        e.bones[2] = world(20.0, 0.1, 0.9);   // neck
        e.bones[7] = world(20.0, -0.4, 0.8);  // right shoulder
        e.bones[4] = world(20.0, 0.4, 0.8);   // left shoulder
        e.bones[11] = world(-5.0, 0, 0);      // left foot behind the camera
        snap.entities.push_back(e);
        // A non-skeleton entity (no 14 bones) is ignored.
        Entity other;
        other.id = 7;
        other.head = world(30, 0, 0);
        other.feet = other.head;
        snap.entities.push_back(other);

        aim::Scene scene;
        double got_fov = 0;
        CHECK(aim::scene_from_snapshot(snap, scene, got_fov));
        CHECK(near(got_fov, hfov, 1e-3));
        CHECK(scene.targets.size() == 1);
        const auto &t = scene.targets[0];
        CHECK(t.id == 0x534B454C && t.alive && t.visible && !t.friendly);
        // Head joint -> controller Head bone in camera space (right=2, up=1, forward=20).
        CHECK(t.bones[0] && near(t.bones[0]->x, 2.0) && near(t.bones[0]->y, 1.0) && near(t.bones[0]->z, 20.0));
        // Chest -> Chest, Pelvis -> Pelvis, Neck -> Neck, RightShoulder -> joint 7, LeftShoulder -> joint 4.
        CHECK(t.bones[1] && near(t.bones[1]->x, -1.0) && near(t.bones[1]->y, 0.5) && near(t.bones[1]->z, 20.0));
        CHECK(t.bones[2] && near(t.bones[2]->y, 0.0));
        CHECK(t.bones[3] && near(t.bones[3]->x, 0.1) && near(t.bones[3]->y, 0.9));
        CHECK(t.bones[4] && near(t.bones[4]->x, -0.4) && near(t.bones[4]->y, 0.8));
        CHECK(t.bones[5] && near(t.bones[5]->x, 0.4) && near(t.bones[5]->y, 0.8));
        // The controller measurement matches snapshot::project pixel-for-pixel at 1920x1080.
        const auto px = project(e.bones[3], snap.view_projection, 1920, 1080);
        const auto m = aim::measure(scene.camera, *t.bones[0]);
        CHECK(px.has_value() && m.has_value());
        CHECK(near(px->x, m->x, 1e-2) && near(px->y, m->y, 1e-2));
        // Positive yaw error (target is right of the camera forward axis by atan(2/20)).
        CHECK(near(m->yaw_error, std::atan2(2.0, 20.0) * 180.0 / 3.14159265358979323846, 1e-4));
        CHECK(near(m->pitch_error, std::atan2(1.0, std::hypot(2.0, 20.0)) * 180.0 / 3.14159265358979323846, 1e-4));
        CHECK(m->yaw_error > 0 && m->pitch_error > 0);

        // The controller actually converges on the live scene.
        aim::Config cfg;
        cfg.enabled = true;
        cfg.bone = aim::Bone::Head;
        cfg.require_visible = true;
        cfg.skip_friendly = true;
        cfg.max_speed_deg_s = 360; cfg.max_speed_y_deg_s = 360; cfg.max_accel_deg_s2 = 5000; cfg.max_counts = 256;
        aim::Controller ctrl;
        auto out = ctrl.step(scene, cfg, 0.001, true, true, false);
        CHECK(out.status == aim::Status::Tracking && out.target == 0x534B454C);
        long sum_dx = 0, sum_dy = 0; // counts accumulate over 1 ms ticks (first tick may round to zero)
        for (int tick = 0; tick < 50; ++tick) {
            out = ctrl.step(scene, cfg, 0.001, true, true, false);
            CHECK(out.status == aim::Status::Tracking);
            sum_dx += out.dx;
            sum_dy += out.dy;
        }
        // Target right of and above the crosshair: +x counts (yaw right) and -y counts (pitch up in FPS convention).
        CHECK(sum_dx > 0 && sum_dy < 0);

        // Degenerate / missing inputs.
        Snapshot empty;
        aim::Scene s2; double f2 = 0;
        CHECK(!aim::scene_from_snapshot(empty, s2, f2)); // zero matrix + no entities
        auto no_skel = snap;
        no_skel.entities.erase(no_skel.entities.begin());
        CHECK(!aim::scene_from_snapshot(no_skel, s2, f2));
        std::cout << "PASS: snapshot -> controller scene (camera frame, FOV, bone map, project/measure agreement, tracking)\n";
        return 0;
    } catch (const std::exception &ex) {
        std::cerr << ex.what() << '\n';
        return 1;
    }
}
