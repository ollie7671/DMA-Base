#pragma once
#include "baseline/core/memory.hpp"
#include "baseline/core/snapshot.hpp"
#include "baseline/games/skeleton_scan.hpp"
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <utility>
#include <vector>

// Acquisition-side helpers that turn the live Marathon 249798 camera chain and
// skeleton instances into Snapshot entities. Everything here is read-only and
// runs on the acquisition worker, never on the render thread.
namespace baseline::skeleton {

inline int dbg_calls = 0, dbg_reads_ok = 0, dbg_reads_fail = 0, dbg_hits = 0;

// Camera chain root 0x36AE5358 -> +0x10 -> +0x8, position floats at +0xBE0.
// The root slot is transient with fresh reads, so a null/invalid hop is simply a miss.
inline std::optional<baseline::Vec3> read_camera_point(Backend &backend, Address base, std::uint64_t root_rva) {
    auto read_ptr = [&](Address address, std::uint64_t &out) {
        std::vector<Read> r;
        r.emplace_back(address, 8);
        try { backend.read_many(r, Phase::Diagnostics); } catch (...) { return false; }
        if (!r[0].ok()) return false;
        out = r[0].value<std::uint64_t>();
        return out != 0;
    };
    std::uint64_t v = 0, a = 0, b = 0;
    if (!read_ptr(base + root_rva, v)) return std::nullopt;
    if (!read_ptr(v + 0x10, a)) return std::nullopt;
    if (!read_ptr(a + 0x8, b)) return std::nullopt;
    std::vector<Read> r;
    r.emplace_back(b + 0xBE0, 12);
    try { backend.read_many(r, Phase::Diagnostics); } catch (...) { return std::nullopt; }
    if (!r[0].ok()) return std::nullopt;
    float f[3];
    std::memcpy(f, r[0].data.data(), 12);
    if (!std::isfinite(f[0]) || !std::isfinite(f[1]) || !std::isfinite(f[2]) ||
        std::abs(f[0]) >= 2000 || std::abs(f[1]) >= 2000 || std::abs(f[2]) >= 2000)
        return std::nullopt;
    return baseline::Vec3{f[0], f[1], f[2]};
}

inline void publish_entity(Snapshot &snap, const std::array<Vec3, 14> &j) {
    Entity e;
    e.id = 0x534B454C;
    e.label = "skeleton";
    e.health = 100;
    e.bones.reserve(14);
    for (std::size_t i = 0; i < 14; ++i)
        e.bones.push_back(baseline::Vec3{j[i].x, j[i].y, j[i].z});
    e.feet = e.bones[11];
    e.head = e.bones[3];
    snap.entities.push_back(std::move(e));
}

// Scan the given address regions (e.g. writable pte ranges) for the skeleton
// instance whose world position equals the camera ground point (cam XY, z-1.5);
// compose 81 -> 14 joints and publish them as an entity with bones.
inline bool scan_publish(Snapshot &snap, Backend &backend,
                         const std::vector<std::pair<std::uint64_t, std::uint32_t>> &regions,
                         double gx, double gy, double gz) {
    ++dbg_calls;
    std::vector<std::pair<std::uint64_t, std::uint32_t>> chunks;
    for (const auto &rg : regions)
        for (std::uint64_t off = 0; off < rg.second; off += 0x100000)
            chunks.emplace_back(rg.first + off, static_cast<std::uint32_t>(std::min<std::uint64_t>(0x100000, rg.second - off)));
    // Instances relocate inside the same pools; try the chunk that held one last tick first.
    static std::uint64_t hint = 0;
    std::vector<std::size_t> order(chunks.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    if (hint)
        for (std::size_t i = 0; i < chunks.size(); ++i)
            if (hint >= chunks[i].first && hint < chunks[i].first + chunks[i].second) {
                std::swap(order[0], order[i]);
                break;
            }
    for (const std::size_t oi : order) {
        const auto &rg = chunks[oi];
        const auto len = rg.second;
        std::vector<Read> r;
        r.emplace_back(rg.first, len);
        try { backend.read_many(r, Phase::Diagnostics); } catch (...) { ++dbg_reads_fail; continue; }
        if (!r[0].ok()) { ++dbg_reads_fail; continue; }
        ++dbg_reads_ok;
        const auto *b = r[0].data.data();
        for (std::uint32_t p = 0x40; p + 16 <= len; p += 4) {
            float f[4];
            std::memcpy(f, b + p, 16);
            if (f[3] != 1.0f || std::abs(f[0] - gx) > 0.3 || std::abs(f[1] - gy) > 0.3 || std::abs(f[2] - gz) > 0.3)
                continue;
            const auto inst = parse_instance(b + p - 0x40, 0x50);
            if (!inst) continue;
            std::vector<Read> br;
            br.emplace_back(inst->bone_array, static_cast<std::uint32_t>(inst->count * 32));
            try { backend.read_many(br, Phase::Details); } catch (...) { continue; }
            if (!br[0].ok()) continue;
            const auto joints = compose_14_joints(b + p - 0x40, 0x50, br[0].data.data(), br[0].data.size());
            if (!joints) continue;
            publish_entity(snap, *joints);
            hint = rg.first;
            ++dbg_hits;
            return true;
        }
    }
    return false;
}

// Live heap ranges (0x1BAD.. skeleton instances + state/render pools) that hold the instances.
inline std::vector<std::pair<std::uint64_t, std::uint32_t>> live_regions() {
    return {{0x1BAD1CA0000ULL, 0xB3A0000u},
            {0x1BBDFB75000ULL, 0x32EA000u},
            {0x1BB61F00000ULL, 0x6349C000u},
            {0x1BD3AF40000ULL, 0x12000000u}};
}

inline constexpr std::uint64_t camera_root_rva = 0x36AE5358ULL;

// One feed tick: resolve the camera point, then scan for the local skeleton.
// Returns true when an entity was published. Writes a short diagnostic line.
inline bool feed(Snapshot &snap, Backend &backend, const std::vector<std::pair<std::uint64_t, std::uint32_t>> &regions,
                 Address base, std::string &status) {
    const auto cam = read_camera_point(backend, base, camera_root_rva);
    double cam_x = 0, cam_y = 0, cam_z = 0;
    bool found = false;
    if (cam) {
        cam_x = cam->x; cam_y = cam->y; cam_z = cam->z;
        found = scan_publish(snap, backend, regions, cam_x, cam_y, cam_z - 1.5);
    }
    status = std::string("skelfeed cam=") + (cam ? "1" : "0") +
             " g=(" + std::to_string(cam_x) + "," + std::to_string(cam_y) + "," + std::to_string(cam_z - 1.5) + ")" +
             " found=" + (found ? "1" : "0") + " ents=" + std::to_string(snap.entities.size()) +
             " calls=" + std::to_string(dbg_calls) + " ok=" + std::to_string(dbg_reads_ok) +
             " fail=" + std::to_string(dbg_reads_fail) + " hits=" + std::to_string(dbg_hits);
    return found;
}

} // namespace baseline::skeleton
