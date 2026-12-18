#pragma once
#include "baseline/core/memory.hpp"
#include "baseline/core/snapshot.hpp"
#include "baseline/games/skeleton_scan.hpp"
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
// Live heap window that holds the skeleton instances: snap9 rigs sat in 0x1BAD38..-0x1BAD7E..,
// live hits were 0x1BAD3F..-0x1BAD46.. and 0x1BAD3B..-0x1BAD64.. (a few 1 MiB chunks hold every
// instance). Swept in 1 MiB chunks; the first sweep visits all 71 chunks, later sweeps visit the
// chunks that recently produced rigs plus a small round-robin slice of the rest.
inline constexpr std::uint64_t actor_range_start = 0x1BAD3800000ULL;
inline constexpr std::uint32_t actor_range_size = 0x4700000u; // 71 MiB
inline constexpr std::uint32_t chunk_bytes = 0x100000u;
inline constexpr std::size_t actor_chunks = actor_range_size / chunk_bytes;

// Player rigs seen in snap9: 81 / 96 / 103 bones; 10..59 bone instances are props/weapons.
inline bool humanoid_count(std::int64_t n) { return n >= 75 && n <= 160; }
// The 14-joint mapping was derived from the 1.66 m 81-bone rig (z 0..1.66, |x| < 0.4). The
// 85/88-bone rigs (~2.2 m, other joint heights) are skipped until their mapping is derived.
inline bool humanoid_rig(const std::uint8_t *bones, std::int64_t count) {
    float zmin = 1e9f, zmax = -1e9f;
    for (std::int64_t i = 0; i < count; ++i) {
        float p[3];
        std::memcpy(p, bones + std::size_t(i) * 32 + 16, 12);
        if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return false;
        zmin = std::min(zmin, p[2]);
        zmax = std::max(zmax, p[2]);
    }
    return zmin > -0.2f && zmin < 0.2f && zmax > 1.5f && zmax < 1.9f;
}

inline Entity make_entity(const std::array<Vec3, 14> &j, std::uint64_t id) {
    Entity e;
    e.id = id;
    e.label = "skeleton";
    e.health = 100;
    e.bones.reserve(14);
    for (std::size_t i = 0; i < 14; ++i)
        e.bones.push_back(baseline::Vec3{j[i].x, j[i].y, j[i].z});
    e.feet = e.bones[11];
    e.head = e.bones[3];
    return e;
}

struct Found {
    Entity entity;
    Vec3 pos{}; // world root position of the instance (dedupe key)
};

struct FeedState {
    std::vector<int> score; // per chunk: 3 when the last sweep found rigs there, decays to 0 (cold)
    std::vector<int> found; // per chunk: rigs accepted in the sweep in progress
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
    std::vector<Found> current;   // deduped skeletons collected since the last publish
    std::vector<Found> published; // last published entity set (= snapshot entities)
    FeedState();
    std::size_t hot_chunks() const {
        return static_cast<std::size_t>(std::count_if(score.begin(), score.end(), [](int v) { return v > 0; }));
    }
};

// Cold chunks (no recent rigs) kept rotated per cycle in addition to the hot chunks.
inline constexpr int cold_chunks_per_queue = 3;
// The camera chain is verified every few ticks (it costs several small reads; the world does not
// vanish between ticks).
inline constexpr int camera_check_every_ticks = 4;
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

inline bool near_position(const std::vector<Found> &list, const Vec3 &p) {
    for (const auto &f : list)
        if (std::abs(f.pos.x - p.x) < 0.35 && std::abs(f.pos.y - p.y) < 0.35 && std::abs(f.pos.z - p.z) < 0.35)
            return true;
    return false;
}

inline void finish_sweep(FeedState &st, std::vector<std::size_t> carry) {
    // A hot chunk only cools down when it was actually read and held no rigs; a chunk that could
    // not be read this cycle keeps its score (and stays hot) so a transient read failure does not
    // make its players disappear.
    for (std::size_t i = 0; i < actor_chunks; ++i) {
        if (st.found[i] > 0) st.score[i] = 3;
        else if (st.read_ok[i]) st.score[i] = std::max(0, st.score[i] - 1);
    }
    st.published = std::move(st.current);
    st.current.clear();
    // Unique ids per slot so the live aim controller can lock a target (0x534B4500 + slot).
    for (std::size_t i = 0; i < st.published.size(); ++i)
        st.published[i].entity.id = 0x534B4500ULL + i;
    ++st.sweep;
    for (auto &s : st.skip)
        if (s > 0) --s;
    build_queue(st, std::move(carry));
}

inline std::string feed_status(const FeedState &st, bool cam) {
    return std::string("skelfeed cam=") + (cam ? "1" : "0") + " ents=" + std::to_string(st.published.size()) +
           " sweep=" + std::to_string(st.sweep) + " next=" + std::to_string(st.queue_pos) + "/" +
           std::to_string(st.queue.size()) + " hot=" + std::to_string(st.hot_chunks()) +
           " calls=" + std::to_string(dbg_calls) + " ok=" + std::to_string(dbg_reads_ok) +
           " fail=" + std::to_string(dbg_reads_fail) + " hits=" + std::to_string(dbg_hits) +
           " camfail=" + std::to_string(dbg_cam_fail);
}

// One acquisition tick: verify the camera chain at the start of a cycle (skip scanning outside a
// loaded world), read the hot chunks and at least two cold chunks (budget), and publish as soon as
// every hot chunk of the cycle has been visited. A slow failed read (timeout on an uncommitted
// chunk, up to ~0.5 s on the DMA) marks the chunk bad and skips it for bad_chunk_skip_sweeps; a
// fast failure of a hot chunk is retried later in the same cycle so one bad read does not drop a
// player's rig. Candidates are read (struct + bone array) the instant they match.
inline void feed_step(Snapshot &snap, Backend &backend, FeedState &st, Address base, std::string &status,
                      int chunks_per_tick = 8) {
    ++dbg_calls;
    // Hot chunks are always read in the tick they are queued, plus at least two cold chunks.
    const int budget = std::max(chunks_per_tick, static_cast<int>(st.hot_end) + 2);
    // Camera-chain check every few ticks (or right after a miss); the chain costs several small reads.
    if (!st.cam_ok || st.ticks_since_cam >= camera_check_every_ticks) {
        st.ticks_since_cam = 1;
        st.cam_ok = read_camera_point(backend, base, camera_root_rva).has_value();
        if (!st.cam_ok) {
            ++dbg_cam_fail;
            ++st.cam_fail_events;
        }
    } else {
        ++st.ticks_since_cam;
    }
    if (st.cam_ok) {
        int ok_reads = 0;
        while (st.queue_pos < st.queue.size() && ok_reads < budget) {
            const std::size_t ci = st.queue[st.queue_pos++];
            const Address addr = actor_range_start + std::uint64_t(ci) * chunk_bytes;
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
                    // Hot chunk: keep it hot. Cheap misses are retried later in the same cycle; a slow
                    // timeout waits for the next cycle. Only repeated failures park the chunk for a while.
                    if (!slow && st.attempts[ci] < 2) {
                        ++st.attempts[ci];
                        st.queue.push_back(ci);
                    } else if (st.fail_count[ci] >= (slow ? 3 : 6)) {
                        st.skip[ci] = bad_chunk_skip_sweeps;
                        st.fail_count[ci] = 0;
                    }
                } else {
                    // Cold chunk: an uncommitted chunk times out (up to ~0.5 s on the DMA). Park it with
                    // exponential backoff so timeouts become rare instead of stalling every few ticks.
                    if (slow) {
                        st.strikes[ci] = std::min(st.strikes[ci] + 1, 5);
                        st.skip[ci] = cold_skip_base_cycles << std::min(st.strikes[ci] - 1, 4);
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
                if (!inst || !humanoid_count(inst->count)) continue;
                if (near_position(st.current, inst->world_pos)) continue;
                const auto bone_bytes = static_cast<std::uint32_t>(inst->count * 32);
                std::vector<Read> br;
                br.emplace_back(inst->bone_array, bone_bytes);
                try { backend.read_many(br, Phase::Details); } catch (...) { continue; }
                if (!br[0].ok() || br[0].data.size() != bone_bytes) continue;
                if (!humanoid_rig(br[0].data.data(), inst->count)) continue;
                const auto joints = compose_14_joints(b + p - 0x40, 0x50, br[0].data.data(), br[0].data.size());
                if (!joints) continue;
                ++dbg_hits;
                ++st.found[ci];
                st.current.push_back({make_entity(*joints, 0x534B4500ULL), inst->world_pos});
            }
        }
        // Publish as soon as every hot chunk has been visited this cycle. Cold chunks are read
        // with whatever budget is left and carried over to the next queue otherwise.
        if (st.queue_pos >= st.hot_end) {
            const std::size_t cut = std::min(st.queue_pos, st.queue.size());
            std::vector<std::size_t> carry(st.queue.begin() + static_cast<std::ptrdiff_t>(cut),
                                           st.queue.end());
            finish_sweep(st, std::move(carry));
        }
    }
    snap.entities.clear();
    snap.entities.reserve(st.published.size());
    for (const auto &f : st.published) snap.entities.push_back(f.entity);
    status = feed_status(st, st.cam_ok);
}

} // namespace baseline::skeleton
