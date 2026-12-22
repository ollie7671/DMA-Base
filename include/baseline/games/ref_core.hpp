#pragma once
// Shared primitives for the ref-parity framework:
//  - module anchor RVAs (baked values + validation)
//  - handle-pool split / descriptor parse (0x40-byte descriptors)
//  - budgeted chunked memory sweep (ref "Budget is 8 ms per sample" pattern)
//  - sentinel validators (identity-w float4, plausible world position)
#include <cstdint>
#include <cstring>
#include <cmath>
#include <algorithm>

namespace baseline::refcore {

// Baked module anchors (ref Self-check RVAs; validated + re-found at runtime).
inline constexpr std::uint32_t rva_player_array  = 0x34F047C0u; // header ptr@+8 stride@+0x10 count@+0x14
inline constexpr std::uint32_t rva_master_header = 0x34600F20u; // ptr@+8 stride@+0x10 count@+0x14
inline constexpr std::uint32_t rva_handle_pool   = 0x3659B6B0u; // qword -> pool obj (desc table at pool+0)
inline constexpr std::uint32_t rva_camera_root   = 0x36AE5358u; // -> +0x10 -> +0x8 camera object
inline constexpr std::uint32_t rva_local_pos     = 0x369A9560u; // float4 fallback
inline constexpr std::uint32_t desc_stride       = 0x40u;       // pool descriptor entry size
inline constexpr std::uint32_t desc_off_base     = 0x08u, desc_off_stride = 0x30u, desc_off_id = 0x38u;

struct HandleRef { std::uint32_t desc = 0, index = 0; };
inline HandleRef split_handle(std::uint32_t h) { return {(h >> 13) & 0x3FFu, h & 0x1FFFu}; }
inline bool handle_valid(std::uint32_t h) { return h != 0 && h != 0xFFFFFFFFu; }

struct Desc { std::uint64_t base = 0; std::uint32_t stride = 0, id = 0; };
inline Desc parse_desc(const std::uint8_t *e) {
    Desc d;
    if (!e) return d;
    std::memcpy(&d.base, e + desc_off_base, 8);
    std::memcpy(&d.stride, e + desc_off_stride, 4);
    std::memcpy(&d.id, e + desc_off_id, 4);
    return d;
}
inline bool desc_ok(const Desc &d) { return d.base >= 0x10000ULL && d.stride != 0 && d.stride <= 0x200000u; }
inline std::uint64_t handle_object(const Desc &d, std::uint32_t h) { return d.base + static_cast<std::uint64_t>(h & 0x1FFFu) * d.stride; }

// Sentinel validators.
inline bool identity_w(const float v[4]) { return v[3] == 1.0f; }
inline bool plausible_pos(float x, float y, float z, float bound = 5000.f) {
    return std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && std::abs(x) < bound && std::abs(y) < bound && std::abs(z) < bound * 0.4f;
}
// ref position lane: 16-byte float4 XOR 64-bit key repeated; w must be the 1.0f sentinel.
inline bool decrypt_position(const std::uint8_t *enc16, std::uint64_t key, float out[3]) {
    if (!enc16 || !key) return false;
    std::uint64_t raw[2]; std::memcpy(raw, enc16, 16);
    raw[0] ^= key; raw[1] ^= key;
    float v[4]; std::memcpy(v, raw, 16);
    if (!identity_w(v) || !plausible_pos(v[0], v[1], v[2])) return false;
    out[0] = v[0]; out[1] = v[1]; out[2] = v[2]; return true;
}

// Budgeted sweep helper: walks [cursor, hi) in chunk_bytes, at most budget_bytes per call
// (ref's "8 ms budget per sample" idea), invoking fn(addr, const uint8_t*, len) per chunk;
// fn returns true to stop early.  Returns true when cursor reached hi (or fn stopped).
template <class Fn, class Reader>
inline bool budget_sweep(std::uint64_t lo, std::uint64_t hi, std::uint64_t &cursor, std::size_t budget_bytes,
                         std::uint32_t chunk_bytes, Fn &&fn, Reader &&read_chunk) {
    if (cursor < lo || cursor > hi) cursor = lo;
    std::size_t used = 0;
    while (cursor < hi && used < budget_bytes) {
        const std::uint32_t n = static_cast<std::uint32_t>(std::min<std::uint64_t>(chunk_bytes, hi - cursor));
        if (read_chunk(cursor, n)) {
            if (fn(cursor, n)) { cursor += n; return true; }
        }
        cursor += n; used += n;
    }
    return cursor >= hi;
}

} // namespace baseline::refcore
