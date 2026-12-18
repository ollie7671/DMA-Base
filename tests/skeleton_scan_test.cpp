#include "baseline/games/skeleton_feed.hpp"
#include <cmath>
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>

#define CHECK(x) do { if(!(x)) throw std::runtime_error(std::string("Check failed: ")+ #x); } while(false)
using namespace baseline;

namespace {
class MapDriver final : public ScatterDriver {
public:
    std::map<Address, std::vector<std::uint8_t>> blocks;
    bool open() noexcept override { return true; }
    bool prepare(Read &r) noexcept override {
        auto it = blocks.upper_bound(r.address);
        if (it == blocks.begin()) return false;
        --it;
        const std::size_t off = static_cast<std::size_t>(r.address - it->first);
        if (off + r.size > it->second.size()) return false;
        std::memcpy(r.data.data(), it->second.data() + off, r.size);
        r.received = r.size;
        return true;
    }
    bool execute() noexcept override { return true; }
    bool clear() noexcept override { return true; }
    void close() noexcept override {}
};

bool near(double a, double b, double eps = 1e-6) { return std::abs(a - b) <= eps; }

// Humanoid joint heights (local z) of the validated 1.66 m rig; other bones are spread linearly.
float bone_z(std::int64_t i, std::int64_t count) {
    switch (i) {
    case 6: return 0.97f;  // pelvis
    case 12: return 1.17f; // chest
    case 17: return 1.44f; // neck
    case 1: return 1.66f;  // head
    case 8: return 0.48f;  // left knee
    case 7: return 0.53f;  // right knee
    case 29: return 0.03f; // left foot
    case 28: return 0.03f; // right foot
    default: return 1.66f * float(i + 1) / float(count);
    }
}

// Writes an instance struct (count bones, world quat, world pos) at `chunk + off`.
// Returns the bone array address.
Address put_instance(MapDriver &m, Address chunk, std::size_t off, std::int64_t count, const std::array<float, 3> &wp,
                     const std::array<float, 4> &wq, float bone_z_scale = 1.0f) {
    static Address next_bones = 0x1BAD5000000ULL;
    const Address bones = next_bones;
    next_bones += 0x10000;
    m.blocks[bones] = std::vector<std::uint8_t>(std::size_t(count) * 32, 0);
    auto &arr = m.blocks[bones];
    for (std::int64_t i = 0; i < count; ++i) {
        const float q[4] = {0, 0, 0, 1};
        std::memcpy(arr.data() + std::size_t(i) * 32, q, 16);
        const float p[4] = {float(i) * 0.001f, float(i) * 0.002f, bone_z_scale * bone_z(i, count), 1.f};
        std::memcpy(arr.data() + std::size_t(i) * 32 + 16, p, 16);
    }
    auto &blk = m.blocks[chunk];
    if (blk.empty()) blk.assign(0x100000, 0);
    std::memcpy(blk.data() + off + 0x18, &count, 8);
    std::memcpy(blk.data() + off + 0x28, &bones, 8);
    std::memcpy(blk.data() + off + 0x30, wq.data(), 16);
    std::memcpy(blk.data() + off + 0x40, wp.data(), 12);
    const float one = 1.0f;
    std::memcpy(blk.data() + off + 0x4C, &one, 4);
    return bones;
}

void put_camera(MapDriver &m, Address base) {
    const Address root = base + skeleton::camera_root_rva;
    const Address page = root & ~0xFFFULL;
    const Address v = 0x200000, a = 0x300000, b = 0x400000;
    m.blocks[page] = std::vector<std::uint8_t>(0x1000, 0);
    m.blocks[0x200000] = std::vector<std::uint8_t>(0x100, 0);
    m.blocks[0x300000] = std::vector<std::uint8_t>(0x100, 0);
    m.blocks[b] = std::vector<std::uint8_t>(0x1000, 0);
    auto put64 = [&](Address addr, std::uint64_t val) {
        auto it = m.blocks.upper_bound(addr);
        --it;
        std::memcpy(it->second.data() + (addr - it->first), &val, 8);
    };
    put64(root, v);
    put64(v + 0x10, a);
    put64(a + 0x8, b);
    const float proj_sig[3] = {0.7912f, 1.391f, -1.0f}; // projection[0], [5], [10]
    std::memcpy(m.blocks[b].data() + 0x50, &proj_sig[0], 4);
    std::memcpy(m.blocks[b].data() + 0x50 + 20, &proj_sig[1], 4);
    std::memcpy(m.blocks[b].data() + 0x50 + 40, &proj_sig[2], 4);
    const float pos[3] = {-151.5f, -41.25f, 8.75f};
    std::memcpy(m.blocks[b].data() + 0xBE0, pos, 12);
}
}

int main() {
    try {
        const Address base = 0x100000;
        constexpr Address kChunk0 = skeleton::actor_range_start; // 0x1BAD3800000
        const std::array<float, 3> wp{-147.71f, -63.93f, 12.22f};
        const double angle = 3.14159265358979323846 / 2; // 90 deg about Z: (x,y,z) -> (-y,x,z)
        const std::array<float, 4> wq{0.f, 0.f, float(std::sin(angle / 2)), float(std::cos(angle / 2))};

        // --- parse_instance must convert the three f32 world-position words (not raw-copy 12 bytes into doubles).
        auto driver = std::make_unique<MapDriver>();
        auto *map = driver.get();
        put_camera(*map, base);
        const Address bones = put_instance(*map, kChunk0, 0x800, 81, wp, wq);
        auto view = skeleton::parse_instance(map->blocks[kChunk0].data() + 0x800, 0x50);
        CHECK(view.has_value());
        CHECK(view->count == 81 && view->bone_array == bones);
        CHECK(near(view->world_pos.x, wp[0]) && near(view->world_pos.y, wp[1]) && near(view->world_pos.z, wp[2]));
        CHECK(near(view->world_quat[3], wq[3]));
        const auto expected = [&](int bone) {
            const double l[3] = {bone * 0.001, bone * 0.002, bone_z(bone, 81)};
            const auto r = skeleton::qrot(wq, {l[0], l[1], l[2]});
            return skeleton::Vec3{double(wp[0]) + r.x, double(wp[1]) + r.y, double(wp[2]) + r.z};
        };
        const auto joints = skeleton::compose_14_joints(map->blocks[kChunk0].data() + 0x800, 0x50,
                                                         map->blocks[bones].data(), map->blocks[bones].size());
        CHECK(joints.has_value());
        for (std::size_t j = 0; j < 14; ++j) {
            const auto e = expected(skeleton::joint_bone_index[j]);
            CHECK(near((*joints)[j].x, e.x) && near((*joints)[j].y, e.y) && near((*joints)[j].z, e.z));
        }
        // World rotation applied: (x,y,z) -> (-y,x,z).
        CHECK(near((*joints)[3].x, double(wp[0]) - 0.002 * 1) && near((*joints)[3].y, double(wp[1]) + 0.001 * 1));
        // Bad inputs are rejected: short bone array, non-unit quat, non-finite world pos.
        CHECK(!skeleton::compose_14_joints(map->blocks[kChunk0].data() + 0x800, 0x50, map->blocks[bones].data(), 100).has_value());
        auto broken = map->blocks[kChunk0];
        const float bad_q[4] = {3, 0, 0, 1};
        std::memcpy(broken.data() + 0x800 + 0x30, bad_q, 16);
        CHECK(!skeleton::parse_instance(broken.data() + 0x800, 0x50).has_value());
        // Torn / mid-update bone arrays (zeroed joints, swapped heights) fail the pose check;
        // model-space copies around the world origin are recognised.
        {
            const auto &valid_bones = map->blocks[bones];
            CHECK(skeleton::humanoid_pose_ok(valid_bones.data(), 81));
            auto torn = valid_bones;
            const float zero = 0.f;
            std::memcpy(torn.data() + 6 * 32 + 16 + 8, &zero, 4); // pelvis z = 0
            CHECK(!skeleton::humanoid_pose_ok(torn.data(), 81));
            torn = valid_bones;
            std::memcpy(torn.data() + 1 * 32 + 16 + 8, &zero, 4); // head z = 0
            CHECK(!skeleton::humanoid_pose_ok(torn.data(), 81));
            torn = valid_bones;
            std::memcpy(torn.data() + 8 * 32 + 16 + 8, &zero, 4); // left knee z = 0
            CHECK(!skeleton::humanoid_pose_ok(torn.data(), 81));
            const float high = 1.5f; // pelvis at 1.5 (swapped joints)
            torn = valid_bones;
            std::memcpy(torn.data() + 6 * 32 + 16 + 8, &high, 4);
            CHECK(!skeleton::humanoid_pose_ok(torn.data(), 81));
            CHECK(skeleton::humanoid_pose_ok(valid_bones.data(), 96)); // 96-bone: torso joints checked only
            CHECK(skeleton::is_model_space({-0.3, 0.0, -1.6}) && !skeleton::is_model_space({-104.1, -26.5, -0.2}));
            CHECK(skeleton::is_model_space({0.0, 0.0, 0.0}) && !skeleton::is_model_space({-151.8, -27.0, 4.5}));
        }

        // --- feed_step: the discovery pass queues every chunk; each tick reads the hot prefix plus at
        // least two cold chunks and publishes as soon as every hot chunk has been visited.
        // Chunk 1 holds a 2.2 m rig (skipped), a 46-bone prop (skipped) and a copy of chunk 0's rig
        // (deduped); chunk 2 holds a second 96-bone 1.66 m rig at another position.
        put_instance(*map, skeleton::actor_range_start + skeleton::chunk_bytes, 0x1000, 88, {-168.1f, -0.9f, -5.4f}, {0, 0, 0, 1}, 2.2f / 1.66f);
        put_instance(*map, skeleton::actor_range_start + skeleton::chunk_bytes, 0x4000, 46, {-150.0f, -20.0f, 3.0f}, {0, 0, 0, 1});
        put_instance(*map, skeleton::actor_range_start + skeleton::chunk_bytes, 0x7000, 81, wp, wq);
        put_instance(*map, skeleton::actor_range_start + 2 * skeleton::chunk_bytes, 0x3000, 96, {-151.8f, -27.0f, 4.5f}, {0, 0, 0, 1});
        skeleton::dbg_calls = skeleton::dbg_reads_ok = skeleton::dbg_reads_fail = skeleton::dbg_hits = skeleton::dbg_cam_fail = 0;
        Backend backend(std::move(driver));
        skeleton::FeedState st;
        Snapshot snap;
        std::string status;
        CHECK(st.queue.size() == skeleton::actor_chunks && st.hot_end == 0 && st.sweep == 0);
        skeleton::feed_step(snap, backend, st, base, status, 1); // budget = max(1, hot_end + 2) = 2: chunk 0 + chunk 1
        CHECK(st.sweep == 1 && st.queue_pos == 0);
        CHECK(status.find("cam=1") != std::string::npos && status.find("ok=2") != std::string::npos);
        CHECK(st.hot_chunks() == 1 && st.score[0] == 3);
        CHECK(snap.entities.size() == 1);
        {
            const auto &e = snap.entities[0];
            CHECK(e.id == 0x534B4500ULL && e.label == "skeleton" && e.bones.size() == 14);
            // head/feet are the rig root and root + 1.66 m (stable box anchor), bones carry the joints.
            CHECK(near(e.head.x, wp[0]) && near(e.head.y, wp[1]) && near(e.head.z, double(wp[2]) + 1.66));
            CHECK(near(e.feet.x, wp[0]) && near(e.feet.y, wp[1]) && near(e.feet.z, wp[2]));
            const auto j3 = expected(1);
            CHECK(near(e.bones[3].x, j3.x) && near(e.bones[3].z, j3.z));
        }
        CHECK(skeleton::dbg_hits == 1);
        CHECK(st.hot_end == 1 && st.queue[0] == 0); // hot chunk first, unread cold chunks carried over

        // --- tick 2 (budget 3: hot chunk 0, carried cold chunk 2 with the 96-bone rig): the second
        // rig becomes a second hot chunk and is published with the next id.
        skeleton::feed_step(snap, backend, st, base, status, 1);
        CHECK(st.sweep == 2);
        if (snap.entities.size() != 2) std::cerr << "entities=" << snap.entities.size() << " " << status << "\n";
        CHECK(snap.entities.size() == 2);
        CHECK(snap.entities[0].id == 0x534B4500ULL && snap.entities[1].id == 0x534B4501ULL);
        CHECK(near(snap.entities[1].head.z, 4.5 + 1.66, 1e-3));
        CHECK(st.hot_chunks() == 2 && st.score[1] == 0 && st.hot_end == 2); // chunk 1 only had rejected/duplicate rigs

        // --- a failed hot-chunk read (chunk 2 erased): retried twice later in the same cycle, the
        // chunk stays hot (score kept), and its tracked entity is kept while it is not seen.
        map->blocks.erase(skeleton::actor_range_start + 2 * skeleton::chunk_bytes);
        const auto fail_before = skeleton::dbg_reads_fail;
        const auto sweeps_before = st.sweep;
        skeleton::feed_step(snap, backend, st, base, status, 1);
        CHECK(st.sweep == sweeps_before + 1);
        CHECK(skeleton::dbg_reads_fail >= fail_before + 3); // chunk 2 tried 3 times
        CHECK(st.score[2] == 3 && st.fail_count[2] == 3);   // unread hot chunk keeps its score (stays hot)
        CHECK(st.hot_chunks() == 2);
        CHECK(snap.entities.size() == 2);                   // tracker keeps the unseen rig within expire_ticks
        CHECK(st.tracked.size() == 2 && st.tracked[0].entity.id == 0x534B4500ULL && st.tracked[1].entity.id == 0x534B4501ULL);

        // --- local player exclusion: a rig whose root is the camera ground point (cam XY, z-1.5) is
        // skipped and never published.
        const baseline::Vec3 cam_pos{-151.5, -41.25, 8.75};
        CHECK(skeleton::is_local_rig({-151.5, -41.25, 7.25}, cam_pos));
        CHECK(!skeleton::is_local_rig({-151.5, -41.25, 4.5}, cam_pos));
        CHECK(!skeleton::is_local_rig({-147.71, -63.93, 12.22}, cam_pos));
        {
            auto local_driver = std::make_unique<MapDriver>();
            put_camera(*local_driver, base);
            put_instance(*local_driver, skeleton::actor_range_start, 0x800, 81, {-151.5f, -41.25f, 7.25f}, wq);
            Backend local_backend(std::move(local_driver));
            skeleton::FeedState local_state;
            Snapshot local_snap;
            std::string local_status;
            skeleton::feed_step(local_snap, local_backend, local_state, base, local_status, 8);
            CHECK(local_state.local_skipped == 1 && local_snap.entities.empty() && local_state.tracked.empty());
            CHECK(local_status.find("local=1") != std::string::npos);
        }

        // --- greedy nearest matching: a running actor (moved 1.5 m) keeps its track and id, a
        // pose-buffer copy 0.58 m away is deduped instead of leaving a trailing box, a far rig gets
        // a new track.
        {
            auto run_driver = std::make_unique<MapDriver>();
            auto *rmap = run_driver.get();
            put_camera(*rmap, base);
            put_instance(*rmap, skeleton::actor_range_start, 0x800, 81, {-140.0f, -30.0f, 0.0f}, {0, 0, 0, 1});
            Backend run_backend(std::move(run_driver));
            skeleton::FeedState rs;
            Snapshot rsnap;
            std::string rstatus;
            skeleton::feed_step(rsnap, run_backend, rs, base, rstatus, 8);
            CHECK(rs.tracked.size() == 1 && rsnap.entities.size() == 1);
            const auto id0 = rs.tracked[0].entity.id;
            auto set_pos = [&](std::size_t off, float x, float y, float z) {
                const float w[3] = {x, y, z};
                std::memcpy(rmap->blocks[skeleton::actor_range_start].data() + off + 0x40, w, 12);
            };
            set_pos(0x800, -138.5f, -30.0f, 0.0f); // runner moved 1.5 m
            skeleton::feed_step(rsnap, run_backend, rs, base, rstatus, 8);
            CHECK(rs.tracked.size() == 1 && rs.tracked[0].entity.id == id0 && near(rs.tracked[0].pos.x, -138.5, 1e-3));
            put_instance(*rmap, skeleton::actor_range_start, 0x9000, 81, {-139.0f, -29.7f, 0.0f}, {0, 0, 0, 1}); // copy 0.58 m away
            skeleton::feed_step(rsnap, run_backend, rs, base, rstatus, 8);
            CHECK(rs.tracked.size() == 1 && rs.tracked[0].entity.id == id0 && rsnap.entities.size() == 1);
            put_instance(*rmap, skeleton::actor_range_start, 0x18000, 81, {-128.5f, -30.0f, 0.0f}, {0, 0, 0, 1}); // 10 m away
            skeleton::feed_step(rsnap, run_backend, rs, base, rstatus, 8);
            CHECK(rs.tracked.size() == 2 && rsnap.entities.size() == 2 && rs.tracked[1].entity.id != id0);
        }

        // --- camera failure: ticks are not scanned, camfail counts, tracked entities persist while
        // within expire_ticks and are dropped afterwards.
        map->blocks.erase(0x400000);
        const auto camfail_before = skeleton::dbg_cam_fail;
        skeleton::feed_step(snap, backend, st, base, status, 4);
        CHECK(!st.cam_ok && st.cam_fail_events >= 1 && skeleton::dbg_cam_fail == camfail_before + 1);
        CHECK(snap.entities.size() == 2); // tracked set is kept while the camera is unreadable
        CHECK(status.find("cam=0") != std::string::npos && status.find("camfail=") != std::string::npos);
        for (int i = 0; i <= st.expire_ticks; ++i) skeleton::feed_step(snap, backend, st, base, status, 4);
        CHECK(snap.entities.empty() && st.tracked.empty()); // not seen for expire_ticks -> dropped
        std::cout << "PASS: skeleton instance parse (f32 world pos), quat world transform, 81->14 joints, hot-chunk feed cycle, retry, dedupe/rig filters, camera skip\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}

