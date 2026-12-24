#pragma once
#include "baseline/core/memory.hpp"
#include "baseline/core/snapshot.hpp"
#include "baseline/games/skeleton_scan.hpp"
#include "baseline/games/direct_skeleton.hpp"
#include "baseline/games/ai_entities.hpp"
#include "baseline/games/item_entities.hpp"
#include "baseline/games/player_array.hpp"
#include "baseline/games/tiger_layout.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

// Acquisition-side helpers that turn the live Marathon 249798 camera chain and
// skeleton instances into Snapshot entities. Everything here is read-only and
// runs on the acquisition worker, never on the render thread.
namespace baseline::skeleton {

inline int dbg_calls = 0, dbg_reads_ok = 0, dbg_reads_fail = 0, dbg_hits = 0, dbg_cam_fail = 0;

// Camera chain root 0x36AE5358 -> +0x10 -> +0x8, position floats at +0xBE0.
// The root slot is transient with fresh (NOCACHE) reads: it alternates between zero and a
// valid heap pointer, so retry the chain instead of dropping the tick. A hop is accepted only
// when the contiguous view/projection block (view +0x10, projection +0x50) has the known
// Marathon perspective signature, the same check scripts/marathon-249798-skeleton.py uses.
inline std::optional<baseline::Vec3> read_camera_point(Backend &backend, Address base, std::uint64_t root_rva,
                                                       int attempts = 24, int sleep_ms = 4) {
    auto read = [&](Address address, std::uint32_t size, Read &out) {
        std::vector<Read> r;
        r.emplace_back(address, size);
        try { backend.read_many(r, Phase::Diagnostics); } catch (...) { return false; }
        if (!r[0].ok()) return false;
        out = std::move(r[0]);
        return true;
    };
    for (int attempt = 0; attempt < attempts; ++attempt) {
        if (attempt) std::this_thread::sleep_for(std::chrono::milliseconds(sleep_ms));
        Read r(0, 8);
        std::uint64_t v = 0, a = 0, b = 0;
        if (!read(base + root_rva, 8, r)) continue;
        if ((v = r.value<std::uint64_t>()) < 0x10000) continue;
        if (!read(v + 0x10, 8, r)) continue;
        if ((a = r.value<std::uint64_t>()) < 0x10000) continue;
        if (!read(a + 0x8, 8, r)) continue;
        if ((b = r.value<std::uint64_t>()) < 0x10000) continue;
        if (!read(b + 0x10, 0x80, r)) continue;
        float m[32];
        std::memcpy(m, r.data.data(), 128);
        // projection[0] (focal X) 0.4..1.0, projection[5] (focal Y) 1.0..1.8, projection[10] ~ -1.
        if (!(m[16] > 0.4f && m[16] < 1.0f) || !(m[21] > 1.0f && m[21] < 1.8f) || std::abs(m[26] + 1.0f) > 0.05f)
            continue;
        if (!read(b + 0xBE0, 12, r)) continue;
        float f[3];
        std::memcpy(f, r.data.data(), 12);
        if (!std::isfinite(f[0]) || !std::isfinite(f[1]) || !std::isfinite(f[2]) ||
            std::abs(f[0]) >= 2000 || std::abs(f[1]) >= 2000 || std::abs(f[2]) >= 2000)
            continue;
        return baseline::Vec3{f[0], f[1], f[2]};
    }
    return std::nullopt;
}

inline constexpr std::uint64_t camera_root_rva = 0x36AE5358ULL;

// Camera eye position recovered from Snapshot::view_projection (M = transpose(view * projection)):
// row0 = p00 * (R, -eye.R), row1 = p11 * (U, -eye.U), row3 = (F, -eye.F); eye = (eye.R)R + (eye.U)U + (eye.F)F.
// Lets the local-player filter use the adapter's fresh matrix without extra memory reads.
inline bool camera_eye_from_vp(const baseline::Matrix &m, baseline::Vec3 &eye) {
    const auto &v = m.m;
    const double p00 = std::sqrt(double(v[0]) * v[0] + double(v[1]) * v[1] + double(v[2]) * v[2]);
    const double p11 = std::sqrt(double(v[4]) * v[4] + double(v[5]) * v[5] + double(v[6]) * v[6]);
    if (!(p00 > 0.05) || !(p11 > 0.05) || !std::isfinite(p00) || !std::isfinite(p11)) return false;
    const double er = -double(v[3]) / p00, eu = -double(v[7]) / p11, ef = -double(v[15]);
    eye = {er * v[0] / p00 + eu * v[4] / p11 + ef * v[12],
           er * v[1] / p00 + eu * v[5] / p11 + ef * v[13],
           er * v[2] / p00 + eu * v[6] / p11 + ef * v[14]};
    return std::isfinite(eye.x) && std::isfinite(eye.y) && std::isfinite(eye.z) && std::abs(eye.x) < 5000 &&
           std::abs(eye.y) < 5000 && std::abs(eye.z) < 5000;
}
// Live heap window that holds the skeleton (0x50 pose descriptor) instances.
// The window is a per-session heap allocation: the 2026-12-18 session (PID 21520) held the
// descriptors in 0x1BAD3800000..0x1BAD7F00000, while the 2026-12-19 session (PID 31080, build
// 249798.26.12.10.2300.gol_retail.rc) held them in 0x1B9DB400000..0x1B9DFB00000.  Re-locate it
// after a game update / relaunch with scripts/marathon_offsets.py --scan-window (it reports the
// exact C++ constants to paste here); see docs/MARATHON-OFFSETS.md.
// Swept in 1 MiB chunks; the first sweep visits all 71 chunks, later sweeps visit the chunks
// that recently produced rigs plus a small round-robin slice of the rest.
inline constexpr std::uint64_t actor_range_start = 0x1B9DB400000ULL; // session 2026-12-19 (PID 31080); stale windows are auto-hunted
inline constexpr std::uint32_t actor_range_size = 0x4700000u; // 71 MiB
inline constexpr std::uint32_t chunk_bytes = 0x100000u;
inline constexpr std::size_t actor_chunks = actor_range_size / chunk_bytes;
// Auto window hunt: the 0x50 pose-descriptor arena is a per-session heap allocation.  When the
// configured window is stale (full sweep found no rigs while player-array actors exist) the feed
// scans this heap-arena range (covers every observed window: 0x1BAD38.. old, 0x1B9DB4.. new), a few
// 1 MiB chunks per tick, for a humanoid pose descriptor; the first hit becomes the new window.
inline constexpr std::uint64_t hunt_range_start = 0x1B9C0000000ULL;
inline constexpr std::uint64_t hunt_range_end = 0x1BB40000000ULL;
inline constexpr int hunt_chunks_per_tick = 3;

// Player rigs seen in snap9/live: 81 / 85 / 88 / 96 / 103 bones; 10..59 bone instances are props/weapons.
inline bool humanoid_count(std::int64_t n) { return n >= 75 && n <= 160; }
// Local height of the rig's highest bone: standing 1.66 m rigs are ~1.48-1.71 m; rigs in a
// collapsed/downed pose keep a raised head bone and reach ~2.2-2.3 m (snap9 85/88/96 samples at
// zmax 2.23..2.30). Returns zmax, or -1 on non-finite data.
inline float humanoid_zmax(const std::uint8_t *bones, std::int64_t count) {
    float zmin = 1e9f, zmax = -1e9f;
    for (std::int64_t i = 0; i < count; ++i) {
        float p[3];
        std::memcpy(p, bones + std::size_t(i) * 32 + 16, 12);
        if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return -1.f;
        zmin = std::min(zmin, p[2]);
        zmax = std::max(zmax, p[2]);
    }
    return (zmin > -0.2f && zmin < 0.2f) ? zmax : -1.f;
}
inline bool humanoid_rig(const std::uint8_t *bones, std::int64_t count) {
    const float zmax = humanoid_zmax(bones, count);
    return zmax > 1.4f && zmax < 2.45f;
}
// The ESP box is anchored to the rig root and a fixed standing height (root z + 1.66; collapsed /
// 2.2 m rigs use 2.27) rather than to animated joints: the hand joints wobble between the game's
// pose copies (r_hand local z 0.48 vs 1.22 live) and made the box change size every few frames.
inline constexpr double rig_height = 1.66;
inline constexpr double big_rig_height = 2.27;
inline double entity_height(const std::uint8_t *bones, std::int64_t count) {
    return humanoid_zmax(bones, count) > 1.9f ? big_rig_height : rig_height;
}
// The game rewrites the bone arrays every frame; a read taken mid-update (live probe) shows
// zeroed or swapped joints (e.g. head z 0, pelvis z 1.5, knees at 0) which would collapse the
// skeleton and make its box jump size. Accept only a plausible humanoid pose using the
// per-rig-kind joint table (85/96-bone rigs shift the foot/hand indices):
//  - standing: pelvis, chest, neck and head at their body heights (generous for crouch/running);
//  - collapsed/downed: torso joints on the ground (pelvis/chest/neck 0.05..0.65) with the head
//    bone raised (1.0..2.0), as seen in snap9/live for lying rigs that used to be dropped;
//  - knees and feet loose but non-zero (rejects zeroed joints).
inline bool humanoid_pose_ok(const std::uint8_t *bones, std::int64_t count) {
    const auto map = joint_bone_index_for(count);
    auto z = [&](std::size_t j) {
        const int b = map[j];
        if (b < 0 || b >= count) return 0.f;
        float v = 0.f;
        std::memcpy(&v, bones + std::size_t(b) * 32 + 16 + 8, 4);
        return v;
    };
    auto in = [](float v, float lo, float hi) { return v >= lo && v <= hi; };
    const float pelvis = z(0), chest = z(1), neck = z(2), head = z(3);
    // Knees and feet swing while running / lying, so these bounds are loose; they still reject the zeroed joints.
    if (!in(z(10), 0.02f, 1.00f) || !in(z(12), 0.02f, 1.00f)) return false; // knees
    if (!in(z(11), -0.25f, 0.75f) || !in(z(13), -0.25f, 0.75f)) return false; // feet
    if (in(pelvis, 0.40f, 1.15f) && in(chest, 0.65f, 1.45f) && in(neck, 0.85f, 1.60f) && in(head, 0.95f, 1.85f))
        return true; // standing
    if (in(pelvis, 0.05f, 0.60f) && in(chest, 0.05f, 0.65f) && in(neck, 0.05f, 0.65f) && in(head, 1.00f, 2.00f))
        return true; // collapsed / downed
    return false;
}
// Model-space copies of the local rig sit at the world origin (root ~ (0, 0, -1.66)); they are
// not actors in the world, so they are not drawn.
inline bool is_model_space(const Vec3 &wp) {
    return std::abs(wp.x) < 4.0 && std::abs(wp.y) < 4.0 && wp.z > -3.0 && wp.z < 1.0;
}

// Category evidence: the local player's own rig (snap9 + live) is the 81-bone humanoid, and the
// standard player model is the 81-bone layout; the other rig kinds (85 / 88 / 96 / 103 bones,
// different extra-bone layout) are the AI / non-player characters. Kept in one helper so the
// rule can be flipped if in-game observation disagrees.
inline bool is_player_rig(std::int64_t count) { return count == 81; }
inline EntityKind rig_kind(std::int64_t count) { return is_player_rig(count) ? EntityKind::Player : EntityKind::AI; }

inline Entity make_entity(const std::array<Vec3, 14> &j, const Vec3 &root, std::uint64_t id,
                          double height = rig_height, EntityKind kind = EntityKind::Player, std::int64_t rig_bones = 0) {
    Entity e;
    e.id = id;
    e.kind = kind;
    e.rig_bones = static_cast<std::uint16_t>(rig_bones);
    e.label = kind == EntityKind::AI ? "ai" : "player";
    e.health = 100;
    e.bones.reserve(14);
    for (std::size_t i = 0; i < 14; ++i)
        e.bones.push_back(baseline::Vec3{j[i].x, j[i].y, j[i].z});
    e.feet = baseline::Vec3{root.x, root.y, root.z};
    e.head = baseline::Vec3{root.x, root.y, root.z + height};
    return e;
}

struct Found {
    Entity entity;
    Vec3 pos{};                  // latest raw world root position of the instance (tracking key)
    std::uint64_t last_seen = 0; // tick at which the rig was last read
    Vec3 disp{};                 // smoothed world root position used for the published entity
    std::size_t chunk = static_cast<std::size_t>(-1); // chunk the last accepted pose came from
    int arr_slot = -1;           // PlayerArray slot this track was last glued to (even when stale)
};

// The game's skeleton instances rotate through heap pool slots: a run of ticks can show a copy in
// one chunk, then the next chunk, then none for a moment (live probe: chunk 14 on 9 ticks / off,
// chunk 29 on 4 of 12 ticks). Entities are therefore tracked by position: a rig found in any
// scanned chunk updates its entity and keeps it alive; an entity not seen for expire_ticks is
// dropped. Hot chunks are only a scan-order hint.
struct FeedState {
    std::vector<int> score; // per chunk: 3 when the last cycle found rigs there, decays to 0 (cold)
    std::vector<int> found; // per chunk: rigs accepted in the cycle in progress
    std::vector<std::uint8_t> attempts; // failed reads of the chunk in the cycle in progress
    std::vector<std::uint8_t> read_ok;  // chunk was read successfully in the cycle in progress
    std::vector<int> skip;              // per chunk: cycles to skip after repeated/ cold failures
    std::vector<int> fail_count;        // per chunk: consecutive failed reads
    std::vector<int> strikes;           // per chunk: consecutive slow failures (exponential backoff)
    std::vector<std::size_t> queue;     // hot chunks first, then cold chunks of this cycle
    std::size_t queue_pos = 0, hot_end = 0;
    std::size_t cold_cursor = 0;
    int sweep = 0, cam_fail_events = 0, ticks_since_cam = 0;
    bool cam_ok = false;
    bool have_cam = false;
    baseline::Vec3 cam{}; // last camera position (the local player's rig root is at cam.x, cam.y, cam.z - 1.5)
    std::uint64_t tick = 0, next_id = 0;
    std::uint64_t window_start = actor_range_start; // live pose-descriptor heap window (auto-relocated)
    std::uint64_t hunt_cursor = 0; // next 1 MiB chunk address to test in the auto hunt; 0 = idle
    std::uint64_t hunt_resume = hunt_range_start; // where the next hunt resumes after a failed relocation
    int auto_window = 0;           // window relocations performed by the auto hunt
    int expire_ticks = 60;          // drop an entity not seen for this many ticks (bridges the cold rotation)
    int local_skipped = 0;          // candidates skipped as the local player's own rig
    int model_skipped = 0;          // candidates skipped as model-space copies at the origin
    int pose_rejected = 0;          // bone arrays rejected as torn / implausible poses
    std::vector<Found> tracked;     // skeletons seen recently (what the snapshot shows)
    std::vector<Found> published;   // tracked entries still within expire_ticks (= snapshot entities)
    player_array::State arr;        // fast player array (exact actor positions, 32 slots, 1 read/tick)
    item::State loot;               // loot / container master-pool reader (master table 0x34600F20)
    std::vector<std::uint8_t> arr_used; // per-tick: array players already represented by a tracked rig
    double feed_ms = 0;                 // duration of the last feed_step (timing breakdown in the debug file)
    double stage_ms[5]{};               // last tick per-stage cost (ms): direct, names, ai, loot, components
    int budget_deferred = 3;            // optional stages deferred in the last tick (budget)
    int optional_streak[3]{};           // consecutive budget defers per optional stage (ai, loot, components)
    // Tiger / Destiny 2 style component probe: a pointer to the character's skeleton component
    // inside the 0x370 array entry (followed once, then used every tick for direct bone reads).
    struct ComponentProbe {
        int skel_ptr_off = -1; // field offset in the array entry holding a pointer to the skeleton block
        int skel_layout = -1;  // 0 = instance block (count +0x18 / ptr +0x28), 1 = inline component (D2 style)
        int inner_off = 0;     // byte offset of the skeleton block inside the pointer target (nested parent)
        int confirm = 0;       // consecutive matching probes
        int hp_off = -1;       // plaintext health candidate in the array entry (float 1..150 shared by entries)
        float hp_val = 0;
        int probes = 0;
        int ptr_fields = 0;
    } probe;
    std::vector<std::array<Vec3, 14>> comp_joints; // per array slot: joints from the skeleton component
    std::vector<double> comp_height;
    std::vector<std::uint16_t> comp_count;
    std::vector<std::uint8_t> comp_ok;
    // Direct chain (PlayerArray +0x90 handle -> SObject -> skeleton component -> local bones):
    // fresh, per-actor skeleton reads every tick; replaces the heap sweep while it is healthy.
    direct::State direct;
    ai::State ai;
    FeedState();
    std::size_t hot_chunks() const {
        return static_cast<std::size_t>(std::count_if(score.begin(), score.end(), [](int v) { return v > 0; }));
    }
};

// Cold chunks (no recent rigs) kept rotated per cycle in addition to the hot chunks.
inline constexpr int cold_chunks_per_queue = 4;
// At most this many cold-chunk read attempts per tick (after the discovery tick): the cold chunks
// are uncommitted half the time and each slow timeout costs 0.2-0.5 s; one attempt per tick keeps
// the tick cost flat while the rotation still walks the window (unread cold chunks carry over).
inline constexpr int cold_attempts_per_tick = 4;
// Pose-buffer copies jitter (world roots of copies 0.3-1 m apart; hand bones 0.48 vs 1.22 m): the
// published entity position is smoothed toward the freshly matched copy, and a track prefers the
// copy from the chunk it was last read in (pose continuity) over another chunk's copy.
inline constexpr double track_pos_smoothing = 0.8;
// Joint smoothing: the pose-buffer copies of the same actor differ (hand bone local z 0.48 vs
// 1.22 m, root quat differs) and the game rewrites them every frame, so switching copies made
// the skeleton jump/size-change every tick.  Blend the accepted pose toward the previous one.
inline constexpr double joint_smoothing = 0.75;
// Track matching: a candidate within this distance of an unclaimed track (nearest first) is the
// same actor (running players move well beyond the old 0.35 m key -> the old key spawned a new
// track every step and left a trail of stale boxes). Additional candidates within the copy radius
// of a track refreshed this tick are pose-buffer copies of it.
inline constexpr double track_match_radius = 3.0;
inline constexpr double track_copy_radius = 1.0;
// The camera chain is read every tick: its position excludes the local player's own rig from the
// ESP. (Kept as a constant so tests can tick the feed.)
inline constexpr int camera_check_every_ticks = 1;
// Near tolerance (metres) for "same actor" when matching a candidate to a tracked entity.
inline constexpr double track_tolerance = 0.35;
// A chunk whose read failed is skipped for this many cycles: uncommitted chunks time out for up
// to ~0.5 s per read on the DMA (live probe: chunks 0, 61..67, 70), which is what stalled ticks.
// Cold chunks back off exponentially from this value (100..1600 cycles) while they keep timing
// out, and reset once a read succeeds.
inline constexpr int cold_skip_base_cycles = 100;
inline constexpr int bad_chunk_skip_sweeps = 100;
// A failed read faster than this is treated as a cheap miss (retried later in the cycle); slower
// ones are timeouts and the chunk is marked bad.
inline constexpr double fast_fail_ms = 40.0;

inline void build_queue(FeedState &st, std::vector<std::size_t> carry);

inline FeedState::FeedState()
    : score(actor_chunks, 0), found(actor_chunks, 0), attempts(actor_chunks, 0), read_ok(actor_chunks, 0),
      skip(actor_chunks, 0), fail_count(actor_chunks, 0), strikes(actor_chunks, 0) {
    build_queue(*this, {});
}

// Queue = hot chunks (visited every cycle, published as soon as they are all read) followed by
// cold chunks carried over from the previous queue plus fresh ones from the rotation cursor.
inline void build_queue(FeedState &st, std::vector<std::size_t> carry) {
    st.queue.clear();
    st.queue_pos = 0;
    std::fill(st.found.begin(), st.found.end(), 0);
    std::fill(st.attempts.begin(), st.attempts.end(), 0);
    std::fill(st.read_ok.begin(), st.read_ok.end(), std::uint8_t{0});
    auto queued = [&](std::size_t c) {
        return std::find(st.queue.begin(), st.queue.end(), c) != st.queue.end();
    };
    if (st.sweep == 0) {
        // Discovery pass: every chunk, budget-limited per tick; hot chunks are learnt as found.
        for (std::size_t i = 0; i < actor_chunks; ++i) st.queue.push_back(i);
        st.hot_end = 0;
        return;
    }
    for (std::size_t i = 0; i < actor_chunks; ++i)
        if (st.score[i] > 0 && st.skip[i] == 0) st.queue.push_back(i);
    st.hot_end = st.queue.size();
    for (const std::size_t c : carry)
        if (st.score[c] == 0 && st.skip[c] == 0 && !queued(c)) st.queue.push_back(c);
    for (int guard = 0, cold = static_cast<int>(st.queue.size() - st.hot_end);
         cold < cold_chunks_per_queue && guard < static_cast<int>(actor_chunks); ++guard) {
        const std::size_t c = st.cold_cursor++ % actor_chunks;
        if (st.score[c] == 0 && st.skip[c] == 0 && !queued(c)) {
            st.queue.push_back(c);
            ++cold;
        }
    }
}

inline double sq_dist(const Vec3 &a, const Vec3 &b) {
    const double dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

// Index of the tracked entity nearest to this world position within `tol`, or -1.
inline int find_tracked(const std::vector<Found> &list, const Vec3 &p, double tol = track_tolerance) {
    int best = -1;
    double best_d2 = tol * tol;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const double d2 = sq_dist(list[i].pos, p);
        if (d2 <= best_d2) {
            best_d2 = d2;
            best = static_cast<int>(i);
        }
    }
    return best;
}

// Index of a track already refreshed this tick within the copy radius of p (another pose-buffer
// copy of a rig seen this tick), or -1.
inline int refreshed_copy_near(const std::vector<Found> &tracked, const Vec3 &p, std::uint64_t tick) {
    const double r2 = track_copy_radius * track_copy_radius;
    for (std::size_t i = 0; i < tracked.size(); ++i)
        if (tracked[i].last_seen == tick && sq_dist(tracked[i].pos, p) <= r2) return static_cast<int>(i);
    return -1;
}
// Synthetic 14-joint mannequin (bone_parents order) for a player-array actor whose skeleton rig
// has not been read yet: gives the box + aim bones; replaced by the real bones once a rig matches.
inline std::array<Vec3, 14> synthetic_joints(const Vec3 &root, double height = rig_height) {
    const double s = height / 1.66;
    auto p = [&](double x, double z) { return Vec3{root.x + x * s, root.y, root.z + z * s}; };
    return {p(0, 0.97),  p(0, 1.17),  p(0, 1.44),  p(0, 1.66),   // pelvis, chest, neck, head
            p(-0.17, 1.42), p(-0.30, 1.18), p(-0.30, 0.95),       // left shoulder, elbow, hand
            p(0.17, 1.42),  p(0.30, 1.18),  p(0.30, 0.95),        // right shoulder, elbow, hand
            p(-0.10, 0.48), p(-0.10, 0.03), p(0.10, 0.48), p(0.10, 0.03)}; // knees, feet
}

// Published entity for a matched pose: joints and box anchored to the smoothed root (disp) instead
// of the raw copy root, so switching between copies does not make the box jump.
inline Entity smoothed_entity(const std::array<Vec3, 14> &j, const Vec3 &raw, const Vec3 &disp, std::uint64_t id,
                              double height, EntityKind kind, std::int64_t rig_bones) {
    const double ox = disp.x - raw.x, oy = disp.y - raw.y, oz = disp.z - raw.z;
    std::array<Vec3, 14> shifted{};
    for (std::size_t i = 0; i < 14; ++i) shifted[i] = {j[i].x + ox, j[i].y + oy, j[i].z + oz};
    return make_entity(shifted, disp, id, height, kind, rig_bones);
}

// The local player's rig root sits at the camera ground point (cam.x, cam.y, cam.z - 1.5).
inline bool is_local_rig(const Vec3 &wp, const baseline::Vec3 &cam) {
    return std::abs(wp.x - cam.x) < 0.5 && std::abs(wp.y - cam.y) < 0.5 && std::abs(wp.z - (cam.z - 1.5)) < 0.6;
}

inline void publish_tracked(FeedState &st) {
    st.published.clear();
    for (const auto &f : st.tracked)
        if (st.tick <= f.last_seen + static_cast<std::uint64_t>(st.expire_ticks)) st.published.push_back(f);
}

inline void finish_sweep(FeedState &st, std::vector<std::size_t> carry) {
    // A hot chunk only cools down when it was actually read and held no rigs; a chunk that could
    // not be read this cycle keeps its score (and stays hot) so a transient read failure does not
    // make its players disappear.
    bool any_found = false;
    for (std::size_t i = 0; i < actor_chunks; ++i) {
        if (st.found[i] > 0) any_found = true;
        if (st.found[i] > 0) st.score[i] = 3;
        else if (st.read_ok[i]) st.score[i] = std::max(0, st.score[i] - 1);
    }
    ++st.sweep;
    for (auto &s : st.skip)
        if (s > 0) --s;
    build_queue(st, std::move(carry));
    if (any_found) {
        // rigs are being found in the current window: stop any hunt and reset the resume point
        st.hunt_cursor = 0;
        st.hunt_resume = hunt_range_start;
    } else if (st.tracked.empty() && st.hunt_cursor == 0) {
        // Stale window: a full sweep found no rig at all while player-array actors exist -> start
        // the auto window hunt over the heap arena (the window moves with every game session).
        // Resume where the last hunt left off so a bad relocation cannot loop on the same chunk.
        std::size_t nonlocal = 0;
        for (const auto &p : st.arr.players)
            if (!p.local) ++nonlocal;
        if (nonlocal > 0) st.hunt_cursor = st.hunt_resume;
    }
}

inline std::string hex_str(int v) {
    char b[24];
    std::snprintf(b, sizeof b, "0x%x", static_cast<unsigned>(v));
    return b;
}

// Tiger / Destiny 2 architecture probe (read-only): the player-array entry (0x370 bytes) may hold a
// pointer to the character's skeleton component. Follows pointer-like qwords in the occupied
// entries (skipping the known position/key/eye fields), reads 0x200 bytes at each target in one
// batch and tests for a skeleton block in either layout (instance block or D2-style inline
// component). A component is accepted only when its root position is within 3 m of the entry's
// player position. Also looks for a plaintext health/shield candidate: a 4-byte float in 1..150
// that all occupied non-local entries carry at the same offset.
inline void probe_components(Backend &backend, FeedState &st) {
    auto &pr = st.probe;
    const auto &raw = st.arr.raw;
    if (raw.size() != std::size_t(player_array::stride) * player_array::slots) return;
    std::size_t nonlocal = 0;
    for (const auto &p : st.arr.players)
        if (!p.local) ++nonlocal;
    if (nonlocal == 0) return;
    ++pr.probes;
    if (pr.hp_off < 0) {
        for (std::uint32_t off = 0; off + 4 <= player_array::stride; off += 4) {
            if ((off >= 0x100 && off < 0x110) || (off >= 0x2d0 && off < 0x2e0) || (off >= 0x310 && off < 0x320) ||
                (off >= 0x120 && off < 0x128))
                continue;
            int agree = 0;
            float val = 0;
            bool ok = true;
            for (const auto &p : st.arr.players) {
                if (p.local) continue;
                float f = 0;
                std::memcpy(&f, raw.data() + std::size_t(p.index) * player_array::stride + off, 4);
                const bool half_integral = std::isfinite(f) && std::fabs(f * 2.f - std::round(f * 2.f)) < 0.01f;
                if (!half_integral || f < 2.f || f > 150.f) {
                    ok = false;
                    break;
                }
                if (agree == 0) val = f;
                if (std::fabs(f - val) < 1e-3f) ++agree;
            }
            if (ok && agree >= 1) {
                pr.hp_off = static_cast<int>(off);
                pr.hp_val = val;
                break;
            }
        }
    }
    if (pr.skel_ptr_off >= 0) return;
    struct Cand {
        std::uint64_t ptr;
        int off;
        int index;
    };
    std::vector<Cand> cands;
    pr.ptr_fields = 0;
    for (const auto &p : st.arr.players) {
        const std::uint8_t *entry = raw.data() + std::size_t(p.index) * player_array::stride;
        for (std::uint32_t off = 0; off + 8 <= player_array::stride; off += 8) {
            if ((off >= 0x100 && off < 0x110) || (off >= 0x120 && off < 0x128) || (off >= 0x2d0 && off < 0x2e0) ||
                (off >= 0x310 && off < 0x320))
                continue;
            std::uint64_t q = 0;
            std::memcpy(&q, entry + off, 8);
            if (!tiger::ptrish(q)) continue;
            ++pr.ptr_fields;
            if (cands.size() < 32) cands.push_back({q, static_cast<int>(off), p.index});
        }
    }
    if (cands.empty()) return;
    std::vector<Read> rs;
    rs.reserve(cands.size());
    for (const auto &c : cands) rs.emplace_back(c.ptr, 0x1000u);
    try {
        backend.read_many(rs, Phase::Details);
    } catch (...) {
        rs.clear();
    }
    for (std::size_t k = 0; k < cands.size() && k < rs.size(); ++k) {
        if (!rs[k].ok()) continue;
        tiger::RigView v;
        int inner = 0;
        int lay = tiger::detect(rs[k].data.data(), rs[k].data.size(), v);
        if (lay < 0) {
            // The pointer may target a larger parent object that holds the skeleton block at an
            // inner offset (Tiger component with a nested pose descriptor): scan 8-byte aligned.
            for (std::size_t o = 8; o + 0x50 <= rs[k].data.size(); o += 8)
                if (tiger::detect(rs[k].data.data() + o, rs[k].data.size() - o, v) >= 0) {
                    lay = v.layout;
                    inner = static_cast<int>(o);
                    break;
                }
        }
        if (lay < 0) continue;
        float px[3]{};
        bool have = false;
        for (const auto &pl : st.arr.players)
            if (pl.index == cands[k].index && !pl.local) {
                std::memcpy(px, pl.pos, 12);
                have = true;
            }
        if (!have) continue;
        const double dx = v.pos[0] - px[0], dy = v.pos[1] - px[1], dz = v.pos[2] - px[2];
        if (dx * dx + dy * dy + dz * dz > 9.0) continue;
        if (pr.skel_ptr_off != cands[k].off || pr.inner_off != inner) pr.confirm = 0;
        pr.skel_ptr_off = cands[k].off;
        pr.inner_off = inner;
        pr.skel_layout = v.layout;
        ++pr.confirm;
        break;
    }
}

// Read the skeleton component pointed at by `probe.skel_ptr_off` for every non-local array
// player (one header batch + one body batch), validate it (humanoid rig, plausible pose), shift
// the joints onto the exact array root and store them per array slot (comp_ok / comp_joints).
inline void read_components(Backend &backend, FeedState &st) {
    st.comp_ok.assign(st.arr.players.size(), 0);
    if (st.probe.skel_ptr_off < 0 || st.probe.confirm < 1) return;
    const auto &raw = st.arr.raw;
    if (raw.size() != std::size_t(player_array::stride) * player_array::slots) return;
    struct Item {
        std::size_t slot;
        std::uint64_t ptr;
    };
    std::vector<Item> items;
    for (std::size_t i = 0; i < st.arr.players.size(); ++i) {
        const auto &p = st.arr.players[i];
        if (p.local) continue;
        std::uint64_t q = 0;
        std::memcpy(&q, raw.data() + std::size_t(p.index) * player_array::stride + std::size_t(st.probe.skel_ptr_off), 8);
        if (tiger::ptrish(q) && tiger::ptrish(q + static_cast<std::uint64_t>(st.probe.inner_off))) {
            q += static_cast<std::uint64_t>(st.probe.inner_off);
            items.push_back({i, q});
        }
    }
    if (items.empty()) return;
    std::vector<Read> hdr;
    for (const auto &it : items) hdr.emplace_back(it.ptr, 0x200u);
    try {
        backend.read_many(hdr, Phase::Details);
    } catch (...) {
        return;
    }
    struct Body {
        std::size_t slot;
        std::uint64_t ptr;
        std::uint32_t size;
        tiger::RigView v;
        bool inline_layout;
    };
    std::vector<Body> bodies;
    for (std::size_t k = 0; k < items.size() && k < hdr.size(); ++k) {
        if (!hdr[k].ok()) continue;
        tiger::RigView v;
        if (tiger::detect(hdr[k].data.data(), hdr[k].data.size(), v) < 0) continue;
        if (v.layout == 1)
            bodies.push_back({items[k].slot, items[k].ptr, static_cast<std::uint32_t>(tiger::inline_size(v.count)), v, true});
        else if (v.bone_ptr)
            bodies.push_back({items[k].slot, v.bone_ptr, static_cast<std::uint32_t>(v.count * 32), v, false});
    }
    if (bodies.empty()) return;
    std::vector<Read> brs;
    for (const auto &b : bodies) brs.emplace_back(b.ptr, b.size);
    try {
        backend.read_many(brs, Phase::Details);
    } catch (...) {
        return;
    }
    for (std::size_t k = 0; k < bodies.size() && k < brs.size(); ++k) {
        if (!brs[k].ok()) continue;
        const auto &b = bodies[k];
        const std::uint8_t *bones = b.inline_layout ? brs[k].data.data() + tiger::inline_bones_off : brs[k].data.data();
        const std::size_t bones_len = b.inline_layout ? brs[k].data.size() - tiger::inline_bones_off : brs[k].data.size();
        if (!humanoid_rig(bones, b.v.count)) continue;
        if (!humanoid_pose_ok(bones, b.v.count)) continue;
        const auto j = tiger::joints_14(b.v, bones, bones_len);
        if (!j) continue;
        // shift joints onto the exact array root
        const auto &p = st.arr.players[b.slot];
        const double sx = p.pos[0] - b.v.pos[0], sy = p.pos[1] - b.v.pos[1], sz = p.pos[2] - b.v.pos[2];
        std::array<Vec3, 14> shifted{};
        for (std::size_t q = 0; q < 14; ++q) shifted[q] = {(*j)[q].x + sx, (*j)[q].y + sy, (*j)[q].z + sz};
        if (st.comp_joints.size() < st.arr.players.size()) st.comp_joints.resize(st.arr.players.size());
        st.comp_height.resize(st.arr.players.size());
        st.comp_count.resize(st.arr.players.size());
        st.comp_joints[b.slot] = shifted;
        st.comp_height[b.slot] = entity_height(bones, b.v.count);
        st.comp_count[b.slot] = static_cast<std::uint16_t>(b.v.count);
        st.comp_ok[b.slot] = 1;
    }
}

inline std::string feed_status(const FeedState &st, bool cam) {
    std::size_t ai = 0, array_n = 0, keys_ok = 0;
    for (const auto &f : st.published) if (f.entity.kind == EntityKind::AI) ++ai;
    for (const auto &p : st.arr.players) if (!p.local) ++array_n;
    for (const auto &kv : st.arr.keys) if (kv.second) ++keys_ok;
    return std::string("skelfeed cam=") + (cam ? "1" : "0") + " ents=" + std::to_string(st.published.size()) +
           " players=" + std::to_string(st.published.size() - ai) + " ai=" + std::to_string(ai) +
           " arr=" + std::to_string(array_n) + " keys=" + std::to_string(keys_ok) + "/" + std::to_string(st.arr.keys.size()) +
           " tracked=" + std::to_string(st.tracked.size()) + " local=" + std::to_string(st.local_skipped) +
           " model=" + std::to_string(st.model_skipped) + " torn=" + std::to_string(st.pose_rejected) +
           " sweep=" + std::to_string(st.sweep) + " next=" + std::to_string(st.queue_pos) + "/" +
           std::to_string(st.queue.size()) + " hot=" + std::to_string(st.hot_chunks()) +
           " calls=" + std::to_string(dbg_calls) + " ok=" + std::to_string(dbg_reads_ok) +
           " fail=" + std::to_string(dbg_reads_fail) + " hits=" + std::to_string(dbg_hits) +
           " camfail=" + std::to_string(dbg_cam_fail) +
           " feedms=" + std::to_string(static_cast<int>(st.feed_ms)) +
           " deferred=" + std::to_string(st.budget_deferred) +
           " stg=" + std::to_string(static_cast<int>(st.stage_ms[0])) + "/" + std::to_string(static_cast<int>(st.stage_ms[1])) + "/" +
           std::to_string(static_cast<int>(st.stage_ms[2])) + "/" + std::to_string(static_cast<int>(st.stage_ms[3])) + "/" +
           std::to_string(static_cast<int>(st.stage_ms[4])) +
           " arrms=" + std::to_string(static_cast<int>(st.arr.last_ms)) +
           " skelptr=" + (st.probe.skel_ptr_off >= 0
                              ? hex_str(st.probe.skel_ptr_off) +
                                    (st.probe.inner_off ? "+" + hex_str(st.probe.inner_off) : std::string()) + ":" +
                                    std::to_string(st.probe.skel_layout) + "(" + std::to_string(st.probe.confirm) + ")"
                              : std::string("-")) +
           " hpc=" + (st.probe.hp_off >= 0 ? hex_str(st.probe.hp_off) + ":" + std::to_string(int(st.probe.hp_val)) : std::string("-")) +
           " dir=" + std::to_string(st.direct.ok) + "/" + std::to_string(st.direct.fail) + " dirents=" +
           std::to_string(st.direct.entities.size()) + " dreuse=" + std::to_string(st.direct.reused) +
           " drej=" + std::to_string(st.direct.rejected) + " ddesc=" + std::to_string(st.direct.desc_refresh) +
           " names=" + std::to_string(st.direct.names_named) + "/" + std::to_string(st.direct.names_reads) +
           " ai=" + std::to_string(st.ai.entities.size()) + "/" + std::to_string(st.ai.tracks.size()) +
           " aislot=" + std::to_string(st.ai.nrows) + ":" + std::to_string(st.ai.row_cursor) + "/" + std::to_string(st.ai.cursor) +
           " aiskel=" + std::to_string(st.ai.skel_ok) +
           " loot=" + std::to_string(st.loot.entities.size()) + "/" + std::to_string(st.loot.tracks.size()) +
           " lootlane=" + (st.loot.lane.ok ? hex_str(st.loot.lane.cipher) + "/" + hex_str(st.loot.lane.stub) : std::string("-")) +
           " lootdef=" + std::to_string(st.loot.decor) + " lootunk=" + std::to_string(st.loot.unknown) +
           " lootev=" + std::to_string(st.loot.evals) +
           " lootkey=" + std::to_string(st.loot.key_resolved) + "/" + std::to_string(st.loot.type_keys.size()) +
           " lootkr=" + std::to_string(st.loot.key_reads) +
           " win=" + [&] { char wb[24]; std::snprintf(wb, sizeof wb, "0x%llx", static_cast<unsigned long long>(st.window_start)); return std::string(wb); }() +
           " autowin=" + std::to_string(st.auto_window) +
           " hunt=" + (st.hunt_cursor ? [&] { char hb[24]; std::snprintf(hb, sizeof hb, "0x%llx", static_cast<unsigned long long>(st.hunt_cursor)); return std::string(hb); }() : std::string("-"));
}

// One acquisition tick: verify the camera chain at the start of a cycle (skip scanning outside a
// loaded world), read the hot chunks and at least two cold chunks (budget), and publish as soon as
// every hot chunk of the cycle has been visited. A slow failed read (timeout on an uncommitted
// chunk, up to ~0.5 s on the DMA) marks the chunk bad and skips it for bad_chunk_skip_sweeps; a
// fast failure of a hot chunk is retried later in the same cycle so one bad read does not drop a
// player's rig. Candidates are read (struct + bone array) the instant they match.
inline void feed_step(Snapshot &snap, Backend &backend, FeedState &st, Address base, std::string &status,
                      int chunks_per_tick = 8, double stage_budget_ms = 0.0) {
    const auto feed_start = std::chrono::steady_clock::now();
    struct FeedTimer {
        FeedState &s;
        std::chrono::steady_clock::time_point t;
        ~FeedTimer() { s.feed_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); }
    } feed_timer{st, feed_start};
    ++dbg_calls;
    ++st.tick;
    // ref "8 ms budget per sample": optional per-tick stage budget (0 = unbounded).  Once the
    // mandatory camera / player-array / direct-chain / name stages exceed the budget, the optional
    // stages (AI discovery, loot scan, component probe) are deferred to the next tick.
    const auto budget_t0 = std::chrono::steady_clock::now();
    auto over_budget = [&]() {
        if (stage_budget_ms <= 0.0) return false;
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - budget_t0).count() >= stage_budget_ms;
    };
    // Fairness guard: an optional stage is never deferred more than 2 ticks in a row, so a slow
    // mandatory stage set can never starve AI/loot/components.
    auto defer_stage = [&](int idx) {
        if (!over_budget() || st.optional_streak[idx] >= 2) return false;
        ++st.optional_streak[idx]; ++st.budget_deferred; return true;
    };
    st.budget_deferred = 0; // optional stages (ai, loot, components) deferred this tick
    // Hot chunks are always read in the tick they are queued, plus at least two cold chunks.
    const int budget = std::max(chunks_per_tick, static_cast<int>(st.hot_end) + 2);
    // Camera position for the local-player filter: derived from the fresh snapshot view-projection
    // when the adapter delivered one (no extra reads); otherwise read from the camera chain.
    baseline::Vec3 eye{};
    bool direct_healthy = false;
    if (snap.world_ready && camera_eye_from_vp(snap.view_projection, eye)) {
        st.cam_ok = true;
        st.cam = eye;
        st.have_cam = true;
    } else if (!st.cam_ok || st.ticks_since_cam + 1 >= camera_check_every_ticks) {
        st.ticks_since_cam = 0;
        const auto cam = read_camera_point(backend, base, camera_root_rva);
        st.cam_ok = cam.has_value();
        if (cam) {
            st.cam = *cam;
            st.have_cam = true;
        } else {
            ++dbg_cam_fail;
            ++st.cam_fail_events;
        }
    } else {
        ++st.ticks_since_cam;
    }
    if (st.cam_ok) {
        // Player-array fast path: exact actor positions for all 32 slots from one read (positions
        // are encrypted, decrypted with the cached per-RVA stub key); independent of the bone sweep.
        player_array::read_slots(backend, base, st.arr);
        st.arr_used.assign(st.arr.players.size(), 0);
        // Direct chain first: PlayerArray slot +0x90 SObject handle -> SObject (self/skeleton
        // handle + entity quaternion) -> skeleton component back-pointer -> pose counts -> local
        // bone array, each stage one scatter batch, descriptor metadata cached for 1 s. While it
        // returns skeletons for the live array actors the 1 MiB heap-chunk sweep is skipped.
        {
            const auto t0 = std::chrono::steady_clock::now();
            direct::step(backend, base, st.arr, st.direct);
            st.stage_ms[0] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        }
        // Name cluster lives at (heap region base | 0x09931140): the region base is the top bits of
        // the handle-pool descriptor table (changes every game launch; low 32 bits are stable).
        if (st.direct.desc_table && st.direct.names_scan_hits == 0)
            st.direct.name_cluster = (st.direct.desc_table & ~0xFFFFFFFFULL) | (direct::name_cluster_candidate & 0xFFFFFFFFULL);
        st.direct.roster_ptr = st.arr.list_ptr;
        {
            const auto t0 = std::chrono::steady_clock::now();
            direct::ensure_names(backend, st.direct, direct::now_ms()); // refresh names even if the direct chain rejected this tick
            st.stage_ms[1] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        }
        direct_healthy = !st.direct.entities.empty();
        // AI / enemies: poolB descriptor id 0x209087E components (def_id, position, health).
        if (defer_stage(0)) {}
        else {
            st.optional_streak[0] = 0;
            const auto t0 = std::chrono::steady_clock::now();
            ai::step(backend, base, st.direct, st.ai, direct::now_ms());
            st.stage_ms[2] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        }
        // Loot / containers: master table 0x150 pool records (kind 9/13/19) with dynamic position lane.
        if (defer_stage(1)) {}
        else {
            st.optional_streak[1] = 0;
            const auto t0 = std::chrono::steady_clock::now();
            item::step(backend, base, st.loot, direct::now_ms());
            st.stage_ms[3] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        }
        // Skeleton-component probe (Tiger / Destiny 2 style: pointer in the 0x370 array entry):
        // fallback only, skipped while the direct chain is healthy (it is a 32 x 4 KiB batch every
        // 60 ticks and cost a tick spike).
        if (!direct_healthy) {
            std::size_t nonlocal = 0;
            for (const auto &p : st.arr.players)
                if (!p.local) ++nonlocal;
            if (st.probe.skel_ptr_off < 0 && nonlocal > 0 && (st.probe.probes < 8 || (st.tick % 60) == 0))
                probe_components(backend, st);
        }
        if (defer_stage(2)) {}
        else {
            st.optional_streak[2] = 0;
            const auto t0 = std::chrono::steady_clock::now();
            read_components(backend, st);
            st.stage_ms[4] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        }
        if (!direct_healthy) {
        // Phase 1: read the chunk slice and collect candidate rigs. Bone-array reads are deferred.
        struct Candidate {
            std::array<std::uint8_t, 0x50> sb{}; // struct bytes at pos - 0x40
            std::size_t ci = 0;
            std::uint64_t bone_array = 0;
            std::int64_t count = 0;
            Vec3 world_pos{};
            int copy_of = -1; // pose-buffer copy of this refreshed track (same chunk as last tick)
            bool inline_layout = false; // Tiger/D2-style inline skeleton component (bones already in the chunk)
            tiger::RigView view{};
            std::vector<std::uint8_t> inline_bones;
        };
        std::vector<Candidate> cands;
        int ok_reads = 0, cold_attempts = 0;
        const bool discovery = st.sweep == 0;
        while (st.queue_pos < st.queue.size() && ok_reads < budget) {
            const std::size_t ci = st.queue[st.queue_pos];
            const bool cold = !discovery && ci >= st.hot_end;
            // Cold chunks: one read attempt per tick; the unread ones carry over to the next cycle.
            if (cold && cold_attempts >= cold_attempts_per_tick) break;
            ++st.queue_pos;
            if (cold) ++cold_attempts;
            const Address addr = st.window_start + std::uint64_t(ci) * chunk_bytes;
            std::vector<Read> r;
            r.emplace_back(addr, chunk_bytes);
            const auto read_start = std::chrono::steady_clock::now();
            bool ok = false;
            try { backend.read_many(r, Phase::Diagnostics); ok = r[0].ok(); } catch (...) { ok = false; }
            const double read_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - read_start).count();
            if (!ok) {
                ++dbg_reads_fail;
                ++st.fail_count[ci];
                const bool slow = read_ms > fast_fail_ms;
                if (st.score[ci] > 0) {
                    // Hot chunk: keep it hot. Cheap misses are retried later in the same cycle (queued
                    // right after the hot chunks so the retry runs before the cold-chunk attempt limit
                    // stops the tick); a slow timeout waits for the next cycle. Only repeated failures
                    // park the chunk for a while.
                    if (!slow && st.attempts[ci] < 2) {
                        ++st.attempts[ci];
                        st.queue.insert(st.queue.begin() + static_cast<std::ptrdiff_t>(st.hot_end), ci);
                        ++st.hot_end;
                    } else if (st.fail_count[ci] >= (slow ? 3 : 6)) {
                        st.skip[ci] = bad_chunk_skip_sweeps;
                        st.fail_count[ci] = 0;
                    }
                } else {
                    // Cold chunk: an uncommitted chunk times out (up to ~0.5 s on the DMA). Park it with
                    // exponential backoff so timeouts become rare instead of stalling every few ticks.
                    if (slow) {
                        // Park a timing-out chunk for minutes after a few failures (100, 200, ... 12800
                        // cycles) so the 0.2-0.5 s timeouts become a rare event instead of a periodic stall.
                        st.strikes[ci] = std::min(st.strikes[ci] + 1, 8);
                        st.skip[ci] = cold_skip_base_cycles << std::min(st.strikes[ci] - 1, 7);
                    } else {
                        st.skip[ci] = cold_skip_base_cycles;
                    }
                }
                // At most one slow timeout per tick: leave the remaining cold chunks for later ticks.
                if (slow && st.queue_pos >= st.hot_end) break;
                continue;
            }
            ++dbg_reads_ok;
            ++ok_reads;
            st.read_ok[ci] = 1;
            st.fail_count[ci] = 0;
            st.strikes[ci] = 0;
            const auto *b = r[0].data.data();
            for (std::uint32_t p = 0x40; p + 16 <= chunk_bytes; p += 4) {
                float f[4];
                std::memcpy(f, b + p, 16);
                if (f[3] != 1.0f || !(std::abs(f[0]) < 2000) || !(std::abs(f[1]) < 2000) || !(std::abs(f[2]) < 2000))
                    continue;
                const auto inst = parse_instance(b + p - 0x40, 0x50);
                if (!inst || !humanoid_count(inst->count)) {
                    // Tiger / Destiny 2 style inline skeleton component: the world position float4
                    // sits at +0xC0, the bone count at +0x140 and the bone records inline at +0x180.
                    if (p >= 0xC0) {
                        tiger::RigView iv;
                        const std::size_t st2 = p - 0xC0;
                        if (st2 + tiger::inline_bones_off + tiger::bone_stride <= chunk_bytes &&
                            tiger::parse_inline(b + st2, chunk_bytes - st2, iv) && humanoid_count(iv.count) &&
                            st2 + tiger::inline_size(iv.count) <= chunk_bytes) {
                            const std::uint8_t *loc = b + st2 + tiger::inline_bones_off;
                            if (humanoid_rig(loc, iv.count) && humanoid_pose_ok(loc, iv.count)) {
                                const Vec3 wp{iv.pos[0], iv.pos[1], iv.pos[2]};
                                if (is_model_space(wp)) {
                                    ++st.model_skipped;
                                    continue;
                                }
                                if (st.have_cam && is_local_rig(wp, st.cam)) {
                                    ++st.local_skipped;
                                    continue;
                                }
                                if (refreshed_copy_near(st.tracked, wp, st.tick) >= 0) continue;
                                Candidate c;
                                c.ci = ci;
                                c.count = iv.count;
                                c.world_pos = wp;
                                c.inline_layout = true;
                                c.view = iv;
                                c.inline_bones.assign(loc, loc + std::size_t(iv.count) * tiger::bone_stride);
                                cands.push_back(std::move(c));
                            }
                        }
                    }
                    continue;
                }
                if (is_model_space(inst->world_pos)) {
                    // Model-space copy of the local rig at the world origin: not an actor in the world.
                    ++st.model_skipped;
                    continue;
                }
                if (st.have_cam && is_local_rig(inst->world_pos, st.cam)) {
                    // The local player's own rig (root at the camera ground point): not drawn as ESP.
                    ++st.local_skipped;
                    continue;
                }
                // A pose-buffer copy of a track already refreshed this tick: skip the duplicate
                // bone-array read, unless the copy sits in the chunk the track was last read from
                // (pose continuity: the track then stays on that copy instead of hopping buffers).
                int copy_of = -1;
                if (const int near_track = refreshed_copy_near(st.tracked, inst->world_pos, st.tick); near_track >= 0) {
                    if (st.tracked[std::size_t(near_track)].chunk != ci) continue;
                    copy_of = near_track;
                }
                Candidate c;
                std::memcpy(c.sb.data(), b + p - 0x40, 0x50);
                c.ci = ci;
                c.bone_array = inst->bone_array;
                c.count = inst->count;
                c.world_pos = inst->world_pos;
                c.copy_of = copy_of;
                cands.push_back(c);
            }
        }
        // Phase 2: one batched read for all bone arrays of this tick, then greedy nearest-track
        // assignment for the valid poses.
        if (!cands.empty()) {
            std::vector<Read> brs;
            brs.reserve(cands.size());
            for (const auto &c : cands)
                if (!c.inline_layout) brs.emplace_back(c.bone_array, static_cast<std::uint32_t>(c.count * 32));
            if (!brs.empty()) try { backend.read_many(brs, Phase::Details); } catch (...) { brs.clear(); }
            struct Good {
                std::array<Vec3, 14> joints{};
                Vec3 pos{};
                std::size_t ci = 0;
                double height = rig_height;
                EntityKind kind = EntityKind::Player;
                std::int64_t rig_bones = 0;
                int copy_of = -1;
            };
            std::vector<Good> good;
            std::size_t bi = 0;
            for (std::size_t k = 0; k < cands.size(); ++k) {
                const auto &c = cands[k];
                const auto bone_bytes = static_cast<std::uint32_t>(c.count * 32);
                const std::uint8_t *bones = nullptr;
                std::size_t bones_len = 0;
                if (c.inline_layout) {
                    bones = c.inline_bones.data();
                    bones_len = c.inline_bones.size();
                } else {
                    if (bi >= brs.size()) continue;
                    const auto &br = brs[bi++];
                    if (!br.ok() || br.data.size() != bone_bytes) continue;
                    bones = br.data.data();
                    bones_len = br.data.size();
                }
                if (!bones || bones_len != bone_bytes) continue;
                if (!humanoid_rig(bones, c.count)) continue;
                if (!humanoid_pose_ok(bones, c.count)) {
                    // Torn read while the game was rewriting the array: keep the last good pose.
                    ++st.pose_rejected;
                    continue;
                }
                std::optional<std::array<Vec3, 14>> joints;
                if (c.inline_layout) joints = tiger::joints_14(c.view, bones, bones_len);
                else joints = compose_14_joints(c.sb.data(), 0x50, bones, bones_len);
                if (!joints) continue;
                good.push_back({*joints, c.world_pos, c.ci, entity_height(bones, c.count), rig_kind(c.count), c.count,
                                c.copy_of});
            }
            struct Pair {
                double d2;
                std::size_t g, t;
                int same; // 0 = candidate is from the chunk the track was last read in
            };
            std::vector<std::uint8_t> claimed(st.tracked.size(), 0), used(good.size(), 0);
            std::vector<std::size_t> prev_chunk(st.tracked.size());
            for (std::size_t t = 0; t < st.tracked.size(); ++t) {
                claimed[t] = st.tracked[t].last_seen == st.tick ? 1 : 0;
                prev_chunk[t] = st.tracked[t].chunk;
            }
            std::vector<Pair> pairs;
            const double r2 = track_match_radius * track_match_radius;
            for (std::size_t g = 0; g < good.size(); ++g)
                for (std::size_t t = 0; t < st.tracked.size() && good[g].copy_of < 0; ++t) {
                    if (claimed[t]) continue;
                    if (st.tracked[t].entity.kind != good[g].kind) continue; // a track keeps its category
                    const double d2 = sq_dist(good[g].pos, st.tracked[t].pos);
                    if (d2 <= r2) pairs.push_back({d2, g, t, good[g].ci == prev_chunk[t] ? 0 : 1});
                }
            // Prefer the candidate from the chunk the track was last read in (pose continuity: the
            // copies carry different pose states / root quats), then the nearest one.
            std::sort(pairs.begin(), pairs.end(), [](const Pair &a, const Pair &b) {
                if (a.same != b.same) return a.same < b.same;
                return a.d2 < b.d2;
            });
            for (const auto &p : pairs) {
                if (used[p.g] || claimed[p.t]) continue;
                used[p.g] = claimed[p.t] = 1;
                Found &f = st.tracked[p.t];
                const Vec3 raw = good[p.g].pos;
                const double a = track_pos_smoothing;
                const Vec3 disp{f.disp.x + (raw.x - f.disp.x) * a, f.disp.y + (raw.y - f.disp.y) * a,
                                f.disp.z + (raw.z - f.disp.z) * a};
                std::array<Vec3, 14> joints = good[p.g].joints;
                if (f.entity.bones.size() == 14 && joint_smoothing > 0.0) {
                    const double jdx = raw.x - f.pos.x, jdy = raw.y - f.pos.y, jdz = raw.z - f.pos.z;
                    for (std::size_t i = 0; i < 14; ++i) {
                        const Vec3 oldw{f.entity.bones[i].x + jdx, f.entity.bones[i].y + jdy,
                                        f.entity.bones[i].z + jdz};
                        joints[i] = {oldw.x + (joints[i].x - oldw.x) * joint_smoothing,
                                     oldw.y + (joints[i].y - oldw.y) * joint_smoothing,
                                     oldw.z + (joints[i].z - oldw.z) * joint_smoothing};
                    }
                }
                f.entity = smoothed_entity(joints, raw, disp, f.entity.id, good[p.g].height, good[p.g].kind,
                                           good[p.g].rig_bones); // keep id for the aim lock
                f.pos = raw;
                f.disp = disp;
                f.last_seen = st.tick;
                f.chunk = good[p.g].ci;
                ++dbg_hits;
                ++st.found[good[p.g].ci];
            }
            for (std::size_t g = 0; g < good.size(); ++g) {
                if (used[g]) continue;
                // Pose-buffer copy of a track refreshed this tick: its skeleton already came from one.
                if (refreshed_copy_near(st.tracked, good[g].pos, st.tick) >= 0) continue;
                // Unique id per new track (0x534B4500 + slot) so the aim controller can lock it.
                const std::uint64_t id = 0x534B4500ULL + (st.next_id++ & 0xFFFFFFULL);
                st.tracked.push_back({make_entity(good[g].joints, good[g].pos, id, good[g].height, good[g].kind, good[g].rig_bones),
                                      good[g].pos, st.tick, good[g].pos, good[g].ci});
                ++dbg_hits;
                ++st.found[good[g].ci];
            }
            // A track refreshed from another chunk's copy this tick: if a valid copy from the
            // chunk it was last read from arrived too, keep that one (no pose-buffer hopping).
            for (std::size_t g = 0; g < good.size(); ++g) {
                if (used[g] || good[g].copy_of < 0) continue;
                const std::size_t t = static_cast<std::size_t>(good[g].copy_of);
                if (t >= st.tracked.size()) continue;
                Found &f = st.tracked[t];
                if (f.last_seen != st.tick || prev_chunk[t] != good[g].ci || f.chunk == good[g].ci) continue;
                if (f.chunk < st.found.size()) --st.found[f.chunk];
                ++st.found[good[g].ci];
                f.entity = smoothed_entity(good[g].joints, f.pos, f.disp, f.entity.id, good[g].height, good[g].kind,
                                           good[g].rig_bones);
                f.chunk = good[g].ci;
                used[g] = 1;
            }
        }
        // Merge: a tracked rig refreshed this tick that matches a player-array slot takes the
        // array position exactly (fresh every tick, no pose-buffer smoothing/lag) and its joints
        // are shifted so the skeleton stays glued to the box. The slot is marked as represented.
        for (auto &f : st.tracked) {
            const bool fresh = f.last_seen == st.tick;
            int best = -1;
            if (fresh) {
                double best_d2 = 1.5 * 1.5;
                for (std::size_t i = 0; i < st.arr.players.size(); ++i) {
                    const auto &p = st.arr.players[i];
                    if (p.local) continue;
                    const double d2 = sq_dist(f.pos, Vec3{p.pos[0], p.pos[1], p.pos[2]});
                    if (d2 < best_d2) {
                        best_d2 = d2;
                        best = static_cast<int>(i);
                    }
                }
            } else if (f.arr_slot >= 0) {
                // Not refreshed this tick (rig copy not read / torn): keep the last bones glued to the
                // exact PlayerArray position of the slot this track already represents, so the bones
                // do not trail behind the player's box while the copy rotates.
                for (std::size_t i = 0; i < st.arr.players.size(); ++i) {
                    const auto &p = st.arr.players[i];
                    if (!p.local && p.index == f.arr_slot) {
                        best = static_cast<int>(i);
                        break;
                    }
                }
            }
            if (best < 0) continue;
            const int slot_index = st.arr.players[static_cast<std::size_t>(best)].index;
            const auto &p = st.arr.players[static_cast<std::size_t>(best)];
            const Vec3 ap{p.pos[0], p.pos[1], p.pos[2]};
            // Skeleton component found (Tiger / D2 style pointer field): its bones are fresher
            // than the heap-swept rig copy and already shifted onto the array root.
            if (static_cast<std::size_t>(best) < st.comp_ok.size() && st.comp_ok[static_cast<std::size_t>(best)]) {
                const std::size_t bi = static_cast<std::size_t>(best);
                f.entity.bones.clear();
                for (const auto &q : st.comp_joints[bi]) f.entity.bones.push_back(baseline::Vec3{q.x, q.y, q.z});
                f.entity.rig_bones = st.comp_count[bi];
                // Keep the rig-derived kind/label: overwriting it to Player here made AI rigs
                // (85/96/103) mismatch their own track on the next tick and spawn a duplicate.
                f.entity.feet = baseline::Vec3{ap.x, ap.y, ap.z};
                f.entity.head = baseline::Vec3{ap.x, ap.y, ap.z + st.comp_height[bi]};
                f.pos = ap;
                f.disp = ap;
                f.arr_slot = slot_index;
                st.arr_used[bi] = 1;
                continue;
            }
            const double ox = ap.x - f.pos.x, oy = ap.y - f.pos.y, oz = ap.z - f.pos.z;
            for (auto &b : f.entity.bones) {
                b.x += ox;
                b.y += oy;
                b.z += oz;
            }
            const double height = f.entity.head.z - f.entity.feet.z;
            f.entity.feet = baseline::Vec3{ap.x, ap.y, ap.z};
            f.entity.head = baseline::Vec3{ap.x, ap.y, ap.z + height};
            // Keep the rig-derived kind/label (Player = 81-bone rig, AI = 85/88/96/103) so the
            // track keeps matching its own candidates next tick.
            f.pos = ap;
            f.disp = ap;
            f.arr_slot = slot_index;
            st.arr_used[static_cast<std::size_t>(best)] = 1;
        }
        // Close the cycle as soon as every hot chunk has been visited. Cold chunks are read with
        // whatever budget is left and carried over to the next queue otherwise.
        if (st.queue_pos >= st.hot_end) {
            const std::size_t cut = std::min(st.queue_pos, st.queue.size());
            std::vector<std::size_t> carry(st.queue.begin() + static_cast<std::ptrdiff_t>(cut),
                                           st.queue.end());
            finish_sweep(st, std::move(carry));
        }
        } // !direct_healthy
    }
    // Auto window hunt: when the configured heap window is stale (a full sweep found no rigs while
    // player-array actors exist) scan the heap arena a few 1 MiB chunks per tick for a humanoid
    // 0x50 pose descriptor; the first hit becomes the new sweep window.
    if (st.cam_ok && !direct_healthy && st.hunt_cursor != 0) {
        int budget_h = hunt_chunks_per_tick;
        while (budget_h-- > 0 && st.hunt_cursor < hunt_range_end) {
            const Address addr = st.hunt_cursor;
            st.hunt_cursor += chunk_bytes;
            std::vector<Read> r;
            r.emplace_back(addr, chunk_bytes);
            bool ok = false;
            try { backend.read_many(r, Phase::Diagnostics); ok = r[0].ok(); } catch (...) { ok = false; }
            if (!ok) continue;
            const auto *b = r[0].data.data();
            bool hit = false;
            for (std::uint32_t p = 0x40; p + 16 <= chunk_bytes; p += 4) {
                float f[4];
                std::memcpy(f, b + p, 16);
                if (f[3] != 1.0f || !(std::abs(f[0]) < 2000) || !(std::abs(f[1]) < 2000) || !(std::abs(f[2]) < 2000))
                    continue;
                const auto inst = parse_instance(b + p - 0x40, 0x50);
                if (!inst || !humanoid_count(inst->count)) continue;
                if (is_model_space(inst->world_pos)) continue;
                // The local player's own rig is skipped by the sweep; don't relocate onto a chunk
                // that holds only it either (that used to re-trigger the hunt every dry sweep).
                if (st.have_cam && is_local_rig(inst->world_pos, st.cam)) continue;
                hit = true;
                break;
            }
            if (hit) {
                st.window_start = addr;
                st.hunt_cursor = 0;
                st.hunt_resume = addr + chunk_bytes; // continue past this chunk if the relocation fails
                ++st.auto_window;
                st.sweep = 0;
                std::fill(st.score.begin(), st.score.end(), 0);
                std::fill(st.skip.begin(), st.skip.end(), 0);
                std::fill(st.fail_count.begin(), st.fail_count.end(), 0);
                std::fill(st.strikes.begin(), st.strikes.end(), 0);
                build_queue(st, {});
                break;
            }
        }
        if (st.hunt_cursor >= hunt_range_end) {
            st.hunt_cursor = 0;
            st.hunt_resume = hunt_range_start;
        }
    }
    // Drop tracks not seen for expire_ticks, then publish the rest every tick.
    st.tracked.erase(std::remove_if(st.tracked.begin(), st.tracked.end(),
                                    [&](const Found &f) {
                                        return st.tick > f.last_seen + static_cast<std::uint64_t>(st.expire_ticks);
                                    }),
                     st.tracked.end());
    publish_tracked(st);
    snap.entities.clear();
    if (!st.direct.entities.empty()) {
        // Direct chain healthy: publish its fresh per-actor skeletons and mark the array slots they
        // represent so the synthetic mannequin fallback below does not duplicate them.
        snap.entities.reserve(st.direct.entities.size() + st.arr.players.size());
        for (const auto &e : st.direct.entities) snap.entities.push_back(e);
        if (st.arr_used.size() < st.arr.players.size()) st.arr_used.assign(st.arr.players.size(), 0);
        for (const auto &e : st.direct.entities) {
            const int idx = static_cast<int>(e.id & 0xFFFFULL);
            for (std::size_t i = 0; i < st.arr.players.size(); ++i)
                if (!st.arr.players[i].local && st.arr.players[i].index == idx) st.arr_used[i] = 1;
        }
    } else {
        snap.entities.reserve(st.published.size() + st.arr.players.size());
        for (const auto &f : st.published) snap.entities.push_back(f.entity);
    }
    // AI / enemy entities (resolved through the AI descriptor row).
    for (const auto &e : st.ai.entities) snap.entities.push_back(e);
    // Loot / container entities (master table records with loot pool kinds).
    for (const auto &e : st.loot.entities) snap.entities.push_back(e);
    // Player-array actors whose skeleton rig is not read yet: exact box + synthetic joints.
    if (st.cam_ok)
        for (std::size_t i = 0; i < st.arr.players.size(); ++i) {
            const auto &p = st.arr.players[i];
            if (p.local || (i < st.arr_used.size() && st.arr_used[i])) continue;
            const Vec3 root{p.pos[0], p.pos[1], p.pos[2]};
            // A published tracked rig (even one not refreshed this tick, inside the expire window)
            // already covers this actor at/near the array position: no duplicate box.
            bool covered = false;
            for (const auto &f : st.published)
                if (sq_dist(f.pos, root) < track_copy_radius * track_copy_radius) {
                    covered = true;
                    break;
                }
            if (covered) continue;
            const std::uint64_t id = 0x504C0000ULL + static_cast<std::uint64_t>(p.index & 0xFFFF);
            auto with_name = [&](Entity e) {
                bool have_local_team = false;
                std::uint32_t local_team = 0;
                for (const auto &pl : st.arr.players)
                    if (pl.local) { local_team = pl.team; have_local_team = true; break; }
                e.team = have_local_team && p.team == local_team;
                e.team_id = p.team;
                if (st.arr.raw.size() == std::size_t(player_array::stride) * player_array::slots &&
                    p.index >= 0 && p.index < static_cast<int>(player_array::slots)) {
                    std::uint32_t pid = 0;
                    std::memcpy(&pid, st.arr.raw.data() + std::size_t(p.index) * player_array::stride + direct::slot_off_player_id, 4);
                    if (const auto *nm = direct::lookup_name(st.direct, pid)) e.name = *nm;
                }
                return e;
            };
            if (i < st.comp_ok.size() && st.comp_ok[i])
                snap.entities.push_back(with_name(make_entity(st.comp_joints[i], root, id, st.comp_height[i], EntityKind::Player,
                                                              st.comp_count[i])));
            else {
                // No skeleton bones yet: synthetic mannequin, but the decoded body points from the
                // player-array record (torso ~+1.15 m, head ~+1.5 m) replace the guessed joints
                // so live aim targets the real head/chest even without a rig read.
                auto joints = synthetic_joints(root, rig_height);
                if (p.has_head) {
                    joints[3] = Vec3{p.head[0], p.head[1], p.head[2]};
                    if (p.has_torso) {
                        joints[1] = Vec3{p.torso[0], p.torso[1], p.torso[2]};
                        joints[2] = Vec3{p.torso[0] + (p.head[0] - p.torso[0]) * 0.8,
                                         p.torso[1] + (p.head[1] - p.torso[1]) * 0.8,
                                         p.torso[2] + (p.head[2] - p.torso[2]) * 0.8};
                    }
                }
                snap.entities.push_back(with_name(make_entity(joints, root, id, rig_height, EntityKind::Player, 0)));
            }
        }
    status = feed_status(st, st.cam_ok);
}
} // namespace baseline::skeleton
