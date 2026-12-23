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
inline bool identity_w(const float v[4]) { return std::isfinite(v[3]) && std::fabs(v[3] - 1.0f) <= 1e-3f; } // live zero-pos records use 0.99999988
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


// ---------------------------------------------------------------------------
// Exact ref stat-table search (ref payload FUN_180184050 "Wide AI stat search",
// ref_payload_new.dll VA 0x180184050; caller FUN_180193f70, health-layout caller FUN_1801b1e20).
// ref reads 0x4000-byte windows at entity_base + (0x2F00 + k*0x3000), k = 0..8 (9 windows).
// Inside a window it scans s = 0..0x3768 step 4 for a stat header + 0x30-byte template:
//   dword[s+0x00] == 1, dword[s+0x04] == 0, dword[s+0x08] == 0xE00, dword[s+0x0C] == 0
//   dword[s+0x30..s+0x3C] == 0xFFFFFFFF (4 dwords)
//   memcmp(window + s + 0x40, stat_sig30, 0x30) == 0   (template at payload RVA 0x4A1260)
// The reported stat-table offset ("stat table +0x%X" in ref's log) is window + s + 0x40.
// Health float = window[s+0x40+0x770], shield float = window[s+0x40+0x850].
// Accepted only when both are finite and in [-0.001, 1.001] (payload DAT_1803de8e0=0xba83126f,
// DAT_1804a3738=0x3f8020c5); the first valid candidate wins and is returned as low u32.
// Registers: ref logs this once per entity as "Wide AI stat search key=... entity=... chunks=...
// reflected=+0x.. base=0x.. candidates=.. chosen=+0x.." and "  stat table +0x%X health=%.4f shield=%.4f".
inline constexpr std::uint32_t stat_window_first = 0x2F00u;
inline constexpr std::uint32_t stat_window_step  = 0x3000u;
inline constexpr std::uint32_t stat_window_size  = 0x4000u;
inline constexpr std::uint32_t stat_window_count = 9u;     // 0x2F00 .. 0x1AF00
inline constexpr std::uint32_t stat_sig_off      = 0x40u;  // 48-byte signature inside the header block
inline constexpr std::uint32_t stat_scan_last    = 0x3768u; // s+0x40+0x850+4 must stay inside 0x4000
inline constexpr std::uint32_t stat_health_delta = 0x770u; // health = stat_off + 0x770
inline constexpr std::uint32_t stat_shield_delta = 0x850u; // shield = stat_off + 0x850
inline constexpr float stat_value_min = -0.001f, stat_value_max = 1.001f;
inline constexpr std::uint32_t stat_sig30[12] = {
    0u, 0u, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu,
    0u, 0u, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu};

struct StatTableHit { bool found = false; std::uint64_t offset = 0; float health = 0.f, shield = 0.f; };

inline bool stat_header_ok(const std::uint8_t *p) {
    if (!p) return false;
    std::uint32_t d[4], t[4];
    std::memcpy(d, p, 16); std::memcpy(t, p + 0x30, 16);
    return d[0] == 1u && d[1] == 0u && d[2] == 0xE00u && d[3] == 0u &&
           t[0] == 0xFFFFFFFFu && t[1] == 0xFFFFFFFFu && t[2] == 0xFFFFFFFFu && t[3] == 0xFFFFFFFFu;
}
inline bool stat_sig_ok(const std::uint8_t *p) { return p && std::memcmp(p, stat_sig30, sizeof stat_sig30) == 0; }
inline bool stat_value_ok(float v) {
    std::uint32_t bits = 0; std::memcpy(&bits, &v, 4);
    if ((bits & 0x7F800000u) == 0x7F800000u) return false; // Inf/NaN
    return v >= stat_value_min && v <= stat_value_max;
}

// Validate a 0x4000-byte stat window (exposed for tests / offline replay).  On success hit.offset is
// the signature offset relative to the window and hit.health/hit.shield hold the decoded values.
inline bool scan_stat_window(const std::uint8_t *buf, std::size_t len, StatTableHit &hit) {
    hit = {};
    if (!buf || len != stat_window_size) return false;
    for (std::uint32_t s = 0; s <= stat_scan_last; s += 4) {
        if (!stat_header_ok(buf + s) || !stat_sig_ok(buf + s + stat_sig_off)) continue;
        float h = 0.f, sh = 0.f;
        std::memcpy(&h, buf + s + stat_sig_off + stat_health_delta, 4);
        std::memcpy(&sh, buf + s + stat_sig_off + stat_shield_delta, 4);
        if (!stat_value_ok(h) || !stat_value_ok(sh)) continue;
        hit.found = true; hit.offset = s + stat_sig_off; hit.health = h; hit.shield = sh;
        return true;
    }
    return false;
}

// ref "Wide AI stat search": probe the 9 fixed windows of an entity stat buffer through the reader;
// the first window containing a validated stat block wins.  On success offset = absolute offset in
// the entity buffer of the 0x30-byte signature (health at offset+0x770, shield at offset+0x850).
template <class Reader>
inline StatTableHit find_stat_table(Reader &&read_at, std::uint64_t entity_base) {
    for (std::uint32_t k = 0; k < stat_window_count; ++k) {
        const std::uint32_t win = stat_window_first + k * stat_window_step;
        std::uint8_t buf[stat_window_size];
        if (!read_at(entity_base + win, buf, stat_window_size)) continue;
        StatTableHit local;
        if (scan_stat_window(buf, sizeof buf, local)) {
            local.offset += win;
            return local;
        }
    }
    return {};
}

} // namespace baseline::refcore
