#include "baseline/aim/live_scene.hpp"
#include "baseline/aim/prediction.hpp"
#include "baseline/games/ref_core.hpp"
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
bool approx_eq(double a, double b, double eps = 1e-4) { return std::abs(a - b) <= eps; }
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
            CHECK(approx_eq(eye.x, cam.eye[0]) && approx_eq(eye.y, cam.eye[1]) && approx_eq(eye.z, cam.eye[2]));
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
        CHECK(approx_eq(got_fov, hfov, 1e-3));
        CHECK(scene.targets.size() == 1);
        const auto &t = scene.targets[0];
        CHECK(t.id == 0x534B454C && t.alive && t.visible && !t.friendly);
        // Head joint -> controller Head bone in camera space (right=2, up=1, forward=20).
        CHECK(t.bones[0] && approx_eq(t.bones[0]->x, 2.0) && approx_eq(t.bones[0]->y, 1.0) && approx_eq(t.bones[0]->z, 20.0));
        // Chest -> Chest, Pelvis -> Pelvis, Neck -> Neck, RightShoulder -> joint 7, LeftShoulder -> joint 4.
        CHECK(t.bones[1] && approx_eq(t.bones[1]->x, -1.0) && approx_eq(t.bones[1]->y, 0.5) && approx_eq(t.bones[1]->z, 20.0));
        CHECK(t.bones[2] && approx_eq(t.bones[2]->y, 0.0));
        CHECK(t.bones[3] && approx_eq(t.bones[3]->x, 0.1) && approx_eq(t.bones[3]->y, 0.9));
        CHECK(t.bones[4] && approx_eq(t.bones[4]->x, -0.4) && approx_eq(t.bones[4]->y, 0.8));
        CHECK(t.bones[5] && approx_eq(t.bones[5]->x, 0.4) && approx_eq(t.bones[5]->y, 0.8));
        // The controller measurement matches snapshot::project pixel-for-pixel at 1920x1080.
        const auto px = project(e.bones[3], snap.view_projection, 1920, 1080);
        const auto m = aim::measure(scene.camera, *t.bones[0]);
        CHECK(px.has_value() && m.has_value());
        CHECK(approx_eq(px->x, m->x, 1e-2) && approx_eq(px->y, m->y, 1e-2));
        // Positive yaw error (target is right of the camera forward axis by atan(2/20)).
        CHECK(approx_eq(m->yaw_error, std::atan2(2.0, 20.0) * 180.0 / 3.14159265358979323846, 1e-4));
        CHECK(approx_eq(m->pitch_error, std::atan2(1.0, std::hypot(2.0, 20.0)) * 180.0 / 3.14159265358979323846, 1e-4));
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
        // Target motion prediction: constant 4 m/s target, 16 ms snapshot cadence.
        {
            aim::Config pc;
            pc.predict = true; pc.predict_ms = 40; pc.predict_smoothing = 0;
            aim::Predictor pred;
            aim::Scene moving;
            aim::Target mt; mt.id = 42; mt.bones[0] = aim::Vec3{0, 1.8, 20};
            moving.targets = {mt};
            auto at = [&](double t_ms) {
                aim::Scene sc = moving;
                sc.targets[0].bones[0] = aim::Vec3{4.0 * t_ms / 1000.0, 1.8, 20};
                sc.age_ms = 0;
                aim::Scene prepared = sc;
                pred.apply(sc, pc, t_ms);
                return std::make_pair(sc.targets[0].bones[0].value(), prepared.targets[0].bones[0].value());
            };
            auto first = at(0);
            CHECK(approx_eq(first.first.x, first.second.x, 1e-9)); // first sight: no velocity yet
            aim::Scene last;
            for (int i = 1; i <= 8; ++i) {
                double t = i * 16.0;
                aim::Scene sc = moving;
                sc.targets[0].bones[0] = aim::Vec3{4.0 * t / 1000.0, 1.8, 20};
                pred.apply(sc, pc, t);
                last = sc;
            }
            // After 8 samples the smoothed velocity is ~4 m/s and the bone leads by ~4 * 0.04 = 0.16 m.
            CHECK(pred.speed(42) > 2.5 && pred.speed(42) <= 4.0001);
            CHECK(last.targets[0].bones[0]->x > 4.0 * 0.128 + 0.08);
            CHECK(pred.lead(42) > 0.08 && pred.lead(42) <= 0.16 + 1e-6);
            CHECK(approx_eq(last.targets[0].bones[0]->y, 1.8, 1e-9) && approx_eq(last.targets[0].bones[0]->z, 20, 1e-9));
            // Snapshot age extends the lead; a stale scene is capped by the lead bound.
            aim::Scene aged = moving; aged.targets[0].bones[0] = aim::Vec3{4.0 * 0.144, 1.8, 20}; aged.age_ms = 40;
            pred.apply(aged, pc, 144.0);
            CHECK(pred.lead(42) > 0.2 && pred.lead(42) <= 0.5);
            // Disabled prediction leaves the scene untouched.
            aim::Config off = pc; off.predict = false;
            aim::Scene raw; raw.targets = {mt}; raw.targets[0].bones[0] = aim::Vec3{0.256, 1.8, 20};
            aim::Scene copy = raw; pred.apply(raw, off, 144.0);
            CHECK(approx_eq(raw.targets[0].bones[0]->x, copy.targets[0].bones[0]->x, 1e-12) && pred.speed(42) == 0);
            // Teleport jump (> max speed) resets velocity; a long gap also resets it.
            aim::Predictor pt; aim::Config c0 = pc; c0.predict_ms = 40;
            for (int i = 0; i < 6; ++i) {
                aim::Scene sc = moving; sc.targets[0].bones[0] = aim::Vec3{4.0 * i * 0.016, 1.8, 20}; pt.apply(sc, c0, i * 16.0);
            }
            CHECK(pt.speed(42) > 1.0);
            aim::Scene jump = moving; jump.targets[0].bones[0] = aim::Vec3{200, 1.8, 20};
            pt.apply(jump, c0, 6 * 16.0);
            CHECK(pt.speed(42) == 0 && approx_eq(jump.targets[0].bones[0]->x, 200, 1e-9));
            // Out-of-range settings are rejected.
            aim::Config badp = pc; badp.predict_ms = 251; bool caught = false;
            try { aim::validate(badp); } catch (const std::exception &) { caught = true; }
            CHECK(caught);
        }
        {
            using namespace baseline::refcore;
            CHECK(rva_player_array == 0x34F047C0u && rva_handle_pool == 0x3659B6B0u && rva_master_header == 0x34600F20u && rva_camera_root == 0x36AE5358u);
            auto hr = split_handle(0x22F82EBEu); CHECK(hr.desc == 0x3C1u && hr.index == 0x0EBEu);
            CHECK(handle_valid(1) && !handle_valid(0) && !handle_valid(0xFFFFFFFFu));
            std::uint8_t e[0x40]{}; std::uint64_t base = 0x1F764FD1B00ULL; std::uint32_t st = 0x20, id = 0x209087A;
            std::memcpy(e + desc_off_base, &base, 8); std::memcpy(e + desc_off_stride, &st, 4); std::memcpy(e + desc_off_id, &id, 4);
            auto d = parse_desc(e); CHECK(desc_ok(d) && d.base == base && d.stride == 0x20 && d.id == 0x209087A);
            CHECK(handle_object(d, 0x22F82EBEu) == base + 0x0EBEu * 0x20);
            float pos[4] = {1.5f, -2.0f, 3.0f, 1.0f}; std::uint64_t enc[2]; std::memcpy(enc, pos, 16); const std::uint64_t key = 0x123456789ABCDEFULL;
            enc[0] ^= key; enc[1] ^= key; float out[3]{};
            CHECK(decrypt_position(reinterpret_cast<const std::uint8_t*>(enc), key, out) && out[0] == 1.5f && out[2] == 3.0f);
            CHECK(!decrypt_position(reinterpret_cast<const std::uint8_t*>(enc), key ^ 0x4000000000000000ULL, out)); // flips w exponent -> inf
            CHECK(!plausible_pos(NAN, 0, 0) && plausible_pos(100, 20, -30));
            std::uint64_t cur = 0; int chunks = 0; std::size_t bytes = 0;
            bool done = budget_sweep(0x1000, 0x1000 + 0x1000, cur, 0x800, 0x400, [&](std::uint64_t, std::uint32_t n){ ++chunks; bytes += n; return false; },
                                      [](std::uint64_t, std::uint32_t){ return true; });
            CHECK(!done && chunks == 2 && bytes == 0x800 && cur == 0x1800);
            done = budget_sweep(0x1000, 0x1000 + 0x1000, cur, 0x800, 0x400, [&](std::uint64_t, std::uint32_t n){ ++chunks; bytes += n; return false; },
                                [](std::uint64_t, std::uint32_t){ return true; });
            CHECK(done && cur == 0x2000);
            DescTable dt;
            CHECK(dt.load([&](std::uint32_t off, std::uint8_t *buf, std::uint32_t n) {
                std::memset(buf, 0, n);
                const std::uint32_t dsc = 0x3C1u;
                if (dsc >= off / desc_stride && dsc < (off + n) / desc_stride) {
                    std::uint8_t *e = buf + (dsc - off / desc_stride) * desc_stride;
                    std::memcpy(e + desc_off_base, &base, 8); std::memcpy(e + desc_off_stride, &st, 4); std::memcpy(e + desc_off_id, &id, 4);
                }
                return true; }));
            CHECK(dt.loaded && dt.ok_handle(0x22F82EBEu) && dt.object_of(0x22F82EBEu) == base + 0x0EBEu * 0x20);
            CHECK(!dt.ok_handle(0xFFFFFFFFu) && dt.object_of(0) == 0);
            std::uint8_t nb[0x50]{}; std::uint32_t pid = 0; std::string nm;
            std::uint64_t mg = 0xBEEF000000001234ULL; std::memcpy(nb + 8, &mg, 8);
            std::uint32_t pv = 0x67975D46u; std::memcpy(nb + 0x20, &pv, 4); std::memcpy(nb + 0x30, "Mr.Manatee", 10);
            CHECK(name_entry_ok(nb, sizeof nb, pid, nm) && pid == 0x67975D46u && nm == "Mr.Manatee");
            nb[0x30] = 0x01; CHECK(!name_entry_ok(nb, sizeof nb, pid, nm));
            nb[0x30] = 'A'; nb[0x31] = 0; CHECK(!name_entry_ok(nb, sizeof nb, pid, nm)); // 1-char name
            CHECK(!name_entry_ok(nb, 0x40, pid, nm)); // too short buffer
            std::uint8_t hd[0x20]{}; std::uint64_t tp = 0x1F763E6A600ULL; std::uint32_t tst = 0x370, tct = 0x20;
            std::memcpy(hd + 8, &tp, 8); std::memcpy(hd + 0x10, &tst, 4); std::memcpy(hd + 0x14, &tct, 4); TableHeader th;
            CHECK(validate_player_array_header(hd, sizeof hd, th) && th.ptr == tp && th.stride == 0x370 && th.count == 0x20);
            CHECK(!validate_master_header(hd, sizeof hd, th)); // wrong stride/count
            std::uint32_t mst = 0x150, mct = 0x2000; std::memcpy(hd + 0x10, &mst, 4); std::memcpy(hd + 0x14, &mct, 4);
            CHECK(validate_master_header(hd, sizeof hd, th) && th.stride == 0x150 && th.count == 0x2000);
            CHECK(dt.find_id(0x209087Au) == 0x3C1u && dt.find_id(0x209087Au, 0x20) == 0x3C1u);
            CHECK(dt.find_id(0x209087Au, 0x150) == 0xFFFFFFFFu && dt.find_id(0x80A8E093u) == 0xFFFFFFFFu);
            {
                const std::uint64_t lo = 0x100000ULL; const std::uint64_t key = 0x8000000000000000ULL | 0x67975D46u;
                std::vector<std::uint8_t> mem(0x3800 * 4, 0);
                const std::uint32_t sig = 0x778u; std::memcpy(mem.data() + 0x3800 * 2 + 0x6C8, &sig, 4);
                std::memcpy(mem.data() + 0x3800 * 2 + 0x120, &key, 8);
                auto rd = [&](std::uint64_t addr, std::uint8_t *b, std::size_t n) {
                    if (addr < lo || addr + n > lo + mem.size()) return false; std::memcpy(b, mem.data() + (addr - lo), n); return true; };
                std::uint64_t cur = lo, found = 0;
                CHECK(!scan_stat_table(rd, lo, lo + mem.size(), key, cur, 0x3800 * 2, found)); // too small budget
                CHECK(scan_stat_table(rd, lo, lo + mem.size(), key, cur, 0x3800 * 2, found) && found == lo + 0x3800 * 2);
                cur = lo; found = 0; CHECK(!scan_stat_table(rd, lo, lo + mem.size(), key ^ 1, cur, 0x3800 * 8, found));
                const std::uint32_t ho = 0x1F88, doff = 0x2A0; const float hf = 0.676f; std::memcpy(mem.data() + 0x3800 + ho, &hf, 4); mem[0x3800 + doff] = 1;
                auto sf = decode_stat_fields(mem.data() + 0x3800, 0x3800, ho, doff);
                CHECK(sf.health_valid && sf.health > 0.67f && sf.health < 0.68f && sf.downed_valid && sf.downed);
                mem[0x3800 + ho + 3] = 0x7F; auto bad = decode_stat_fields(mem.data() + 0x3800, 0x3800, ho, 0);
                CHECK(!bad.health_valid && !bad.downed_valid);
            }
            {
                // ref FUN_180184050 "Wide AI stat search": 0x4000 windows at 0x2F00 + k*0x3000,
                // header [1,0,0xE00,0] + 4x 0xFFFFFFFF + 48-byte template at +0x40, health +0x770, shield +0x850.
                const std::uint64_t ebase = 0x200000ULL;
                std::vector<std::uint8_t> mem(0x24000, 0);
                auto put_block = [&](std::uint32_t win, std::uint32_t s, float h, float sh) {
                    std::uint8_t *p = mem.data() + win + s;
                    const std::uint32_t hdr[4] = {1u, 0u, 0xE00u, 0u};
                    std::memcpy(p, hdr, 16);
                    for (int i = 0; i < 4; ++i) { const std::uint32_t ff = 0xFFFFFFFFu; std::memcpy(p + 0x30 + i * 4, &ff, 4); }
                    std::memcpy(p + 0x40, stat_sig30, sizeof stat_sig30);
                    std::memcpy(p + 0x40 + stat_health_delta, &h, 4);
                    std::memcpy(p + 0x40 + stat_shield_delta, &sh, 4);
                };
                auto rd2 = [&](std::uint64_t addr, std::uint8_t *b, std::size_t n) {
                    if (addr < ebase || addr + n > ebase + mem.size()) return false;
                    std::memcpy(b, mem.data() + (addr - ebase), n); return true; };
                CHECK(!find_stat_table(rd2, ebase).found); // empty buffer
                // window 0: header/sig present but health out of range -> rejected
                put_block(stat_window_first, 0x80, 2.0f, 0.5f);
                CHECK(!find_stat_table(rd2, ebase).found);
                // window 2 (0x8F00), s = 0x120: valid
                const std::uint32_t w2 = stat_window_first + 2 * stat_window_step;
                put_block(w2, 0x120, 0.676f, 0.25f);
                auto hit = find_stat_table(rd2, ebase);
                CHECK(hit.found && hit.offset == w2 + 0x120 + stat_sig_off && hit.offset == 0x8F00u + 0x160u);
                CHECK(hit.health > 0.67f && hit.health < 0.68f && hit.shield == 0.25f);
                // wrong template word -> not a match
                mem[w2 + 0x120 + 0x40 + 8] = 0x01;
                CHECK(!find_stat_table(rd2, ebase).found);
                // header checks
                std::uint8_t blk[0x80]{};
                CHECK(!stat_header_ok(blk) && !stat_sig_ok(blk + 0x40));
            }
            std::uint64_t badp = 0x100; std::memcpy(hd + 8, &badp, 8); CHECK(!validate_master_header(hd, sizeof hd, th));
        }
        std::cout << "PASS: snapshot -> controller scene (camera frame, FOV, bone map, project/measure agreement, tracking, motion prediction)\n";
        return 0;
    } catch (const std::exception &ex) {
        std::cerr << ex.what() << '\n';
        return 1;
    }
}
