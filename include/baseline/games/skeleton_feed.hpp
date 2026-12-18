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
// Live heap window that holds the skeleton instances: every rig in snap9 sits in
// 0x1BAD38..-0x1BAD7E.., live hits were 0x1BAD3F..-0x1BAD46... Swept in 1 MiB chunks,
// a slice per acquisition tick, so one tick stays fast and a full sweep takes ~9 ticks.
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
    std::size_t next_chunk = 0;
    int sweep = 0;
    std::vector<Found> current;   // deduped skeletons of the sweep in progress
    std::vector<Found> published; // last completed sweep (= snapshot entities)
    void reset() {
        next_chunk = 0;
        sweep = 0;
        current.clear();
        published.clear();
    }
};

inline bool near_position(const std::vector<Found> &list, const Vec3 &p) {
    for (const auto &f : list)
        if (std::abs(f.pos.x - p.x) < 0.35 && std::abs(f.pos.y - p.y) < 0.35 && std::abs(f.pos.z - p.z) < 0.35)
            return true;
    return false;
}

inline void finish_sweep(FeedState &st) {
    st.published = std::move(st.current);
    st.current.clear();
    // Unique ids per slot so the live aim controller can lock a target (0x534B4500 + slot).
    for (std::size_t i = 0; i < st.published.size(); ++i)
        st.published[i].entity.id = 0x534B4500ULL + i;
    ++st.sweep;
    st.next_chunk = 0;
}

inline std::string feed_status(const FeedState &st, bool cam) {
    return std::string("skelfeed cam=") + (cam ? "1" : "0") + " ents=" + std::to_string(st.published.size()) +
           " sweep=" + std::to_string(st.sweep) + " next=" + std::to_string(st.next_chunk) + "/" +
           std::to_string(actor_chunks) + " calls=" + std::to_string(dbg_calls) + " ok=" + std::to_string(dbg_reads_ok) +
           " fail=" + std::to_string(dbg_reads_fail) + " hits=" + std::to_string(dbg_hits) +
           " camfail=" + std::to_string(dbg_cam_fail);
}

// One acquisition tick: verify the camera chain (skip scanning outside a loaded world), scan the
// next slice of chunks, collect every humanoid skeleton instance (struct + bone array read the
// instant a candidate matches), dedupe copies by position, and publish the last completed sweep
// as snapshot entities (all 14-joint skeletons, the local player included).
inline void feed_step(Snapshot &snap, Backend &backend, FeedState &st, Address base, std::string &status,
                      int chunks_per_tick = 8) {
    ++dbg_calls;
    const auto cam = read_camera_point(backend, base, camera_root_rva);
    if (!cam) ++dbg_cam_fail;
    if (cam) {
        for (int k = 0; k < chunks_per_tick && st.next_chunk < actor_chunks; ++k) {
            const std::size_t ci = st.next_chunk++;
            const Address addr = actor_range_start + std::uint64_t(ci) * chunk_bytes;
            std::vector<Read> r;
            r.emplace_back(addr, chunk_bytes);
            try { backend.read_many(r, Phase::Diagnostics); } catch (...) { ++dbg_reads_fail; continue; }
            if (!r[0].ok()) { ++dbg_reads_fail; continue; }
            ++dbg_reads_ok;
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
                st.current.push_back({make_entity(*joints, 0x534B4500ULL), inst->world_pos});
            }
        }
        if (st.next_chunk >= actor_chunks) finish_sweep(st);
    }
    snap.entities.clear();
    snap.entities.reserve(st.published.size());
    for (const auto &f : st.published) snap.entities.push_back(f.entity);
    status = feed_status(st, cam.has_value());
}

} // namespace baseline::skeleton
