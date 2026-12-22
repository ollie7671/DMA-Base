#pragma once
// Shared primitives for the ref-parity framework:
//  - module anchor RVAs (baked values + validation)
//  - handle-pool split / descriptor parse (0x40-byte descriptors)
//  - budgeted chunked memory sweep (ref "Budget is 8 ms per sample" pattern)
//  - sentinel validators (identity-w float4, plausible world position)
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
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


// Cached handle-pool descriptor table (1024 x 0x40).  Fills from memory in 4 KiB chunks
// (scatter friendly); desc entries parsed lazily via parse_desc.
class DescTable {
public:
    static constexpr std::uint32_t rows = 1024;
    bool loaded = false;
    std::array<Desc, rows> d{};
    template <class Reader>
    bool load(Reader &&read_at) {
        for (std::uint32_t i = 0; i < rows; i += 64) {
            std::uint8_t buf[0x1000];
            if (!read_at(i * desc_stride, buf, 0x1000)) { loaded = false; return false; }
            for (std::uint32_t k = 0; k < 64; ++k) d[i + k] = parse_desc(buf + k * desc_stride);
        }
        loaded = true;
        return true;
    }
    const Desc &get(std::uint32_t desc) const { return d[desc & (rows - 1)]; }
    // Resolve a pool handle to its object VA (0 when invalid / descriptor not usable).
    std::uint64_t object_of(std::uint32_t h) const {
        if (!loaded || !handle_valid(h)) return 0;
        const HandleRef r = split_handle(h);
        const Desc &e = d[r.desc];
        if (!desc_ok(e)) return 0;
        return e.base + static_cast<std::uint64_t>(r.index) * e.stride;
    }
    bool ok_handle(std::uint32_t h) const { return object_of(h) != 0; }
    // First row whose descriptor id matches (ref Self-check row lookup by id, optionally stride).
    // Returns 0xFFFFFFFF when no row matches.
    std::uint32_t find_id(std::uint32_t id, std::uint32_t need_stride = 0) const {
        if (!loaded) return 0xFFFFFFFFu;
        for (std::uint32_t i = 0; i < rows; ++i)
            if (d[i].id == id && desc_ok(d[i]) && (need_stride == 0 || d[i].stride == need_stride)) return i;
        return 0xFFFFFFFFu;
    }
};


// ref name-block validator: 0xBEEF magic in the top 16 bits of the qword at entry+0x08,
// pid at +0x20, printable name (2..24 chars) at +0x30.  Used by the cluster read and the
// roster sweep so both accept exactly the same entries.
inline bool name_entry_ok(const std::uint8_t *e, std::size_t len, std::uint32_t &pid_out, std::string &name_out) {
    if (!e || len < 0x48) return false;
    std::uint64_t magic = 0; std::memcpy(&magic, e + 0x08, 8);
    if ((magic >> 48) != 0xBEEF) return false;
    std::uint32_t pid = 0; std::memcpy(&pid, e + 0x20, 4);
    if (!pid) return false;
    char nm[25]{}; std::memcpy(nm, e + 0x30, 24);
    std::size_t n = 0; bool ok = true;
    for (; n < 24 && nm[n]; ++n) { const unsigned char c = nm[n]; if (c < 0x20 || c >= 0x7f) { ok = false; break; } }
    if (!ok || n < 2) return false;
    pid_out = pid; name_out.assign(nm, n);
    return true;
}


// Anchor header validators (ref Self-check rules): PlayerArray header (ptr@+8, stride@+0x10 == 0x370,
// count@+0x14 == 0x20) and master table header (ptr@+8 heap, stride@+0x10 == 0x150, count@+0x14 == 0x2000).
struct TableHeader { std::uint64_t ptr = 0; std::uint32_t stride = 0, count = 0; };
inline bool validate_table_header(const std::uint8_t *h, std::size_t len, TableHeader &out,
                                  std::uint32_t expect_stride, std::uint32_t expect_count) {
    if (!h || len < 0x18) return false;
    std::uint64_t ptr = 0; std::uint32_t stride = 0, count = 0;
    std::memcpy(&ptr, h + 8, 8); std::memcpy(&stride, h + 0x10, 4); std::memcpy(&count, h + 0x14, 4);
    if (ptr < 0x100000000ULL || stride < 0x10 || stride > 0x1000 || !count || count > 0x4000) return false;
    if (expect_stride && stride != expect_stride) return false;
    if (expect_count && count != expect_count) return false;
    out = {ptr, stride, count};
    return true;
}
inline bool validate_player_array_header(const std::uint8_t *h, std::size_t len, TableHeader &out) {
    return validate_table_header(h, len, out, 0x370u, 0x20u);
}
inline bool validate_master_header(const std::uint8_t *h, std::size_t len, TableHeader &out) {
    return validate_table_header(h, len, out, 0x150u, 0x2000u);
}


// ref player/AI stat-table scan primitive: 0x3800-byte chunk with dword 0x778 at +0x6C8 and the
// player key (0x8000000000000000|pid) somewhere inside; budgeted per call (ref "Wide AI stat search"
// / player stat table signature).  Returns true and sets found_base when a matching chunk is found.
template <class Reader>
inline bool scan_stat_table(Reader &&read_at, std::uint64_t lo, std::uint64_t hi, std::uint64_t key,
                            std::uint64_t &cursor, std::size_t budget_bytes, std::uint64_t &found_base) {
    constexpr std::uint64_t chunk = 0x3800ULL;
    if (cursor < lo || cursor > hi) cursor = lo;
    std::size_t used = 0;
    std::uint8_t buf[0x3800];
    while (cursor + chunk <= hi && used < budget_bytes) {
        if (read_at(cursor, buf, sizeof buf)) {
            std::uint32_t sig = 0; std::memcpy(&sig, buf + 0x6C8, 4);
            if (sig == 0x778u) {
                for (std::size_t i = 0; i + 8 <= sizeof buf; i += 8) {
                    std::uint64_t q = 0; std::memcpy(&q, buf + i, 8);
                    if (q == key) { found_base = cursor; cursor += chunk; return true; }
                }
            }
        }
        cursor += chunk; used += chunk;
    }
    return false;
}


// Stat-block field decode (ref player/AI stat chunk): after scan_stat_table matches, the chunk
// holds health as a float in 0..1 at chunk+health_off and the downed flag byte at chunk+downed_off.
struct StatFields { float health = 0.f; bool health_valid = false; bool downed = false; bool downed_valid = false; };
inline StatFields decode_stat_fields(const std::uint8_t *chunk, std::size_t len, std::uint32_t health_off,
                                     std::uint32_t downed_off) {
    StatFields f;
    if (!chunk || len < 0x3800) return f;
    if (health_off + 4u <= len) {
        float h = 0.f; std::memcpy(&h, chunk + health_off, 4);
        if (std::isfinite(h) && h >= 0.f && h <= 1.0001f) { f.health = h; f.health_valid = true; }
    }
    if (downed_off && downed_off < len) { f.downed = chunk[downed_off] != 0; f.downed_valid = true; }
    return f;
}

} // namespace baseline::refcore
