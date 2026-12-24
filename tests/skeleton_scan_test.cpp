#include "baseline/games/skeleton_feed.hpp"
#include "baseline/games/ref_tables.hpp"
#include <cmath>
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>

#define CHECK(x) do { if(!(x)) throw std::runtime_error(std::string("Check failed: ")+ #x); } while(false)
using namespace baseline;
#ifdef near
#undef near // windef.h relic (empty macro) would erase the helper below
#endif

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

// Humanoid joint heights (local z) of the validated 1.66 m rig, using the per-rig-kind joint
// table (85-bone rigs shift indices >= 26 by +2, 96-bone rigs by +4); other bones are spread linearly.
float bone_z(std::int64_t i, std::int64_t count) {
    const auto m = skeleton::joint_bone_index_for(count);
    if (i == m[0]) return 0.97f;  // pelvis
    if (i == m[1]) return 1.17f;  // chest
    if (i == m[2]) return 1.44f;  // neck
    if (i == m[3]) return 1.66f;  // head
    if (i == m[10]) return 0.48f; // left knee
    if (i == m[12]) return 0.53f; // right knee
    if (i == m[11]) return 0.03f; // left foot
    if (i == m[13]) return 0.03f; // right foot
    if (i == m[9]) return 1.10f;  // right hand
    return 1.66f * float(i + 1) / float(count);
}

// Collapsed / downed rig pose (snap9/live): torso joints on the ground, head bone raised, top bone
// (bone 3) at ~2.27 m for the 2.2 m rigs. Writes an instance struct at `chunk + off`.
Address put_collapsed(MapDriver &m, Address chunk, std::size_t off, std::int64_t count,
                      const std::array<float, 3> &wp, float top_z = 2.27f) {
    static Address next_bones = 0x1BAD6000000ULL;
    const Address bones = next_bones;
    next_bones += 0x10000;
    m.blocks[bones] = std::vector<std::uint8_t>(std::size_t(count) * 32, 0);
    auto &arr = m.blocks[bones];
    auto set = [&](int idx, float z) {
        const float q[4] = {0, 0, 0, 1};
        std::memcpy(arr.data() + std::size_t(idx) * 32, q, 16);
        const float p[4] = {0.f, 0.f, z, 1.f};
        std::memcpy(arr.data() + std::size_t(idx) * 32 + 16, p, 16);
    };
    for (std::int64_t i = 0; i < count; ++i) {
        const float q[4] = {0, 0, 0, 1};
        std::memcpy(arr.data() + std::size_t(i) * 32, q, 16);
        const float p[4] = {0.f, 0.f, 0.10f, 1.f};
        std::memcpy(arr.data() + std::size_t(i) * 32 + 16, p, 16);
    }
    const auto map = skeleton::joint_bone_index_for(count);
    set(map[0], 0.16f);  // pelvis
    set(map[1], 0.18f);  // chest
    set(map[2], 0.25f);  // neck
    set(map[3], 1.56f);  // head
    set(map[10], 0.14f); // left knee
    set(map[12], 0.08f); // right knee
    set(map[11], 0.03f); // left foot
    set(map[13], 0.00f); // right foot
    set(map[9], 1.00f);  // right hand
    set(3, top_z);
    auto &blk = m.blocks[chunk];
    if (blk.empty()) blk.assign(0x100000, 0);
    const std::array<float, 4> wq{0, 0, 0, 1};
    std::memcpy(blk.data() + off + 0x18, &count, 8);
    std::memcpy(blk.data() + off + 0x28, &bones, 8);
    std::memcpy(blk.data() + off + 0x30, wq.data(), 16);
    std::memcpy(blk.data() + off + 0x40, wp.data(), 12);
    const float one = 1.0f;
    std::memcpy(blk.data() + off + 0x4C, &one, 4);
    return bones;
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

// Direct chain unit test: PlayerArray slot +0x90 pose handle -> pose-entity descriptor (type
// 0x80872) -> SObject (self handle, skeleton handle, entity quaternion) -> skeleton descriptor
// (type 0x209087a, mask 0xffffffff) -> raw entry back-pointer -> component -> pose counts
// (+0x220/+0x250) -> 26 local bone records (+0x260) -> SObject quat rotation + PlayerArray root
// -> 14-joint entity. Also checks the 1 s descriptor cache and the last-good reuse on failure.
void test_direct_chain() {
    const Address base = 0x140000000ULL;
    const std::uint64_t pool = 0x20000000ULL, desc_table = 0x20000080ULL;
    const std::uint64_t so_base = 0x30000000ULL, skel_base = 0x40000000ULL, comp = 0x50000000ULL;
    const std::uint32_t pose_row = 5, skel_row = 6;
    const std::uint32_t pose = (pose_row << 13) | 1u;        // SObject index 1
    const std::uint32_t skh = (skel_row << 13) | 3u;         // skeleton raw entry slot 3
    auto d = std::make_unique<MapDriver>();
    auto *m = d.get();
    auto block_at = [&](Address addr, std::size_t pages = 1) -> std::vector<std::uint8_t> & {
        auto &b = m->blocks[addr];
        if (b.empty()) b.assign(pages * 0x1000, 0);
        return b;
    };
    // handle pool -> descriptor table
    std::uint64_t tmp = pool;
    std::memcpy(block_at(base + skeleton::direct::rva_handle_pool).data(), &tmp, 8);
    tmp = desc_table;
    std::memcpy(block_at(pool).data(), &tmp, 8);
    {
        auto &dt = block_at(desc_table, 2);
        auto put_desc = [&](std::uint32_t row, std::uint64_t bse, std::uint32_t stride, std::uint32_t mask, std::uint32_t id) {
            auto *e = dt.data() + std::size_t(row) * skeleton::direct::desc_stride;
            std::memcpy(e + skeleton::direct::desc_off_base, &bse, 8);
            std::memcpy(e + skeleton::direct::desc_off_stride, &stride, 4);
            std::memcpy(e + skeleton::direct::desc_off_mask, &mask, 4);
            std::memcpy(e + skeleton::direct::desc_off_id, &id, 4);
        };
        put_desc(pose_row, so_base, 0x150, 0x0, skeleton::direct::type_pose_entity);
        put_desc(skel_row, skel_base, 0x20, 0xffffffffu, skeleton::direct::type_skeleton_a);
    }
    // SObject at so_base + 1*0x150: self handle, skeleton handle, quaternion (identity first)
    {
        auto &so = block_at(so_base, 1);
        auto *o = so.data() + 0x150;
        const std::uint32_t self = pose;
        std::memcpy(o + skeleton::direct::sobject_off_self, &self, 4);
        std::memcpy(o + skeleton::direct::sobject_off_skeleton, &skh, 4);
        const float q[4] = {0.f, 0.f, 0.f, 1.f};
        std::memcpy(o + skeleton::direct::sobject_off_quat, q, 16);
    }
    // skeleton raw entry: back-pointer = raw - comp (int32 low, sign-extended by the decoder)
    const std::uint64_t raw_skel = skel_base + 3 * 0x20;
    {
        auto &sk = block_at(skel_base, 1);
        const std::uint64_t bp = raw_skel - comp;
        std::memcpy(sk.data() + 3 * 0x20 + skeleton::direct::skel_off_backptr, &bp, 8);
    }
    // pose component: countA/countB = 26, 26 local bone records (identity quats)
    auto &cb = block_at(comp, 1);
    const std::uint32_t n = 26;
    std::memcpy(cb.data() + skeleton::direct::pose_off_count_a, &n, 4);
    std::memcpy(cb.data() + skeleton::direct::pose_off_count_b, &n, 4);
    auto set_bone = [&](int idx, float x, float y, float z) {
        auto *r = cb.data() + skeleton::direct::pose_off_bones + std::size_t(idx) * 0x20;
        const float q[4] = {0.f, 0.f, 0.f, 1.f};
        const float p[4] = {x, y, z, 1.f};
        std::memcpy(r, q, 16);
        std::memcpy(r + 16, p, 16);
    };
    for (int i = 0; i < int(n); ++i) set_bone(i, 0.f, 0.f, 0.05f + 1.5f * float(i) / float(n));
    const auto map = skeleton::direct::local_joint_index_for(n);
    CHECK(map == (std::array<int, 14>{2, 12, 13, 14, 16, 20, 22, 18, 21, 23, 7, 10, 8, 11}));
    const float heights[14] = {0.97f, 1.17f, 1.44f, 1.66f, 1.35f, 1.13f, 0.98f, 1.35f, 1.13f, 0.98f, 0.48f, 0.03f, 0.48f, 0.03f};
    for (std::size_t j = 0; j < 14; ++j) set_bone(map[j], 0.1f * float(j), -0.05f * float(j), heights[j]);
    const std::array<float, 3> root{10.f, 20.f, 30.f};
    {
        const std::uint32_t lhand = 22; // contract index 6
        set_bone(int(lhand), 0.3f, 0.1f, 1.0f);
    }
    player_array::State arr;
    arr.raw.assign(std::size_t(player_array::stride) * player_array::slots, 0);
    {
        std::memcpy(arr.raw.data() + 4 * player_array::stride + skeleton::direct::slot_off_pose_handle, &pose, 4);
        // player id -> name cluster entry (magic, pid at +0x20, ASCII name at +0x30)
        const std::uint64_t tmp_magic = skeleton::direct::name_magic;
        const std::uint32_t pid = 0x71752DAC;
        std::memcpy(arr.raw.data() + 4 * player_array::stride + skeleton::direct::slot_off_player_id, &pid, 4);
        auto &nc = m->blocks[skeleton::direct::name_cluster_candidate];
        nc.assign(std::size_t(skeleton::direct::name_entry_count) * skeleton::direct::name_entry_stride, 0);
        auto *e = nc.data() + 3 * skeleton::direct::name_entry_stride;
        std::memcpy(e + skeleton::direct::name_off_magic, &tmp_magic, 8);
        std::memcpy(e + skeleton::direct::name_off_pid, &pid, 4);
        std::memcpy(e + skeleton::direct::name_off_text, "Karna", 5);
        player_array::Slot s;
        s.index = 4;
        s.local = false;
        s.pos[0] = root[0];
        s.pos[1] = root[1];
        s.pos[2] = root[2];
        arr.players.push_back(s);
    }
    Backend bk(std::move(d));
    skeleton::direct::State ds;
    CHECK(skeleton::direct::step(bk, base, arr, ds) == 1 && ds.entities.size() == 1);
    CHECK(ds.entities[0].bones.size() == 14 && ds.entities[0].rig_bones == 26);
    CHECK(ds.entities[0].kind == EntityKind::Player && ds.entities[0].label == "player");
    CHECK(ds.names_named == 1 && ds.names_ok && ds.entities[0].name == "Karna");
    CHECK(near(ds.entities[0].feet.x, 10.0) && near(ds.entities[0].feet.z, 30.0));
    CHECK(near(ds.entities[0].head.z, 31.66) && near(ds.entities[0].bones[3].z, 31.66));
    CHECK(near(ds.entities[0].bones[6].x, 10.3) && near(ds.entities[0].bones[6].y, 20.1));
    CHECK(near(ds.entities[0].bones[0].z, 30.97) && near(ds.entities[0].bones[11].z, 30.03));
    CHECK(ds.entities[0].id == skeleton::direct::entity_id_base + 4);
    // 90 deg about Z: local (0.3, 0.1, 1.0) -> (-0.1, 0.3, 1.0)
    {
        const float q[4] = {0.f, 0.f, 0.70710678f, 0.70710678f};
        auto *o = m->blocks.at(so_base).data() + 0x150;
        std::memcpy(o + skeleton::direct::sobject_off_quat, q, 16);
    }
    CHECK(skeleton::direct::step(bk, base, arr, ds) == 1 && ds.entities.size() == 1);
    CHECK(near(ds.entities[0].bones[6].x, 9.9, 1e-3) && near(ds.entities[0].bones[6].y, 20.3, 1e-3));
    // head local (0.3, -0.15, 1.66) rotated 90 deg about Z -> (0.15, 0.3, 1.66)
    CHECK(near(ds.entities[0].bones[3].x, 10.15, 1e-3) && near(ds.entities[0].bones[3].y, 20.3, 1e-3) &&
          near(ds.entities[0].bones[3].z, 31.66, 1e-3));
    // 1 s descriptor cache: a second tick within the refresh window does not re-read descriptors.
    const int before = ds.desc_refresh;
    CHECK(skeleton::direct::step(bk, base, arr, ds) == 1);
    CHECK(ds.desc_refresh == before);
    // Transient failure: bone array unreadable -> last good skeleton reused and re-anchored.
    const auto saved = m->blocks.at(comp);
    m->blocks.erase(comp);
    arr.players[0].pos[0] = 11.0f;
    CHECK(skeleton::direct::step(bk, base, arr, ds) == 0 && ds.entities.size() == 1 && ds.reused == 1);
    CHECK(near(ds.entities[0].feet.x, 11.0) && near(ds.entities[0].bones[3].x, 11.15, 1e-3));
    CHECK(near(ds.entities[0].bones[3].z, 31.66));
    m->blocks[comp] = saved;
    CHECK(skeleton::direct::step(bk, base, arr, ds) == 1);
    // 30/40-bone joint tables: 0..19 same as the 26-bone rig; 40-bone rig uses its own tail.
    const auto m30 = skeleton::direct::local_joint_index_for(30);
    const auto m40 = skeleton::direct::local_joint_index_for(40);
    CHECK(m30 == (std::array<int, 14>{2, 12, 13, 14, 16, 20, 22, 18, 21, 24, 7, 10, 8, 11}));
    CHECK(m40 == (std::array<int, 14>{2, 18, 20, 21, 24, 28, 33, 26, 30, 35, 7, 13, 9, 16}));
    // all PlayerArray rig counts (character models 26/28/30/40) are players -> kind Player
    CHECK(skeleton::direct::is_player_rig(26) && skeleton::direct::is_player_rig(30) && skeleton::direct::is_player_rig(40));
    // ref-derived AI name table (hash -> display name)
    CHECK(games::ref_tables::ai_display_name(0x80A97319u, 0x8D9CB3B4u) == std::string("UESC Grenadier"));
    CHECK(games::ref_tables::ai_display_name(0x80A636E6u, 0xB924EAC8u) == std::string("UESC Recruit"));
}
}

// Fast-path name-cluster lookup: the observed descriptor-table deltas (dt-0x0C6CD820, dt-0x323CDF40,
// dt-0x4BB3DF40, dt-0x18148DD40) are probed once per session anchor before the dynamic sweep, so
// names resolve in 16 small reads; the roster/dynamic sweeps are capped at 8 x 128 KiB chunks/tick.
void test_name_fast_path() {
    auto d = std::make_unique<MapDriver>();
    auto *m = d.get();
    const std::uint64_t dt = 0x4000000000ULL;
    const std::uint64_t cluster = dt - 0x323CDF40ULL;
    auto &nc = m->blocks[cluster];
    nc.assign(std::size_t(skeleton::direct::name_entry_count) * skeleton::direct::name_entry_stride, 0);
    {
        const std::uint64_t magic = skeleton::direct::name_magic;
        const std::uint32_t pid = 0x71752DACu;
        auto *e = nc.data() + 2 * skeleton::direct::name_entry_stride;
        std::memcpy(e + skeleton::direct::name_off_magic, &magic, 8);
        std::memcpy(e + skeleton::direct::name_off_pid, &pid, 4);
        std::memcpy(e + skeleton::direct::name_off_text, "Karna", 5);
    }
    Backend bk(std::move(d));
    skeleton::direct::State ds;
    ds.desc_table = dt;
    skeleton::direct::ensure_names(bk, ds, 1000.0);
    CHECK(ds.names_ok && ds.names_named == 1 && ds.name_cluster == cluster);
    CHECK(ds.names_fast_anchor == dt && ds.names_scan_done && ds.names_scan == cluster);
    CHECK(ds.names.size() == 1 && ds.names[0].first == 0x71752DACu && ds.names[0].second == "Karna");
    // Budget check: with no cluster reachable, one ensure_names call advances the roster sweep and
    // the dynamic scan by at most 8 x 128 KiB each (ref 8 ms budget pattern; no 12 MiB tick stalls).
    skeleton::direct::State bs;
    bs.desc_table = 0x5000000000ULL;
    bs.roster_ptr = 0x6000000000ULL;
    skeleton::direct::ensure_names(bk, bs, 1000.0);
    CHECK(!bs.names_ok);
    CHECK(bs.names_sweep == (bs.roster_ptr - 0x20000000ULL) + 8ULL * 0x20000ULL);
    CHECK(bs.names_scan == (bs.desc_table - 0x60000000ULL) + 8ULL * 0x20000ULL);
    // The fast path runs once per anchor: a second call does not move name_cluster.
    CHECK(bs.names_fast_anchor == bs.desc_table);
    const auto cluster_after = bs.name_cluster;
    skeleton::direct::ensure_names(bk, bs, 2000.0);
    CHECK(bs.name_cluster == cluster_after);
}

// ref stat-table health/shield probe (FUN_180184050 layout): the direct chain feeds candidate
// object bases (pose SObject, pose component, skeleton entry) into a budgeted probe of the 9
// windows 0x2F00+k*0x3000; a valid stat block sets health/shield (0..1 -> HP percent), an invalid
// block (health out of the [-0.001, 1.001] gate) leaves the default 100 HP.
void test_stat_probe() {
    auto d = std::make_unique<MapDriver>();
    auto *m = d.get();
    const std::uint64_t base = 0x7000000000ULL;
    const std::uint32_t w1 = refcore::stat_window_first + refcore::stat_window_step;
    auto &blk = m->blocks[base + w1];
    blk.assign(refcore::stat_window_size, 0);
    const std::uint32_t s = 0x120;
    const std::uint32_t hdr[4] = {1u, 0u, 0xE00u, 0u};
    std::memcpy(blk.data() + s, hdr, 16);
    for (int i = 0; i < 4; ++i) { const std::uint32_t ff = 0xFFFFFFFFu; std::memcpy(blk.data() + s + 0x30 + i * 4, &ff, 4); }
    std::memcpy(blk.data() + s + 0x40, refcore::stat_sig30, sizeof refcore::stat_sig30);
    const float h = 0.676f, sh = 0.25f;
    std::memcpy(blk.data() + s + 0x40 + refcore::stat_health_delta, &h, 4);
    std::memcpy(blk.data() + s + 0x40 + refcore::stat_shield_delta, &sh, 4);
    Backend bk(std::move(d));
    skeleton::direct::State st;
    const std::vector<skeleton::direct::StatTarget> targets{{0xABCDu, {0, base, 0}}};
    skeleton::direct::ensure_stats(bk, st, targets, 1000.0); // budget 3 windows: w0 miss, w1 hit
    const auto *sv = skeleton::direct::lookup_stat(st, 0xABCDu);
    CHECK(sv != nullptr && sv->health > 0.67f && sv->health < 0.68f && sv->shield == 0.25f);
    CHECK(st.stat_hits == 1 && st.stat_values.size() == 1 && sv->base_idx == 1 && sv->window == 1);
    // Refresh after stats_refresh_ms re-reads the same window and updates the timestamp.
    skeleton::direct::ensure_stats(bk, st, targets, 2000.0);
    CHECK(st.stat_values.size() == 1 && st.stat_values[0].ms == 2000.0);
    // Out-of-range health (2.0 > 1.001) is rejected: no stat value is recorded for the pid.
    auto d2 = std::make_unique<MapDriver>();
    auto *m2 = d2.get();
    auto &blk2 = m2->blocks[base + refcore::stat_window_first];
    blk2.assign(refcore::stat_window_size, 0);
    std::memcpy(blk2.data() + s, hdr, 16);
    for (int i = 0; i < 4; ++i) { const std::uint32_t ff = 0xFFFFFFFFu; std::memcpy(blk2.data() + s + 0x30 + i * 4, &ff, 4); }
    std::memcpy(blk2.data() + s + 0x40, refcore::stat_sig30, sizeof refcore::stat_sig30);
    const float badh = 2.0f;
    std::memcpy(blk2.data() + s + 0x40 + refcore::stat_health_delta, &badh, 4);
    std::memcpy(blk2.data() + s + 0x40 + refcore::stat_shield_delta, &sh, 4);
    Backend bk2(std::move(d2));
    skeleton::direct::State st2;
    const std::vector<skeleton::direct::StatTarget> t2{{0xBEEFu, {base, 0, 0}}};
    for (double now = 1000.0; now <= 1300.0; now += 100.0) skeleton::direct::ensure_stats(bk2, st2, t2, now);
    CHECK(skeleton::direct::lookup_stat(st2, 0xBEEFu) == nullptr && st2.stat_hits == 0);
}

// ref's own container/object type table (ref_container_tags.hpp, payload .rdata RVA 0x387178):
// classify() uses it first for SObject+0xA8 tags and takes name + category + tier from it.
void test_ref_container_tags() {
    std::uint8_t rec[skeleton::item::master_stride]{};
    {
        const std::uint32_t tag = 0x80A82A15u; // "Fire Equipment Cabinet", category 4 (special), tier 0
        std::memcpy(rec + 0xA8, &tag, 4);
        skeleton::item::Track t;
        skeleton::item::classify(rec, t);
        CHECK(!t.is_item && t.def == tag && t.category == 4 && t.tier == 0 && t.name == "Fire Equipment Cabinet");
    }
    {
        const std::uint32_t tag = 0x80B06546u; // "Firestorm Arms Locker", category 1 (weapons), tier 2
        std::memcpy(rec + 0xA8, &tag, 4);
        skeleton::item::Track t;
        skeleton::item::classify(rec, t);
        CHECK(!t.is_item && t.def == tag && t.category == 1 && t.tier == 2 && t.name == "Firestorm Arms Locker");
    }
    {
        const std::uint32_t tag = 0x80B72EC9u; // "UESC T3 Lockbox", category 2 (valuables), tier 3
        std::memcpy(rec + 0xA8, &tag, 4);
        skeleton::item::Track t;
        skeleton::item::classify(rec, t);
        CHECK(!t.is_item && t.def == tag && t.category == 2 && t.tier == 3 && t.name == "UESC T3 Lockbox");
    }
}

// Loot type-key lane (ref_loot_type_keys.hpp + item::resolve_type_keys): a loot handle's descriptor
// slot (desc 959..964, stride 0x20) holds 0xC000xxxx at dword0, constant per ref type_hash; the
// table maps it to ref's exact container name/category/tier.
void test_type_key_lane() {
    using namespace skeleton::item;
    CHECK(typekey::find(0xC0008264u) && std::string(typekey::find(0xC0008264u)->name) == "Trunk");
    CHECK(typekey::find(0xC0007844u) && std::string(typekey::find(0xC0007844u)->name) == "Strongbox");
    CHECK(typekey::find(0x12345678u) == nullptr); // not a 0xC000xxxx key
    // Ambiguous item key: no name (several items share it) but the category is consistent.
    CHECK(typekey::find(0xC00040C4u) == nullptr && typekey::hint(0xC00040C4u) && typekey::hint(0xC00040C4u)->category == 3);
    const std::uint32_t h = (961u << 13) | 1836u; // live-shaped loot handle: desc 961, index 1836
    const Address pool = 0x555500000000ULL, dt = 0x555500010000ULL, dbase = 0x555500050000ULL;
    auto drv = std::make_unique<MapDriver>();
    auto *m = drv.get();
    {
        auto &b = m->blocks[0x100000 + refcore::rva_handle_pool];
        b.assign(8, 0);
        std::memcpy(b.data(), &pool, 8);
    }
    {
        auto &b = m->blocks[pool];
        b.assign(8, 0);
        std::memcpy(b.data(), &dt, 8);
    }
    {
        auto &row = m->blocks[dt + 961 * 0x40];
        row.assign(0x40, 0);
        std::memcpy(row.data() + 8, &dbase, 8);
        const std::uint32_t stride = 0x20;
        std::memcpy(row.data() + 0x30, &stride, 4);
    }
    {
        auto &row = m->blocks[dbase + 1836 * 0x20];
        row.assign(0x20, 0);
        const std::uint32_t key = 0xC0008264u;
        std::memcpy(row.data(), &key, 4);
    }
    Backend bk(std::move(drv));
    State st;
    Track t;
    t.handle = h;
    t.name = "Container";
    t.category = 0xFF;
    st.tracks[h] = t;
    resolve_type_keys(bk, 0x100000, st, 1000.0);
    const auto it = st.type_keys.find(h);
    CHECK(it != st.type_keys.end() && it->second == 0xC0008264u);
    const auto *row = typekey::find(it->second);
    CHECK(row && std::string(row->name) == "Trunk" && row->pool_kind == 9 && row->category == 3 && row->tier == 1);
}

// ref search behavior: mark the nearest unsearched loot track within radius as opened (hidden by
// the LootStyle::hide_opened rule in draw_entities); already-opened tracks are skipped.
void test_mark_searched() {
    skeleton::item::State st;
    skeleton::item::Track a; a.handle = 11; a.name = "Trunk"; a.pos[0] = 0; a.pos[1] = 0; a.pos[2] = 0;
    skeleton::item::Track b; b.handle = 12; b.name = "Coffers"; b.pos[0] = 10; b.pos[1] = 0; b.pos[2] = 0;
    skeleton::item::Track c; c.handle = 0; c.name = "NoHandle"; c.pos[0] = 0.2f; c.pos[1] = 0; c.pos[2] = 0;
    st.tracks[11] = a; st.tracks[12] = b; st.tracks[0] = c;
    const float near0[3] = {1.0f, 0.f, 0.f};
    CHECK(skeleton::item::mark_searched(st, near0, 3.f) == "Trunk");
    CHECK(st.tracks[11].opened && !st.tracks[12].opened && !st.tracks[0].opened);
    CHECK(skeleton::item::mark_searched(st, near0, 3.f).empty()); // no other unsearched track in range
    const float near10[3] = {9.5f, 0.f, 0.f};
    CHECK(skeleton::item::mark_searched(st, near10, 20.f) == "Coffers" && st.tracks[12].opened);
    CHECK(skeleton::item::mark_searched(st, near10, 20.f).empty());
}

int main() {
    try {
        test_direct_chain();
        test_name_fast_path();
        test_stat_probe();
        test_ref_container_tags();
        test_type_key_lane();
        test_mark_searched();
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
            CHECK(skeleton::is_model_space({-0.3, 0.0, -1.6}) && !skeleton::is_model_space({-104.1, -26.5, -0.2}));
            CHECK(skeleton::is_model_space({0.0, 0.0, 0.0}) && !skeleton::is_model_space({-151.8, -27.0, 4.5}));
        }

        // --- per-rig-kind joint tables: 85-bone rigs shift indices >= 26 by +2, 96-bone rigs by +4
        // (r_hand 76/78, l_foot 31/33, r_foot 30/32); 81/88/103 keep the base table. Standing and
        // collapsed (downed) poses are accepted; zeroed knees / swapped pelvis are rejected.
        {
            const auto m81 = skeleton::joint_bone_index_for(81);
            const auto m88 = skeleton::joint_bone_index_for(88);
            const auto m85 = skeleton::joint_bone_index_for(85);
            const auto m96 = skeleton::joint_bone_index_for(96);
            const auto m103 = skeleton::joint_bone_index_for(103);
            CHECK(m81 == skeleton::joint_bone_index && m88 == skeleton::joint_bone_index && m103 == skeleton::joint_bone_index);
            CHECK(m85[9] == 76 && m85[11] == 31 && m85[13] == 30 && m85[0] == 6 && m85[3] == 1);
            CHECK(m96[9] == 78 && m96[11] == 33 && m96[13] == 32 && m96[0] == 6 && m96[3] == 1);
            auto layout = std::make_unique<MapDriver>();
            put_camera(*layout, base);
            const Address c96 = skeleton::actor_range_start + 20 * skeleton::chunk_bytes;
            const Address c85 = skeleton::actor_range_start + 21 * skeleton::chunk_bytes;
            const Address c84 = skeleton::actor_range_start + 22 * skeleton::chunk_bytes;
            const Address b96 = put_instance(*layout, c96, 0x1000, 96, {-100.0f, -20.0f, 0.0f}, {0, 0, 0, 1});
            const Address b85 = put_instance(*layout, c85, 0x1000, 85, {-110.0f, -20.0f, 0.0f}, {0, 0, 0, 1});
            const Address b84 = put_instance(*layout, c84, 0x1000, 84, {-120.0f, -20.0f, 0.0f}, {0, 0, 0, 1});
            auto &x96 = layout->blocks[b96];
            const float high = 1.5f;
            CHECK(skeleton::humanoid_rig(x96.data(), 96) && skeleton::humanoid_pose_ok(x96.data(), 96));
            CHECK(skeleton::humanoid_rig(layout->blocks[b85].data(), 85) && skeleton::humanoid_pose_ok(layout->blocks[b85].data(), 85));
            CHECK(skeleton::humanoid_rig(layout->blocks[b84].data(), 84) && skeleton::humanoid_pose_ok(layout->blocks[b84].data(), 84));
            auto torn96 = x96;
            std::memcpy(torn96.data() + 8 * 32 + 16 + 8, &high /*1.5*/, 4); // left knee at 1.5 -> outside 0.02..1.0
            CHECK(!skeleton::humanoid_pose_ok(torn96.data(), 96));
            torn96 = x96;
            const float zero = 0.f;
            std::memcpy(torn96.data() + 8 * 32 + 16 + 8, &zero, 4); // zeroed left knee
            CHECK(!skeleton::humanoid_pose_ok(torn96.data(), 96));
            torn96 = x96;
            std::memcpy(torn96.data() + 8 * 32 + 16 + 8, &zero, 4);
            std::memcpy(torn96.data() + 7 * 32 + 16 + 8, &zero, 4);
            CHECK(!skeleton::humanoid_pose_ok(torn96.data(), 96));
            torn96 = x96;
            std::memcpy(torn96.data() + 6 * 32 + 16 + 8, &high, 4); // swapped pelvis
            CHECK(!skeleton::humanoid_pose_ok(torn96.data(), 96));
            // 96-bone table: joint 11 = bone 33 (left foot, 0.03), joint 9 = bone 78 (right hand, 1.10).
            const auto j96 = skeleton::compose_14_joints(layout->blocks[c96].data() + 0x1000, 0x50, x96.data(), x96.size());
            CHECK(j96.has_value());
            CHECK(near((*j96)[11].z, 0.03) && near((*j96)[9].z, 1.10) && near((*j96)[13].z, 0.03) && near((*j96)[3].z, 1.66));
            const auto &x85 = layout->blocks[b85];
            const auto j85 = skeleton::compose_14_joints(layout->blocks[c85].data() + 0x1000, 0x50, x85.data(), x85.size());
            CHECK(j85.has_value());
            CHECK(near((*j85)[11].z, 0.03) && near((*j85)[9].z, 1.10) && near((*j85)[13].z, 0.03) && near((*j85)[1].z, 1.17));
        }

        // --- feed_step: the discovery pass queues every chunk; each tick reads the hot prefix plus at
        // least two cold chunks and publishes as soon as every hot chunk has been visited.
        // Chunk 1 holds an 88-bone 1.66 m rig (base table), a 46-bone prop (skipped) and a copy of
        // chunk 0's rig (deduped); chunk 2 holds a 96-bone 1.66 m rig (shifted table, feet 32/33).
        const std::array<float, 3> wp88{-166.0f, -24.0f, -5.38f};
        put_instance(*map, skeleton::actor_range_start + skeleton::chunk_bytes, 0x1000, 88, wp88, {0, 0, 0, 1});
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
        CHECK(st.hot_chunks() == 2 && st.score[0] == 3 && st.score[1] == 3);
        if (snap.entities.size() != 2) std::cerr << "entities=" << snap.entities.size() << " " << status << "\n";
        CHECK(snap.entities.size() == 2);
        {
            const auto &e = snap.entities[0];
            CHECK(e.id == 0x534B4500ULL && e.label == "player" && e.kind == EntityKind::Player && e.rig_bones == 81 &&
                  e.bones.size() == 14);
            // head/feet are the rig root and root + 1.66 m (stable box anchor), bones carry the joints.
            CHECK(near(e.head.x, wp[0]) && near(e.head.y, wp[1]) && near(e.head.z, double(wp[2]) + 1.66));
            CHECK(near(e.feet.x, wp[0]) && near(e.feet.y, wp[1]) && near(e.feet.z, wp[2]));
            const auto j3 = expected(1);
            CHECK(near(e.bones[3].x, j3.x) && near(e.bones[3].z, j3.z));
            const auto &e88 = snap.entities[1];
            CHECK(e88.id == 0x534B4501ULL && e88.bones.size() == 14);
            // Category evidence: the 81-bone rig is a Player, the 88/96-bone kinds are AI.
            CHECK(e88.kind == EntityKind::AI && e88.label == "ai" && e88.rig_bones == 88);
            CHECK(status.find("players=1 ai=1") != std::string::npos);
            CHECK(near(e88.feet.x, wp88[0]) && near(e88.head.z, double(wp88[2]) + 1.66));
            CHECK(near(e88.bones[3].z, double(wp88[2]) + 1.66));     // head joint bone 1
            CHECK(near(e88.bones[9].z, double(wp88[2]) + 1.10));     // right hand joint bone 74 (base table)
            CHECK(near(e88.bones[11].z, double(wp88[2]) + 0.03));    // left foot joint bone 29 (base table)
        }
        CHECK(skeleton::dbg_hits == 2);
        CHECK(st.hot_end == 2 && st.queue[0] == 0 && st.queue[1] == 1); // hot chunks first, unread cold chunks carried over

        // --- tick 2 (budget max(1, hot_end + 2) = 4: hot chunks 0,1, carried cold chunks 2,3): the
        // 96-bone rig in chunk 2 becomes a third hot chunk and is published with the next id.
        skeleton::feed_step(snap, backend, st, base, status, 1);
        CHECK(st.sweep == 2);
        if (snap.entities.size() != 3) std::cerr << "entities=" << snap.entities.size() << " " << status << "\n";
        CHECK(snap.entities.size() == 3);
        CHECK(snap.entities[0].id == 0x534B4500ULL && snap.entities[1].id == 0x534B4501ULL && snap.entities[2].id == 0x534B4502ULL);
        CHECK(near(snap.entities[2].head.z, 4.5 + 1.66, 1e-3));
        CHECK(near(snap.entities[2].bones[11].z, 4.5 + 0.03, 1e-3)); // 96-bone left foot = bone 33
        CHECK(near(snap.entities[2].bones[9].z, 4.5 + 1.10, 1e-3));  // 96-bone right hand = bone 78
        CHECK(snap.entities[2].kind == EntityKind::AI && snap.entities[2].rig_bones == 96 && snap.entities[2].label == "ai");
        CHECK(st.hot_chunks() == 3 && st.score[1] == 3 && st.hot_end == 3);

        // --- a failed hot-chunk read (chunk 2 erased): retried twice later in the same cycle, the
        // chunk stays hot (score kept), and its tracked entity is kept while it is not seen.
        map->blocks.erase(skeleton::actor_range_start + 2 * skeleton::chunk_bytes);
        const auto fail_before = skeleton::dbg_reads_fail;
        const auto sweeps_before = st.sweep;
        skeleton::feed_step(snap, backend, st, base, status, 1);
        CHECK(st.sweep == sweeps_before + 1);
        CHECK(skeleton::dbg_reads_fail >= fail_before + 3); // chunk 2 tried 3 times
        CHECK(st.score[2] == 3 && st.fail_count[2] == 3);   // unread hot chunk keeps its score (stays hot)
        CHECK(st.hot_chunks() == 3);
        CHECK(snap.entities.size() == 3);                   // tracker keeps the unseen rig within expire_ticks
        CHECK(st.tracked.size() == 3 && st.tracked[0].entity.id == 0x534B4500ULL && st.tracked[1].entity.id == 0x534B4501ULL &&
              st.tracked[2].entity.id == 0x534B4502ULL);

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

        // --- pose-buffer copies: the published root is smoothed toward a newly matched copy
        // (0.6) and a track keeps the copy of the chunk it was last read from (no hopping).
        {
            auto copy_driver = std::make_unique<MapDriver>();
            auto *cm = copy_driver.get();
            put_camera(*cm, base);
            const Address c0 = skeleton::actor_range_start;
            const Address c1 = skeleton::actor_range_start + skeleton::chunk_bytes;
            put_instance(*cm, c0, 0x800, 81, {-140.0f, -30.0f, 0.0f}, {0, 0, 0, 1}); // copy A (0.7 m from B)
            put_instance(*cm, c1, 0x800, 81, {-139.3f, -30.0f, 0.0f}, {0, 0, 0, 1}); // copy B
            Backend cback(std::move(copy_driver));
            skeleton::FeedState cs;
            Snapshot csnap;
            std::string cstatus;
            skeleton::feed_step(csnap, cback, cs, base, cstatus, 8); // chunk 0 first -> copy A; chunk 1 copy is deduped
            CHECK(cs.tracked.size() == 1 && csnap.entities.size() == 1);
            CHECK(cs.tracked[0].chunk == 0 && near(cs.tracked[0].pos.x, -140.0, 1e-3) && near(cs.tracked[0].disp.x, -140.0, 1e-3));
            cm->blocks.erase(c0); // copy A gone: the track moves to copy B; the published root moves 60% of the way
            skeleton::feed_step(csnap, cback, cs, base, cstatus, 8);
            CHECK(cs.tracked.size() == 1 && cs.tracked[0].chunk == 1 && near(cs.tracked[0].pos.x, -139.3, 1e-3));
            CHECK(near(cs.tracked[0].disp.x, -140.0 + skeleton::track_pos_smoothing * 0.7, 1e-3));
            CHECK(csnap.entities.size() == 1 && near(csnap.entities[0].feet.x, -140.0 + skeleton::track_pos_smoothing * 0.7, 1e-3) &&
                  near(csnap.entities[0].head.x, -140.0 + skeleton::track_pos_smoothing * 0.7, 1e-3));
            // copy A is back next to copy B (B nudged 0.05 m): the track stays on B's chunk, one track only.
            put_instance(*cm, c0, 0x800, 81, {-140.0f, -30.0f, 0.0f}, {0, 0, 0, 1});
            put_instance(*cm, c1, 0x800, 81, {-139.25f, -30.0f, 0.0f}, {0, 0, 0, 1});
            skeleton::feed_step(csnap, cback, cs, base, cstatus, 8);
            CHECK(cs.tracked.size() == 1 && cs.tracked[0].chunk == 1 && near(cs.tracked[0].pos.x, -139.25, 1e-3));
            {
                const double disp1 = -140.0 + skeleton::track_pos_smoothing * 0.7;
                CHECK(near(cs.tracked[0].disp.x, disp1 + skeleton::track_pos_smoothing * (-139.25 - disp1), 1e-3));
            }
        }

        // --- camera failure: ticks are not scanned, camfail counts, tracked entities persist while
        // within expire_ticks and are dropped afterwards.
        map->blocks.erase(0x400000);
        const auto camfail_before = skeleton::dbg_cam_fail;
        skeleton::feed_step(snap, backend, st, base, status, 4);
        CHECK(!st.cam_ok && st.cam_fail_events >= 1 && skeleton::dbg_cam_fail == camfail_before + 1);
        CHECK(snap.entities.size() == 3); // tracked set is kept while the camera is unreadable
        CHECK(status.find("cam=0") != std::string::npos && status.find("camfail=") != std::string::npos);
        for (int i = 0; i <= st.expire_ticks; ++i) skeleton::feed_step(snap, backend, st, base, status, 4);
        CHECK(snap.entities.empty() && st.tracked.empty()); // not seen for expire_ticks -> dropped

        // --- collapsed / downed rigs are tracked: an 85-bone 2.2 m rig (shifted table: feet 30/31,
        // r_hand 76) and an 88-bone 2.2 m rig (base table, feet 28/29) both use the 2.27 m box
        // height, and the 85-bone rig's joints come from the shifted indices.
        {
            auto big_driver = std::make_unique<MapDriver>();
            auto *bmap = big_driver.get();
            put_camera(*bmap, base);
            const Address c0 = skeleton::actor_range_start;
            const std::array<float, 3> wp85{-160.2f, -17.7f, -6.88f};
            const std::array<float, 3> wp88b{-168.1f, -0.9f, -5.38f};
            const Address b85 = put_collapsed(*bmap, c0, 0x1000, 85, wp85);
            const Address b88 = put_collapsed(*bmap, skeleton::actor_range_start + skeleton::chunk_bytes, 0x1000, 88, wp88b);
            (void)b88;
            Backend big_backend(std::move(big_driver));
            skeleton::FeedState bs;
            Snapshot bsnap;
            std::string bstatus;
            skeleton::feed_step(bsnap, big_backend, bs, base, bstatus, 8);
            if (bsnap.entities.size() != 2) std::cerr << "big entities=" << bsnap.entities.size() << " " << bstatus << "\n";
            CHECK(bsnap.entities.size() == 2);
            const auto &e85 = bsnap.entities[0];
            CHECK(e85.kind == EntityKind::AI && e85.rig_bones == 85);
            CHECK(near(e85.head.z, double(wp85[2]) + 2.27) && near(e85.feet.z, wp85[2]));
            CHECK(near(e85.bones[11].z, double(wp85[2]) + 0.03)); // left foot joint = bone 31 (base 29 + 2)
            CHECK(near(e85.bones[9].z, double(wp85[2]) + 1.00));  // right hand joint = bone 76 (base 74 + 2)
            CHECK(near(e85.bones[3].z, double(wp85[2]) + 1.56));  // head joint = bone 1
            const auto &e88 = bsnap.entities[1];
            CHECK(e88.kind == EntityKind::AI && e88.rig_bones == 88);
            CHECK(near(e88.head.z, double(wp88b[2]) + 2.27));
            CHECK(near(e88.bones[9].z, double(wp88b[2]) + 1.00));  // right hand joint = bone 74 (base table)
            CHECK(near(e88.bones[11].z, double(wp88b[2]) + 0.03)); // left foot joint = bone 29 (base table)
            (void)b85;
        }
        // --- player array fast path: slot + 0x100 is XOR-encrypted with the slot key (cached per
        // key RVA), the plain slot is the local player, origin slots are empty. The read produces
        // the local slot flagged local and the decrypted player; the feed publishes the array
        // player as a Player entity (synthetic joints) even without any skeleton rig.
        {
            auto ad = std::make_unique<MapDriver>();
            auto *am = ad.get();
            put_camera(*am, base);
            const Address list = 0x1BAD9000000ULL;
            std::vector<std::uint8_t> arr(player_array::stride * player_array::slots, 0);
            auto slotp = [&](std::uint32_t i) { return arr.data() + std::size_t(i) * player_array::stride; };
            // slot 3: plain local position
            const float lp[4] = {-151.5f, -41.25f, 7.25f, 1.0f};
            std::memcpy(slotp(3) + player_array::off_plain, lp, 16);
            // slot 5: encrypted (10, 20, 30) with key 0x1122334455667788, key rva 0x20000
            const std::uint64_t key = 0x1122334455667788ULL;
            const float ep[4] = {10.f, 20.f, 30.f, 1.f};
            std::uint64_t q[2];
            std::memcpy(q, ep, 16);
            q[0] ^= key;
            q[1] ^= key;
            std::memcpy(slotp(5) + player_array::off_enc, q, 16);
            const std::uint32_t krva = 0x20000;
            std::memcpy(slotp(5) + player_array::off_key_rva, &krva, 4);
            // slot 7: encrypted origin (0,0,0) -> stale, skipped
            std::memcpy(slotp(7) + player_array::off_key_rva, &krva, 4);
            // slot 7 encrypted origin: 0 ^ key
            q[0] = key;
            q[1] = key;
            std::memcpy(slotp(7) + player_array::off_enc, q, 16);
            am->blocks[list] = arr;
            auto put_at = [&](Address addr, const void *src, std::size_t n) {
                const Address page = addr & ~0xFFFULL;
                if (!am->blocks.count(page)) am->blocks[page] = std::vector<std::uint8_t>(0x1000, 0);
                std::memcpy(am->blocks[page].data() + (addr - page), src, n);
            };
            const std::uint64_t list_value = list;
            put_at(base + player_array::rva_player_list, &list_value, 8);
            const float lpos[4] = {-125.4f, -24.4f, 0.0017f, 1.0f};
            put_at(base + player_array::rva_local_pos, lpos, 16);
            player_array::State ps;
            ps.keys[krva] = key; // cached key (the stub evaluator is exercised live)
            Backend ab(std::move(ad));
            player_array::read_slots(ab, base, ps);
            CHECK(ps.players.size() == 2);
            CHECK(ps.players[0].local && near(ps.players[0].pos[0], -151.5, 1e-3));
            CHECK(!ps.players[1].local && ps.players[1].index == 5);
            CHECK(near(ps.players[1].pos[0], 10.0, 1e-4) && near(ps.players[1].pos[1], 20.0, 1e-4) && near(ps.players[1].pos[2], 30.0, 1e-4));
            CHECK(!ps.players[1].has_head && !ps.players[1].has_torso); // no extra blocks in this slot
            (void)am;
            // extra body-point blocks: +0x140 torso, +0x170 head (key stub RVA at block+0x24)
            {
                auto bd = std::make_unique<MapDriver>();
                auto *bm = bd.get();
                put_camera(*bm, base);
                std::vector<std::uint8_t> arr2(player_array::stride * player_array::slots, 0);
                auto sp2 = [&](std::uint32_t i) { return arr2.data() + std::size_t(i) * player_array::stride; };
                const float lp2[4] = {-151.5f, -41.25f, 7.25f, 1.0f};
                std::memcpy(sp2(3) + player_array::off_plain, lp2, 16);
                const std::uint64_t k1 = 0x1122334455667788ULL, k2 = 0x0F1E2D3C4B5A6978ULL;
                const std::uint32_t r1 = 0x20000, r2 = 0x24000, r3 = 0x28000;
                std::uint64_t qq[2];
                const float p5[4] = {10.f, 20.f, 30.f, 1.f};
                std::memcpy(qq, p5, 16);
                qq[0] ^= k1; qq[1] ^= k1;
                std::memcpy(sp2(5) + player_array::off_enc, qq, 16);
                std::memcpy(sp2(5) + player_array::off_key_rva, &r1, 4);
                const float hp[4] = {10.1f, 20.2f, 31.5f, 1.f};
                std::memcpy(qq, hp, 16);
                qq[0] ^= k2; qq[1] ^= k2;
                std::memcpy(sp2(5) + 0x170, qq, 16);
                std::memcpy(sp2(5) + 0x170 + 0x24, &r2, 4);
                const float tp[4] = {10.05f, 20.1f, 31.15f, 1.f};
                std::memcpy(qq, tp, 16);
                qq[0] ^= k2; qq[1] ^= k2;
                std::memcpy(sp2(5) + 0x140, qq, 16);
                std::memcpy(sp2(5) + 0x140 + 0x24, &r3, 4);
                bm->blocks[list] = arr2;
                auto put_at2 = [&](Address addr, const void *src, std::size_t n) {
                    const Address page = addr & ~0xFFFULL;
                    if (!bm->blocks.count(page)) bm->blocks[page] = std::vector<std::uint8_t>(0x1000, 0);
                    std::memcpy(bm->blocks[page].data() + (addr - page), src, n);
                };
                const std::uint64_t lv2 = list;
                put_at2(base + player_array::rva_player_list, &lv2, 8);
                put_at2(base + player_array::rva_local_pos, lpos, 16);
                player_array::State ps2;
                ps2.keys[r1] = k1; ps2.keys[r2] = k2; ps2.keys[r3] = k2;
                Backend ab2(std::move(bd));
                player_array::read_slots(ab2, base, ps2);
                CHECK(ps2.players.size() == 2);
                CHECK(ps2.players[1].has_head && ps2.players[1].has_torso && !ps2.players[1].has_top);
                CHECK(near(ps2.players[1].head[2], 31.5, 1e-3) && near(ps2.players[1].torso[2], 31.15, 1e-3));
                CHECK(near(ps2.players[1].head[0], 10.1, 1e-3));
            }
        }
        // --- Tiger / Destiny 2 style skeleton component layouts: inline component (root quat +0xB0,
        // root pos +0xC0, u32 count +0x140, bones inline at +0x180 stride 0x20) and the instance
        // block (int64 count +0x18, bone ptr +0x28, quat +0x30, pos +0x40) are both recognised.
        {
            std::vector<std::uint8_t> comp(0x180 + 81 * 0x20, 0);
            const float rq[4] = {0, 0, 0, 1};
            const float rp[4] = {50.f, 60.f, 0.5f, 1.f};
            const std::uint32_t cnt = 81;
            std::memcpy(comp.data() + 0xB0, rq, 16);
            std::memcpy(comp.data() + 0xC0, rp, 16);
            std::memcpy(comp.data() + 0x140, &cnt, 4);
            for (int i = 0; i < 81; ++i) {
                std::memcpy(comp.data() + 0x180 + i * 0x20, rq, 16);
                const float p4[4] = {i * 0.001f, i * 0.002f, bone_z(i, 81), 1.f};
                std::memcpy(comp.data() + 0x180 + i * 0x20 + 16, p4, 16);
            }
            tiger::RigView v;
            CHECK(tiger::detect(comp.data(), comp.size(), v) == 1 && v.layout == 1 && v.count == 81);
            CHECK(near(v.pos[0], 50.0) && near(v.pos[2], 0.5));
            const auto j = tiger::joints_14(v, comp.data() + 0x180, comp.size() - 0x180);
            CHECK(j.has_value());
            CHECK(near((*j)[3].x, 50.0 + 0.001, 1e-4) && near((*j)[3].y, 60.0 + 0.002, 1e-4) && near((*j)[3].z, 0.5 + 1.66, 1e-4));
            CHECK(near((*j)[0].z, 0.5 + 0.97, 1e-4) && near((*j)[11].z, 0.5 + 0.03, 1e-4));
            std::vector<std::uint8_t> zeros(0x200, 0);
            CHECK(tiger::detect(zeros.data(), zeros.size(), v) == -1);
            // D2-style component with BONES (+0x180) being a pointer instead of inline records
            {
                std::vector<std::uint8_t> comp2(0x200, 0);
                const std::uint64_t bptr = 0x1BADB800000ULL;
                std::memcpy(comp2.data() + 0xB0, rq, 16);
                std::memcpy(comp2.data() + 0xC0, rp, 16);
                std::memcpy(comp2.data() + 0x140, &cnt, 4);
                std::memcpy(comp2.data() + 0x180, &bptr, 8);
                tiger::RigView v2;
                CHECK(tiger::detect(comp2.data(), comp2.size(), v2) == 2 && v2.layout == 2 && v2.count == 81 && v2.bone_ptr == bptr);
                // joints from the pointed-to bone records (same 0x20 record shape, root quat/pos from the component)
                std::vector<std::uint8_t> bl(81 * 0x20, 0);
                for (int i = 0; i < 81; ++i) {
                    std::memcpy(bl.data() + i * 0x20, rq, 16);
                    const float p4[4] = {i * 0.001f, i * 0.002f, bone_z(i, 81), 1.f};
                    std::memcpy(bl.data() + i * 0x20 + 16, p4, 16);
                }
                const auto j2 = tiger::joints_14(v2, bl.data(), bl.size());
                CHECK(j2.has_value());
                CHECK(near((*j2)[3].z, 0.5 + 1.66, 1e-4) && near((*j2)[0].z, 0.5 + 0.97, 1e-4));
            }
            auto ld = std::make_unique<MapDriver>();
            put_camera(*ld, base);
            const Address b0 = put_instance(*ld, skeleton::actor_range_start, 0x1000, 81, {-100.f, -20.f, 0.f}, {0, 0, 0, 1});
            (void)b0;
            const auto &inst = ld->blocks[skeleton::actor_range_start];
            CHECK(tiger::detect(inst.data() + 0x1000, 0x50, v) == 0 && v.layout == 0 && v.count == 81);
            CHECK(near(v.pos[0], -100.0));
        }

        // --- an inline Tiger/D2-style skeleton component in the actor heap window is picked up by
        // the chunk sweep as well (world pos float4 at +0xC0, count +0x140, bones inline +0x180).
        {
            auto sd = std::make_unique<MapDriver>();
            put_camera(*sd, base);
            std::vector<std::uint8_t> ob(0x100000, 0);
            const std::size_t st2 = 0x2000;
            const float rq[4] = {0, 0, 0, 1};
            const float rp[4] = {-120.f, 10.f, 0.f, 1.f};
            const std::uint32_t cc = 81;
            std::memcpy(ob.data() + st2 + 0xB0, rq, 16);
            std::memcpy(ob.data() + st2 + 0xC0, rp, 16);
            std::memcpy(ob.data() + st2 + 0x140, &cc, 4);
            for (int i = 0; i < 81; ++i) {
                std::memcpy(ob.data() + st2 + 0x180 + i * 0x20, rq, 16);
                const float p4[4] = {i * 0.001f, i * 0.002f, bone_z(i, 81), 1.f};
                std::memcpy(ob.data() + st2 + 0x180 + i * 0x20 + 16, p4, 16);
            }
            sd->blocks[skeleton::actor_range_start] = ob;
            Backend b2(std::move(sd));
            skeleton::FeedState fs2;
            Snapshot s2;
            std::string stt;
            skeleton::feed_step(s2, b2, fs2, base, stt, 8);
            if (s2.entities.size() != 1) std::cerr << "inline sweep entities=" << s2.entities.size() << " " << stt << "\n";
            CHECK(s2.entities.size() == 1 && s2.entities[0].bones.size() == 14 && s2.entities[0].rig_bones == 81);
            CHECK(near(s2.entities[0].bones[0].z, 0.97, 1e-3) && near(s2.entities[0].feet.x, -120.0, 1e-3));
        }

        // --- player array + feed + skeleton component: the array entry carries a pointer (field
        // +0x150) to a D2-style inline skeleton component. The probe finds the field, the
        // component's bones are used for the Player entity (no rig scan needed), the array root
        // anchors the box, and a nearby heap rig no longer duplicates the actor.
        {
            auto fd = std::make_unique<MapDriver>();
            auto *fm = fd.get();
            put_camera(*fm, base);
            const Address list = 0x1BAD9008000ULL;
            std::vector<std::uint8_t> arr(player_array::stride * player_array::slots, 0);
            auto slotp = [&](std::uint32_t i) { return arr.data() + std::size_t(i) * player_array::stride; };
            const float lp[4] = {-151.5f, -41.25f, 7.25f, 1.0f};
            std::memcpy(slotp(3) + player_array::off_plain, lp, 16); // local slot -> excluded
            const std::uint64_t key = 0x1122334455667788ULL;
            const float ep[4] = {12.f, 13.f, 0.f, 1.f}; // array player in slot 5
            std::uint64_t q[2];
            std::memcpy(q, ep, 16);
            q[0] ^= key;
            q[1] ^= key;
            std::memcpy(slotp(5) + player_array::off_enc, q, 16);
            const std::uint32_t krva = 0x20000;
            std::memcpy(slotp(5) + player_array::off_key_rva, &krva, 4);
            // inline skeleton component for the slot-5 player: root = its position, 81-bone layout
            const Address comp_addr = 0x1BADB000000ULL;
            std::vector<std::uint8_t> comp(0x1000, 0);
            const float rq[4] = {0, 0, 0, 1};
            const std::uint32_t cnt = 81;
            std::memcpy(comp.data() + 0xB0, rq, 16);
            std::memcpy(comp.data() + 0xC0, ep, 12);
            std::memcpy(comp.data() + 0x140, &cnt, 4);
            for (int i = 0; i < 81; ++i) {
                std::memcpy(comp.data() + 0x180 + i * 0x20, rq, 16);
                const float p4[4] = {i * 0.001f, i * 0.002f, bone_z(i, 81), 1.f};
                std::memcpy(comp.data() + 0x180 + i * 0x20 + 16, p4, 16);
            }
            fm->blocks[comp_addr] = comp;
            const std::uint64_t cp = comp_addr;
            std::memcpy(slotp(5) + 0x150, &cp, 8); // pointer field to the skeleton component
            fm->blocks[list] = arr;
            auto put_at = [&](Address addr, const void *src, std::size_t n) {
                const Address page = addr & ~0xFFFULL;
                if (!fm->blocks.count(page)) fm->blocks[page] = std::vector<std::uint8_t>(0x1000, 0);
                std::memcpy(fm->blocks[page].data() + (addr - page), src, n);
            };
            const std::uint64_t lv = list;
            put_at(base + player_array::rva_player_list, &lv, 8);
            const float lpos[4] = {-125.4f, -24.4f, 0.0017f, 1.0f};
            put_at(base + player_array::rva_local_pos, lpos, 16);
            Backend fbk(std::move(fd));
            skeleton::FeedState fs;
            fs.arr.keys[krva] = key;
            Snapshot fsnap;
            std::string fstatus;
            skeleton::feed_step(fsnap, fbk, fs, base, fstatus, 8); // no rig yet: component probe finds the inline component
            if (fsnap.entities.size() != 1) std::cerr << "arr-only entities=" << fsnap.entities.size() << " " << fstatus << "\n";
            CHECK(fs.probe.skel_ptr_off == 0x150 && fs.probe.skel_layout == 1 && fs.probe.confirm >= 1);
            CHECK(fstatus.find("skelptr=0x150:1") != std::string::npos);
            CHECK(fsnap.entities.size() == 1 && fs.comp_ok.size() == 2 && fs.comp_ok[1] == 1);
            CHECK(fsnap.entities[0].id == 0x504C0005ULL && fsnap.entities[0].kind == EntityKind::Player &&
                  fsnap.entities[0].bones.size() == 14 && fsnap.entities[0].label == "player" && fsnap.entities[0].rig_bones == 81);
            CHECK(near(fsnap.entities[0].feet.x, 12.0, 1e-3) && near(fsnap.entities[0].head.z, 1.66, 1e-3));
            CHECK(near(fsnap.entities[0].bones[0].z, 0.97, 1e-3)); // pelvis joint from the component bones (not synthetic)
            CHECK(fstatus.find("arr=1") != std::string::npos);
            // a skeleton rig 0.5 m away (pose-buffer offset): merged -> array position wins for box + joints
            fs.skip[0] = 0; // the first tick missed chunk 0 (not mapped yet) and parked it: un-park for the test
            fs.cold_cursor = 0;
            skeleton::build_queue(fs, {});
            put_instance(*fm, skeleton::actor_range_start, 0x2000, 81, {12.5f, 13.0f, 0.0f}, {0, 0, 0, 1});
            skeleton::feed_step(fsnap, fbk, fs, base, fstatus, 8);
            if (fs.tracked.size() != 1 || fsnap.entities.size() != 1)
                std::cerr << "merge: tracked=" << fs.tracked.size() << " entities=" << fsnap.entities.size() << " " << fstatus << "\n";
            CHECK(fs.tracked.size() == 1 && fsnap.entities.size() == 1);
            CHECK(fsnap.entities[0].bones.size() == 14 && near(fsnap.entities[0].feet.x, 12.0, 1e-3));
            CHECK(near(fsnap.entities[0].bones[0].x, 12.0 + 6 * 0.001, 1e-3)); // pelvis joint (bone 6) shifted with the root
            CHECK(fsnap.entities[0].head.z - fsnap.entities[0].feet.z > 1.5);
            const auto merged_id = fsnap.entities[0].id;
            // rig chunk gone: the tracked entity (expire window) still covers the array player, no duplicate
            fm->blocks.erase(skeleton::actor_range_start);
            skeleton::feed_step(fsnap, fbk, fs, base, fstatus, 8);
            CHECK(fsnap.entities.size() == 1 && fsnap.entities[0].id == merged_id);
        }
        // --- the array-entry pointer may target a larger parent object that holds a pose
        // descriptor at an inner offset (Tiger component with a nested pose descriptor): the
        // probe scans the 0x1000 target window 8-byte aligned and records skelptr=<off>+<inner>.
        {
            auto pd = std::make_unique<MapDriver>();
            auto *pm2 = pd.get();
            put_camera(*pm2, base);
            const Address list = 0x1BAD900C000ULL;
            std::vector<std::uint8_t> arr(player_array::stride * player_array::slots, 0);
            auto slotp = [&](std::uint32_t i) { return arr.data() + std::size_t(i) * player_array::stride; };
            const float lp[4] = {-151.5f, -41.25f, 7.25f, 1.0f};
            std::memcpy(slotp(3) + player_array::off_plain, lp, 16);
            const std::uint64_t key = 0x1122334455667788ULL;
            const float ep[4] = {20.f, 21.f, 0.f, 1.f}; // array player in slot 6
            std::uint64_t q[2];
            std::memcpy(q, ep, 16);
            q[0] ^= key;
            q[1] ^= key;
            std::memcpy(slotp(6) + player_array::off_enc, q, 16);
            const std::uint32_t krva = 0x20000;
            std::memcpy(slotp(6) + player_array::off_key_rva, &krva, 4);
            // parent block: pose descriptor (instance layout, count int64 +0x18, bone ptr +0x28,
            // quat +0x30, pos +0x40) at inner offset 0x40; bone records in a separate block
            const Address parent = 0x1BADC000000ULL, bones_blk = 0x1BADC010000ULL;
            std::vector<std::uint8_t> pblk(0x1000, 0);
            const std::size_t inner = 0x40;
            const std::int64_t cnt64 = 81;
            const float rq[4] = {0, 0, 0, 1};
            std::memcpy(pblk.data() + inner + 0x18, &cnt64, 8);
            std::memcpy(pblk.data() + inner + 0x28, &bones_blk, 8);
            std::memcpy(pblk.data() + inner + 0x30, rq, 16);
            std::memcpy(pblk.data() + inner + 0x40, ep, 16);
            pm2->blocks[parent] = pblk;
            std::vector<std::uint8_t> bblk(81 * 0x20, 0);
            for (int i = 0; i < 81; ++i) {
                std::memcpy(bblk.data() + i * 0x20, rq, 16);
                const float p4[4] = {i * 0.001f, i * 0.002f, bone_z(i, 81), 1.f};
                std::memcpy(bblk.data() + i * 0x20 + 16, p4, 16);
            }
            pm2->blocks[bones_blk] = bblk;
            const std::uint64_t pp = parent;
            std::memcpy(slotp(6) + 0x158, &pp, 8);
            pm2->blocks[list] = arr;
            auto put_at = [&](Address addr, const void *src, std::size_t n) {
                const Address page = addr & ~0xFFFULL;
                if (!pm2->blocks.count(page)) pm2->blocks[page] = std::vector<std::uint8_t>(0x1000, 0);
                std::memcpy(pm2->blocks[page].data() + (addr - page), src, n);
            };
            const std::uint64_t lv = list;
            put_at(base + player_array::rva_player_list, &lv, 8);
            const float lpos[4] = {-125.4f, -24.4f, 0.0017f, 1.0f};
            put_at(base + player_array::rva_local_pos, lpos, 16);
            Backend pfbk(std::move(pd));
            skeleton::FeedState pfs;
            pfs.arr.keys[krva] = key;
            Snapshot psnap;
            std::string pstatus;
            skeleton::feed_step(psnap, pfbk, pfs, base, pstatus, 8);
            if (psnap.entities.size() != 1) std::cerr << "nested comp entities=" << psnap.entities.size() << " " << pstatus << "\n";
            CHECK(pfs.probe.skel_ptr_off == 0x158 && pfs.probe.inner_off == 0x40 && pfs.probe.skel_layout == 0);
            CHECK(pstatus.find("skelptr=0x158+0x40:0") != std::string::npos);
            CHECK(psnap.entities.size() == 1 && psnap.entities[0].bones.size() == 14 && psnap.entities[0].rig_bones == 81);
            CHECK(near(psnap.entities[0].bones[0].z, 0.97, 1e-3) && near(psnap.entities[0].feet.x, 20.0, 1e-3));
        }
        // --- auto window hunt: when a full sweep finds no rigs while a player-array actor exists,
        // the feed hunts the heap arena and relocates the sweep window to the first chunk holding
        // a humanoid 0x50 pose descriptor (the skeleton heap moves with every game session).
        {
            auto hd = std::make_unique<MapDriver>();
            auto *hm = hd.get();
            put_camera(*hm, base);
            const Address list = 0x1BAD9100000ULL;
            std::vector<std::uint8_t> arr(player_array::stride * player_array::slots, 0);
            auto slotp = [&](std::uint32_t i) { return arr.data() + std::size_t(i) * player_array::stride; };
            const float lp[4] = {-151.5f, -41.25f, 7.25f, 1.0f};
            std::memcpy(slotp(3) + player_array::off_plain, lp, 16);
            const std::uint64_t key = 0x1122334455667788ULL;
            const float ep[4] = {-150.5f, -40.5f, 0.0f, 1.f};
            std::uint64_t q[2];
            std::memcpy(q, ep, 16);
            q[0] ^= key;
            q[1] ^= key;
            std::memcpy(slotp(5) + player_array::off_enc, q, 16);
            const std::uint32_t krva = 0x20000;
            std::memcpy(slotp(5) + player_array::off_key_rva, &krva, 4);
            hm->blocks[list] = arr;
            auto put_at = [&](Address addr, const void *src, std::size_t n) {
                const Address page = addr & ~0xFFFULL;
                if (!hm->blocks.count(page)) hm->blocks[page] = std::vector<std::uint8_t>(0x1000, 0);
                std::memcpy(hm->blocks[page].data() + (addr - page), src, n);
            };
            const std::uint64_t lv = list;
            put_at(base + player_array::rva_player_list, &lv, 8);
            put_at(base + player_array::rva_local_pos, lp, 16);
            // the stale window (default actor_range_start) is empty; the rig sits 3 chunks into
            // the hunt range instead.
            const Address hchunk = skeleton::hunt_range_start + 2 * skeleton::chunk_bytes; // within one tick's hunt budget
            put_instance(*hm, hchunk, 0x2000, 81, {-150.5f, -40.5f, 0.0f}, {0, 0, 0, 1});
            Backend hb(std::move(hd));
            skeleton::FeedState hs;
            hs.arr.keys[krva] = key;
            Snapshot hsnap;
            std::string hstatus;
            skeleton::feed_step(hsnap, hb, hs, base, hstatus, 8); // dry sweep -> hunt -> relocate
            CHECK(hs.hunt_cursor == 0 && hs.auto_window == 1);
            CHECK(hs.window_start == hchunk && hs.sweep == 0);
            CHECK(hstatus.find("autowin=1") != std::string::npos);
            for (int i = 0; i < 12 && hs.tracked.empty(); ++i) skeleton::feed_step(hsnap, hb, hs, base, hstatus, 8);
            CHECK(!hs.tracked.empty() && hs.tracked[0].entity.rig_bones == 81 && hs.tracked[0].entity.bones.size() == 14);
        }
        // --- feed stage budget fairness: with a tiny stage budget the optional stages (AI, loot,
        // components) defer at most 2 ticks in a row, then run forced (never starved).
        {
            auto fdriver = std::make_unique<MapDriver>();
            put_camera(*fdriver, base);
            Backend fb(std::move(fdriver));
            skeleton::FeedState bs; Snapshot bsnap; std::string bstatus;
            skeleton::feed_step(bsnap, fb, bs, base, bstatus, 8, 1e-9);
            const int d1 = bs.budget_deferred;
            skeleton::feed_step(bsnap, fb, bs, base, bstatus, 8, 1e-9);
            CHECK(bs.budget_deferred >= 1); // still deferred (2nd consecutive)
            skeleton::feed_step(bsnap, fb, bs, base, bstatus, 8, 1e-9);
            CHECK(d1 >= 1 && d1 <= 3 && bs.budget_deferred == 0); // forced run after 2 deferrals
            CHECK(bstatus.find("deferred=0") != std::string::npos && bstatus.find("stg=") != std::string::npos);
        }
        std::cout << "PASS: skeleton instance parse (f32 world pos), quat world transform, per-rig-kind 14-joint tables (81/88/103 base, 85 +2, 96 +4), collapsed 2.2 m rigs, hot-chunk feed cycle, retry, dedupe/rig filters, camera skip, player array decrypt, feed merge, component probe (inline, pointer, nested)\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}

