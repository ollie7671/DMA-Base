#pragma once
// Marathon 249798 direct skeleton chain (read-only, acquisition thread only):
//   PlayerArray slot +0x90  -> SObject handle (descriptor id 0x80872, stride 0x150)
//   SObject +0x0C self handle, +0x4C skeleton component handle, +0xC0 entity quaternion
//   skeleton handle -> descriptor (id 0x209087a/0x209087b, stride 0x20, mask)
//     rawEntry = dataBase + stride * slot          (slot = handle & 0x1FFF)
//     backPtr  = u64 at rawEntry + 0x08
//     component = rawEntry - sign_extend_32(backPtr & mask)
//   component + 0x220 countA, +0x250 countB (pose base = component + 0x20:
//     pose + 0x200 -> component + 0x220, pose + 0x230 -> component + 0x250,
//     pose + 0x240 -> component + 0x260)
//   component + 0x260: count x 0x20-byte records [unit quat (4f)][local xyz (3f), 1.0]
//   world bone = PlayerArray root + qrot(SObject quat, local xyz)
// Live-verified 2026-12-20 (PID 7128, build 249798.26.12.10.2300.gol_retail.rc):
//   descriptor 972 pose entity  id 0x80872  stride 0x150 mask 0x0
//   descriptor 964 skeleton     id 0x209087a stride 0x20 mask 0xffffffff
//   descriptor 963 skeleton     id 0x209087b stride 0x20 mask 0xffffffff
//   slot 8 SObject 0x280cf892400 (self == pose handle), skeleton raw 0x280cfd21700,
//   backPtr 0xffffffffff6f5f10 -> component 0x280d062b7f0, count 40/40, bone 0 at the
//   root, bone 1 (head) at local z 1.662 -> world root.z + 1.66 with the SObject quat.
// Verified on standing, crouched and downed local rigs with 26 / 30 / 40 bones.
// The descriptor metadata is cached for one second and refreshed in one scatter batch of misses;
// failed descriptors are invalidated so they refresh on the next tick. Back-pointers, pose counts
// and all bone arrays are each fetched in one scatter stage per tick. The previous valid skeleton
// is reused per (array slot, SObject handle) when a tick's read fails transiently.
#include "baseline/core/memory.hpp"
#include "baseline/core/snapshot.hpp"
#include "baseline/games/player_array.hpp"
#include "baseline/games/ref_core.hpp"
#include "baseline/games/skeleton_scan.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace baseline::skeleton::direct {

inline constexpr std::uint64_t rva_handle_pool = 0x3659B6B0ULL; // [base+rva] -> pool object; [pool] -> descriptor table (pool+0x80)
inline constexpr std::uint32_t desc_rows = 0x400, desc_stride = 0x40;
inline constexpr std::uint32_t desc_off_base = 0x08, desc_off_stride = 0x30, desc_off_mask = 0x34, desc_off_id = 0x38;
inline constexpr std::uint32_t type_pose_entity = 0x80872; // SObject descriptor id (descriptor row 972)
inline constexpr std::uint32_t type_skeleton_a = 0x209087A, type_skeleton_b = 0x209087B; // skeleton component descriptor ids (rows 964 / 963)
inline constexpr std::uint32_t slot_off_pose_handle = 0x90; // PlayerArray slot -> SObject handle (0xffffffff = no live SObject)
inline constexpr std::uint32_t pose_desc_stride = 0x150, skel_desc_stride = 0x20;
inline constexpr std::uint32_t sobject_size = 0xD0; // bytes per SObject (quaternion at +0xC0)
inline constexpr std::uint32_t sobject_off_self = 0x0C, sobject_off_skeleton = 0x4C, sobject_off_quat = 0xC0;
inline constexpr std::uint32_t skel_entry_size = 0x20, skel_off_backptr = 0x08;
inline constexpr std::uint32_t pose_off_count_a = 0x220, pose_off_count_b = 0x250, pose_off_bones = 0x260, bone_stride = 0x20;
inline constexpr std::int64_t min_bones = 10, max_bones = 512;
inline constexpr double desc_refresh_ms = 1000.0;
inline constexpr double standing_height = 1.66, big_rig_height = 2.27;
inline constexpr std::uint64_t entity_id_base = 0x44520000ULL; // direct entity id = base + array slot

// Player identity: PlayerArray slot +0x18 (u32, duplicated at +0x28) is the player id
// (== ref /entities "player_id").  Player names live in a separate game-heap "name cluster"
// of 16 entries x 0x1C8 bytes: entry+0x08 magic 0xBEEF357F2486568B, entry+0x20 player id,
// entry+0x30 ASCII name.  Observed live (PID 30116) at 0x13209931140 (ref's names.cache
// stores cluster+8 and cluster+8+16*0x1C8).  Discovery is by the magic; the candidate is
// tried first and validated, names stay empty when it is not there.
inline constexpr std::uint32_t slot_off_player_id = 0x18;
inline constexpr std::uint64_t name_cluster_candidate = 0x13209931140ULL;
inline constexpr std::uint32_t name_entry_stride = 0x1C8, name_entry_count = 16;
inline constexpr std::uint32_t name_off_magic = 0x08, name_off_pid = 0x20, name_off_text = 0x30;
inline constexpr std::uint64_t name_magic = 0xBEEF357F2486568BULL; // example value; only the top 0xBEEF is fixed
inline constexpr std::uint16_t name_magic_prefix = 0xBEEF;       // low 48 bits are randomized per game session
inline constexpr double names_refresh_ms = 500.0;
// Observed name-cluster heap deltas below the handle-pool descriptor table (ref sessions):
// fast-path candidates tried before the multi-GiB sweep, so names resolve in a few small reads.
inline constexpr std::uint64_t name_cluster_deltas[] = {
    0x0C6CD820ULL, 0x323CDF40ULL, 0x4BB3DF40ULL, 0x18148DD40ULL};

// Local rig 14-joint tables (contract order: pelvis, chest, neck, head, l_sh, l_el, l_hand,
// r_sh, r_el, r_hand, l_knee, l_foot, r_knee, r_foot). Derived live from the standing idle
// pose of the 40/30/26-bone local rigs: the 26-bone rig is the 40-bone rig with 14 helper bones
// removed (indices 7 -> knee, 9 -> knee, 13/16 -> feet, 24/26 shoulders, 28/30 elbows, 33/35
// hands in the 40-bone numbering). The 30-bone rig keeps indices 0..19 identical to the 40-bone
// rig and its arm tail starts at 20 (elbows 20/21, hands 22/24).
//
// Head: local bone 1 (z ~ 1.66 with x ~ 0.2) is a FIXED standing-height marker - it does not
// animate (crouched live pose: pelvis 0.46 m, every body bone drops, bone 1 stays 1.66 m).  The
// animated head is the child of the neck: bone 14 for the 26/28/30-bone rigs (neck 13) and bone
// 21 for the 40-bone rig (neck 20); crouch pose: 0.91 m (26/28) / 0.9x m (40) vs neck 0.82 m.
inline std::array<int, 14> local_joint_index_for(std::int64_t count) {
    static constexpr std::array<int, 14> t26{2, 12, 13, 14, 16, 20, 22, 18, 21, 23, 7, 10, 8, 11};
    static constexpr std::array<int, 14> t30{2, 12, 13, 14, 16, 20, 22, 18, 21, 24, 7, 10, 8, 11};
    static constexpr std::array<int, 14> t40{2, 18, 20, 21, 24, 28, 33, 26, 30, 35, 7, 13, 9, 16};
    if (count == 26) return t26;
    if (count == 30) return t30;
    if (count == 40) return t40;
    if (count > 40) return t40;
    if (count > 26) return t30;
    return t26;
}
// Every actor resolved through PlayerArray is a player: the local rig bone count is only the
// character model (live 2026-12-20 lobby: six actors with local rigs 26/26/40/30/30/30, all
// human players, no AI in PlayerArray; the previous 26=Player / 30+40=AI rule mislabelled
// players as enemies).  Enemies/AI are not sourced from PlayerArray yet; the direct chain
// therefore labels every resolved actor as Player.
inline bool is_player_rig(std::int64_t) { return true; }

struct DescEntry {
    std::uint64_t base = 0;
    std::uint32_t stride = 0, mask = 0, id = 0;
    double ms = -1e9;
    bool ok = false;
};

struct State {
    std::uint64_t pool = 0, desc_table = 0;
    double meta_ms = -1e9;
    bool meta_ok = false;
    std::array<DescEntry, desc_rows> desc{};
    // Last good skeleton per PlayerArray slot, reused when a tick fails transiently for the same
    // SObject handle (no flicker / empty skeleton).
    std::array<Entity, player_array::slots> last{};
    std::array<std::uint32_t, player_array::slots> last_pose{};
    std::array<std::uint8_t, player_array::slots> last_valid{};
    std::vector<Entity> entities; // published by the feed this tick
    int ok = 0, fail = 0, reused = 0, rejected = 0, desc_refresh = 0;
    double step_ms = 0;
    // Player-name cluster (roster names): refreshed every names_refresh_ms.
    std::uint64_t name_cluster = 0, name_cluster_used = 0;
    bool names_ok = false;
    double names_ms = -1e9;
    std::size_t names_named = 0;
    std::size_t names_reads = 0; // cluster entries whose read succeeded (0..16)
    std::vector<std::pair<std::uint32_t, std::string>> names;
    // Dynamic name-cluster discovery (budgeted heap sweep when the hinted cluster misses).
    std::uint64_t names_scan = 0, names_scan_anchor = 0;
    bool names_scan_done = false;
    int names_scan_hits = 0;
    std::uint64_t names_fast_anchor = 0; // desc_table/pool anchor whose delta candidates were tried
    // Full-roster name sweep (ref Name sweep band): [roster-0x20000000, roster+0x08000000].
    std::uint64_t roster_ptr = 0, names_sweep = 0, names_sweep_anchor = 0;
    bool names_sweep_done = false;
    int names_sweep_added = 0;
    // ref stat-table health/shield (FUN_180184050 layout, ref_core.hpp): budgeted background probe of
    // the 9 fixed windows against the player's resolved object bases (pose SObject, pose component,
    // skeleton entry).  Values are only applied when the strict header + 48-byte template gate passes.
    struct StatValue { std::uint32_t pid = 0; float health = 0.f, shield = 0.f; double ms = -1e9; std::uint8_t base_idx = 0, window = 0; };
    std::vector<StatValue> stat_values;
    struct StatProbe { std::uint32_t pid = 0; std::uint8_t base_idx = 0, window = 0; bool done = false; double retry_ms = -1e9; };
    std::vector<StatProbe> stat_probes;
    int stat_hits = 0;
};

inline double now_ms() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

inline bool plausible_ptr(std::uint64_t p) { return p >= 0x10000ULL && p < 0x800000000000ULL; }

inline bool read_one(Backend &backend, Address address, std::uint32_t size, Read &out) {
    std::vector<Read> r;
    r.emplace_back(address, size);
    try {
        backend.read_many(r, Phase::Details);
    } catch (...) {
        return false;
    }
    if (!r[0].ok()) return false;
    out = std::move(r[0]);
    return true;
}

// Handle pool -> descriptor table pointer, refreshed once per second (two dependent 8-byte reads).
inline bool ensure_meta(Backend &backend, Address base, State &st, double now) {
    if (st.meta_ok && now - st.meta_ms < desc_refresh_ms) return true;
    st.meta_ms = now;
    st.meta_ok = false;
    Read r(0, 8);
    if (!read_one(backend, base + rva_handle_pool, 8, r)) return false;
    std::uint64_t pool = 0;
    std::memcpy(&pool, r.data.data(), 8);
    if (!plausible_ptr(pool)) return false;
    if (!read_one(backend, pool, 8, r)) return false;
    std::uint64_t dt = 0;
    std::memcpy(&dt, r.data.data(), 8);
    if (!plausible_ptr(dt)) return false;
    st.pool = pool;
    st.desc_table = dt;
    st.meta_ok = true;
    return true;
}

// Batch-refresh the descriptor rows that are cache misses or older than one second. Failed rows
// are invalidated (ms = -1e9) so they are retried on the next tick.
inline void ensure_rows(Backend &backend, State &st, const std::vector<std::uint32_t> &rows, double now) {
    std::vector<std::uint32_t> need;
    for (const auto row : rows) {
        if (row >= desc_rows) continue;
        const auto &e = st.desc[row];
        if (e.ok && now - e.ms < desc_refresh_ms) continue;
        if (std::find(need.begin(), need.end(), row) == need.end()) need.push_back(row);
    }
    if (need.empty()) return;
    std::vector<Read> rs;
    rs.reserve(need.size());
    for (const auto row : need) rs.emplace_back(st.desc_table + std::uint64_t(row) * desc_stride, desc_stride);
    bool called = true;
    try {
        backend.read_many(rs, Phase::Details);
    } catch (...) {
        called = false;
    }
    ++st.desc_refresh;
    for (std::size_t k = 0; k < need.size(); ++k) {
        auto &e = st.desc[need[k]];
        if (!called || k >= rs.size() || !rs[k].ok()) {
            e.ok = false;
            e.ms = -1e9;
            continue;
        }
        const auto *b = rs[k].data.data();
        // Descriptor header parsed through the shared ref core primitive (0x08 base, 0x30 stride, 0x38 id).
        const auto pd = refcore::parse_desc(b);
        const std::uint64_t bse = pd.base;
        e.base = pd.base;
        e.stride = pd.stride;
        std::memcpy(&e.mask, b + desc_off_mask, 4);
        e.id = pd.id;
        e.ms = now;
        e.ok = plausible_ptr(bse) && e.stride > 0 && e.stride <= 0x10000 &&
               bse + std::uint64_t(e.stride) * 0x2000ULL < 0x800000000000ULL;
    }
}

// Read the 16-entry player-name cluster at State::name_cluster into State::names.
inline void read_name_cluster(Backend &backend, State &st) {
    std::vector<Read> rs;
    rs.reserve(name_entry_count);
    for (std::uint32_t i = 0; i < name_entry_count; ++i)
        rs.emplace_back(st.name_cluster + std::uint64_t(i) * name_entry_stride, name_entry_stride);
    bool called = true;
    try {
        backend.read_many(rs, Phase::Details);
    } catch (...) {
        called = false;
    }
    st.names.clear();
    st.names_named = 0;
    st.names_reads = 0;
    for (std::uint32_t i = 0; called && i < name_entry_count && i < rs.size(); ++i) {
        if (!rs[i].ok() || rs[i].data.size() != name_entry_stride) continue;
        ++st.names_reads;
        const auto *e = rs[i].data.data();
        std::uint64_t magic = 0;
        std::memcpy(&magic, e + name_off_magic, 8);
        if ((magic >> 48) != name_magic_prefix) continue;
        std::uint32_t pid = 0;
        std::memcpy(&pid, e + name_off_pid, 4);
        char buf[48]{};
        std::memcpy(buf, e + name_off_text, sizeof(buf));
        std::string name;
        for (char ch : buf) {
            if (ch == '\0') break;
            const auto c = static_cast<unsigned char>(ch);
            if (c < 0x20 || c == 0x7f) { // allow UTF-8 bytes for non-ASCII player names
                name.clear();
                break;
            }
            name.push_back(ch);
            if (name.size() >= 32) break;
        }
        if (pid != 0 && !name.empty()) {
            st.names.emplace_back(pid, std::move(name));
            ++st.names_named;
        }
    }
    st.names_ok = st.names_named > 0;
}

// Refresh the player-name cluster (player_id -> ASCII display name). One read of 16 entries;
// entries are validated by the 64-bit magic and the name must be printable ASCII. Names stay
// empty (label fallback) when the cluster is not at the candidate address.
inline void ensure_names(Backend &backend, State &st, double now) {
    if (st.names_ok && now - st.names_ms < names_refresh_ms) return;
    st.names_ms = now;
    if (!st.name_cluster) st.name_cluster = name_cluster_candidate;
    if (st.name_cluster != st.name_cluster_used) { st.name_cluster_used = st.name_cluster; st.names_ok = false; st.names_ms = -1e9; }
    read_name_cluster(backend, st);
    const std::uint64_t anchor = st.desc_table ? st.desc_table : st.pool;
    // Fast path: try the observed heap deltas below the descriptor table once per session anchor.
    // A hit resolves names in 16 small reads instead of waiting for the multi-GiB sweep below.
    if (!st.names_ok && anchor && st.names_fast_anchor != anchor) {
        st.names_fast_anchor = anchor;
        for (const std::uint64_t delta : name_cluster_deltas) {
            if (anchor <= delta) continue;
            const std::uint64_t cand = anchor - delta;
            if (cand == st.name_cluster) continue;
            st.name_cluster = cand;
            st.name_cluster_used = cand;
            read_name_cluster(backend, st);
            if (st.names_ok) {
                st.names_scan = cand;
                st.names_scan_done = true;
                st.names_ms = now;
                break;
            }
        }
    }
    // Full-roster sweep: names outside the 16-entry cluster live elsewhere in the heap band
    // [roster-0x20000000 .. roster+0x08000000] (ref Name sweep).  Budgeted 128 KiB chunks,
    // 8 chunks (1 MiB) per tick so the sweep never stalls the frame (ref 8 ms budget pattern).
    if (st.roster_ptr) {
        const std::uint64_t rlo = st.roster_ptr - 0x20000000ULL, rhi = st.roster_ptr + 0x08000000ULL;
        if (st.names_sweep_anchor != st.roster_ptr) { st.names_sweep_anchor = st.roster_ptr; st.names_sweep = rlo; st.names_sweep_done = false; }
        if (!st.names_sweep_done) {
            constexpr std::uint64_t sc = 0x20000ULL;
            constexpr int sweep_budget = 8;
            for (int b = 0; b < sweep_budget && st.names_sweep < rhi; ++b) {
                Read r(st.names_sweep, static_cast<std::uint32_t>(std::min(sc, rhi - st.names_sweep)));
                if (read_one(backend, r.address, r.size, r)) {
                    const std::uint8_t *w = r.data.data(); const std::size_t n = r.data.size();
                    for (std::size_t i = 8; i + 8 <= n; i += 4) {
                        std::uint64_t q = 0; std::memcpy(&q, w + i, 8);
                        if ((q >> 48) != 0xBEEF) continue;
                        const std::size_t e = i - 8;
                        if (e + 0x48 > n) continue;
                        std::uint32_t pid = 0; std::memcpy(&pid, w + e + name_off_pid, 4);
                        if (!pid) continue;
                        char nmb[25]{}; std::memcpy(nmb, w + e + name_off_text, 24);
                        std::size_t len = 0; bool okn = true;
                        for (; len < 24 && nmb[len]; ++len) { const unsigned char c = nmb[len]; if (c < 0x20 || c >= 0x7f) { okn = false; break; } }
                        if (!okn || len < 2) continue;
                        bool have = false;
                        for (const auto &kv : st.names) if (kv.first == pid) { have = true; break; }
                        if (!have && st.names.size() < 256) { st.names.emplace_back(pid, std::string(nmb, len)); ++st.names_named; ++st.names_sweep_added; st.names_ok = true; }
                    }
                }
                st.names_sweep += sc;
            }
            if (st.names_sweep >= rhi) st.names_sweep_done = true;
        }
    }
    if (st.names_ok) return;
    // Dynamic finder: the roster name cluster (16 x 0x1C8 entries, magic prefix 0xBEEF at entry+0x08,
    // printable name at entry+0x30) lives in a heap region roughly 0.4..1.5 GB below the handle-pool
    // descriptor table.  Sweep that window in 128 KiB chunks (1 MiB per tick) until the stride-0x1C8
    // pattern is found, then point name_cluster at it.
    if (!anchor) return;
    // Observed cluster offsets from the descriptor table: dt-0x0C6CD820 (compact heap), dt-0x323CDF40,
    // dt-0x4BB3DF40 -> sweep dt-0x60000000 .. dt+0x08000000 (1.6 GiB).
    const std::uint64_t lo = anchor - 0x60000000ULL, hi = anchor + 0x08000000ULL;
    if (st.names_scan_anchor != anchor) { st.names_scan_anchor = anchor; st.names_scan = lo; st.names_scan_done = false; }
    if (st.names_scan_done) return;
    constexpr std::uint64_t chunk = 0x20000ULL; // 128 KiB: scatter preps this size reliably (2 MiB preps failed silently)
    for (int budget = 0; budget < 8 && st.names_scan < hi; ++budget) {
        Read r(st.names_scan, static_cast<std::uint32_t>(std::min(chunk, hi - st.names_scan)));
        if (!read_one(backend, r.address, r.size, r)) { st.names_scan += chunk; continue; }
        const std::uint8_t *w = r.data.data(); const std::size_t n = r.data.size();
        std::uint64_t found = 0;
        for (std::size_t i = 8; i + 8 <= n && !found; i += 4) {
            std::uint64_t q = 0; std::memcpy(&q, w + i, 8);
            if ((q >> 48) != 0xBEEF) continue;
            const std::size_t entry = i - 8;
            if (entry + 0x1C8 + 16 > n) continue;
            std::uint64_t q2 = 0; std::memcpy(&q2, w + entry + 0x1C8 + 8, 8);
            if ((q2 >> 48) != 0xBEEF) continue;
            char nm[25]{}; std::memcpy(nm, w + entry + 0x30, 24);
            std::size_t len = 0; bool ok = true;
            for (; len < 24 && nm[len]; ++len) { const unsigned char c = nm[len]; if (c < 0x20 || c >= 0x7f) { ok = false; break; } }
            if (!ok || len < 2 || len > 24) continue;
            found = r.address + entry;
        }
        if (found) {
            // The sweep can land on any entry of the contiguous 16-entry cluster: walk back to the first.
            for (int k = 0; k < static_cast<int>(name_entry_count) - 1 && found > name_entry_stride; ++k) {
                Read pr(found - name_entry_stride, 0x50); // entry header + magic(+8) + pid(+0x20) + 24-byte name(+0x30..0x47)
                if (!read_one(backend, pr.address, pr.size, pr)) break;
                std::uint64_t m = 0; std::memcpy(&m, pr.data.data() + 8, 8);
                if ((m >> 48) != 0xBEEF) break;
                const char *nm = reinterpret_cast<const char *>(pr.data.data() + 0x30);
                std::size_t len = 0; bool okn = true;
                for (; len < 24 && nm[len]; ++len) { const unsigned char c = nm[len]; if (c < 0x20 || c >= 0x7f) { okn = false; break; } }
                if (!okn || len < 1) break;
                found -= name_entry_stride;
            }
            st.name_cluster = found; st.name_cluster_used = found; st.names_scan = found; st.names_scan_done = true;
            ++st.names_scan_hits; st.names_ms = -1e9; st.names_ok = false;
            return;
        }
        st.names_scan += chunk;
    }
    if (st.names_scan >= hi) st.names_scan_done = true;
}

inline const std::string *lookup_name(const State &st, std::uint32_t pid) {
    for (const auto &kv : st.names)
        if (kv.first == pid) return &kv.second;
    return nullptr;
}

inline const State::StatValue *lookup_stat(const State &st, std::uint32_t pid) {
    if (!pid) return nullptr;
    for (const auto &v : st.stat_values)
        if (v.pid == pid) return &v;
    return nullptr;
}

struct StatTarget { std::uint32_t pid = 0; std::uint64_t bases[3]{}; };
inline constexpr double stats_refresh_ms = 500.0;
inline constexpr double stats_retry_ms = 5000.0;
inline constexpr int stat_windows_per_tick = 3; // <= 48 KiB of reads per tick (ref budget pattern)

// Budgeted ref stat-table probe (ref_core::scan_stat_window): tries the 9 windows 0x2F00+k*0x3000 on
// each candidate base until the strict header + 48-byte template + [-0.001, 1.001] gate passes.
// Health/shield stay at the default 100 HP until a hit, so a wrong base candidate is harmless.
inline void ensure_stats(Backend &backend, State &st, const std::vector<StatTarget> &targets, double now) {
    int budget = stat_windows_per_tick;
    auto read_window = [&](std::uint64_t addr, refcore::StatTableHit &hit) {
        if (!plausible_ptr(addr)) return false;
        Read r(addr, refcore::stat_window_size);
        if (!read_one(backend, r.address, r.size, r) || r.data.size() != refcore::stat_window_size) return false;
        return refcore::scan_stat_window(r.data.data(), r.data.size(), hit);
    };
    // Refresh resolved values once they are older than stats_refresh_ms (same read budget).
    for (auto &sv : st.stat_values) {
        if (now - sv.ms < stats_refresh_ms) continue;
        if (budget <= 0) break;
        const StatTarget *t = nullptr;
        for (const auto &tt : targets) if (tt.pid == sv.pid) { t = &tt; break; }
        if (!t) continue;
        --budget;
        refcore::StatTableHit hit;
        const std::uint64_t base = t->bases[sv.base_idx];
        const std::uint32_t win = refcore::stat_window_first + sv.window * refcore::stat_window_step;
        if (!base || !read_window(base + win, hit)) { sv.ms = now; continue; }
        sv.health = hit.health; sv.shield = hit.shield; sv.ms = now;
    }
    for (bool again = true; again && budget > 0;) {
        again = false;
        for (const auto &t : targets) {
            if (budget <= 0) break;
            if (!t.pid || lookup_stat(st, t.pid)) continue;
            State::StatProbe *p = nullptr;
            for (auto &pp : st.stat_probes) if (pp.pid == t.pid) { p = &pp; break; }
            if (!p) { st.stat_probes.push_back(State::StatProbe{t.pid}); p = &st.stat_probes.back(); }
            if (p->done) {
                if (now - p->retry_ms < stats_retry_ms) continue;
                p->done = false; p->base_idx = 0; p->window = 0;
            }
            while (p->base_idx < 3 && !t.bases[p->base_idx]) { ++p->base_idx; p->window = 0; }
            if (p->base_idx >= 3) { p->done = true; p->retry_ms = now; continue; }
            again = true;
            const std::uint64_t base = t.bases[p->base_idx];
            const std::uint32_t win = refcore::stat_window_first + p->window * refcore::stat_window_step;
            refcore::StatTableHit hit;
            --budget;
            if (read_window(base + win, hit)) {
                st.stat_values.push_back(State::StatValue{t.pid, hit.health, hit.shield, now, p->base_idx, p->window});
                p->done = true;
                ++st.stat_hits;
                continue;
            }
            if (++p->window >= refcore::stat_window_count) { p->window = 0; ++p->base_idx; }
            if (p->base_idx >= 3) { p->done = true; p->retry_ms = now; }
        }
    }
}

inline Vec3 qrot(const float q[4], const float p[3]) {
    const double x = q[0], y = q[1], z = q[2], w = q[3];
    const double vx = p[0], vy = p[1], vz = p[2];
    const double tx = 2.0 * (y * vz - z * vy);
    const double ty = 2.0 * (z * vx - x * vz);
    const double tz = 2.0 * (x * vy - y * vx);
    return {vx + w * tx + (y * tz - z * ty), vy + w * ty + (z * tx - x * tz), vz + w * tz + (x * ty - y * tx)};
}

inline bool valid_quat(const float q[4]) {
    if (!std::isfinite(q[0]) || !std::isfinite(q[1]) || !std::isfinite(q[2]) || !std::isfinite(q[3])) return false;
    const double n = double(q[0]) * q[0] + double(q[1]) * q[1] + double(q[2]) * q[2] + double(q[3]) * q[3];
    return n > 0.90 && n < 1.10;
}

// One tick of the direct chain: SObject -> skeleton component -> pose counts -> bone arrays ->
// world joints -> 14-joint entities (one per live PlayerArray actor with a valid skeleton).
// Returns the number of freshly read rigs; st.entities also carries reused last-good skeletons.
inline int step(Backend &backend, Address base, const player_array::State &arr, State &st) {
    const auto t0 = std::chrono::steady_clock::now();
    struct Timer {
        State &s;
        std::chrono::steady_clock::time_point t;
        ~Timer() { s.step_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); }
    } timer{st, t0};
    st.entities.clear();
    st.ok = st.fail = st.reused = st.rejected = 0;
    const auto &raw = arr.raw;
    if (raw.size() != std::size_t(player_array::stride) * player_array::slots) return 0;
    const double now = now_ms();
    if (!ensure_meta(backend, base, st, now)) return 0;

    struct Item {
        std::size_t slot;
        int index;
        float root[3];
        std::uint32_t pose;
        std::uint32_t pid;
        bool team;
        std::uint32_t team_id;
    };
    std::uint32_t local_team = 0;
    bool have_local_team = false;
    for (const auto &pl : arr.players)
        if (pl.local) {
            local_team = pl.team;
            have_local_team = true;
            break;
        }
    std::vector<Item> items;
    for (std::size_t i = 0; i < arr.players.size(); ++i) {
        const auto &p = arr.players[i];
        if (p.local || p.index < 0 || p.index >= static_cast<int>(player_array::slots)) continue;
        const auto *row = raw.data() + std::size_t(p.index) * player_array::stride;
        std::uint32_t pose = 0, pid = 0;
        std::memcpy(&pose, row + slot_off_pose_handle, 4);
        std::memcpy(&pid, row + slot_off_player_id, 4);
        if (pose == 0 || pose == 0xffffffffu) continue;
        items.push_back({i, p.index, {p.pos[0], p.pos[1], p.pos[2]}, pose, pid, have_local_team && p.team == local_team, p.team});
    }
    if (items.empty()) return 0;
    ensure_names(backend, st, now);

    // Transient failure of a slot whose SObject handle is unchanged: reuse the last good skeleton,
    // re-anchored to the fresh PlayerArray root (no flicker / empty skeleton).
    auto reuse_last = [&]() {
        for (const auto &it : items) {
            bool resolved = false;
            const std::uint64_t id = entity_id_base + static_cast<std::uint64_t>(it.index & 0xFFFF);
            for (const auto &e : st.entities)
                if (e.id == id) {
                    resolved = true;
                    break;
                }
            if (resolved) continue;
            if (it.index < 0 || it.index >= static_cast<int>(player_array::slots)) continue;
            const std::size_t si = static_cast<std::size_t>(it.index);
            if (!st.last_valid[si] || st.last_pose[si] != it.pose) {
                ++st.fail;
                continue;
            }
            Entity e = st.last[si];
            const double dx = double(it.root[0]) - e.feet.x, dy = double(it.root[1]) - e.feet.y,
                         dz = double(it.root[2]) - e.feet.z;
            const double h = e.head.z - e.feet.z;
            for (auto &b : e.bones) {
                b.x += dx;
                b.y += dy;
                b.z += dz;
            }
            e.feet = baseline::Vec3{double(it.root[0]), double(it.root[1]), double(it.root[2])};
            e.head = baseline::Vec3{e.feet.x, e.feet.y, e.feet.z + h};
            st.entities.push_back(e);
            ++st.reused;
        }
    };

    // Stage 0: descriptor rows of the SObjects (cache misses / 1 s refresh in one scatter batch).
    std::vector<std::uint32_t> rows;
    rows.reserve(items.size());
    for (const auto &it : items) rows.push_back((it.pose >> 13) & 0x3FFu);
    ensure_rows(backend, st, rows, now);

    struct Cand {
        int index;
        float root[3];
        std::uint32_t pose;
        std::uint32_t pid;
        bool team;
        std::uint32_t team_id;
        float quat[4];
        std::uint32_t skh;
        std::uint64_t raw_skel; // dataBase + stride * slot
        std::uint64_t so_addr;  // pose SObject address (stat-table base candidate)
        std::uint32_t mask;
        std::uint64_t comp;
        std::int64_t count;
    };
    std::vector<Cand> cands;

    // Stage A: SObject fields (self handle, skeleton handle, entity quaternion) in one scatter.
    {
        struct SoItem {
            const Item *it;
            std::uint64_t addr;
            std::uint32_t stride;
            std::size_t cand_slot;
        };
        std::vector<SoItem> so;
        for (const auto &it : items) {
            const auto &d = st.desc[(it.pose >> 13) & 0x3FFu];
            if (!d.ok || d.id != type_pose_entity || d.stride != pose_desc_stride) continue;
            so.push_back({&it, d.base + std::uint64_t(it.pose & 0x1FFFu) * d.stride, d.stride, 0});
        }
        if (!so.empty()) {
            std::vector<Read> rs;
            rs.reserve(so.size());
            for (const auto &s : so) rs.emplace_back(s.addr, sobject_size);
            bool called = true;
            try {
                backend.read_many(rs, Phase::Details);
            } catch (...) {
                called = false;
            }
            std::vector<std::uint32_t> skel_rows;
            for (std::size_t k = 0; k < so.size(); ++k) {
                if (!called || k >= rs.size() || !rs[k].ok()) {
                    ++st.rejected;
                    continue;
                }
                const auto *b = rs[k].data.data();
                std::uint32_t self = 0, skh = 0;
                float q[4];
                std::memcpy(&self, b + sobject_off_self, 4);
                std::memcpy(&skh, b + sobject_off_skeleton, 4);
                std::memcpy(q, b + sobject_off_quat, 16);
                if (self != so[k].it->pose || skh == 0 || skh == 0xffffffffu || !valid_quat(q)) {
                    ++st.rejected;
                    continue;
                }
                Cand c{};
                c.index = so[k].it->index;
                std::memcpy(c.root, so[k].it->root, 12);
                c.pose = so[k].it->pose;
                c.pid = so[k].it->pid;
                c.team = so[k].it->team;
                c.team_id = so[k].it->team_id;
                std::memcpy(c.quat, q, 16);
                c.skh = skh;
                c.so_addr = so[k].addr;
                cands.push_back(c);
                skel_rows.push_back((skh >> 13) & 0x3FFu);
            }
            // Stage 1: descriptor rows of the skeleton components (same cache refresh batch).
            ensure_rows(backend, st, skel_rows, now);
            std::vector<Cand> valid;
            valid.reserve(cands.size());
            for (auto &c : cands) {
                const auto &d = st.desc[(c.skh >> 13) & 0x3FFu];
                if (!d.ok || (d.id != type_skeleton_a && d.id != type_skeleton_b) || d.stride != skel_desc_stride) {
                    ++st.rejected;
                    continue;
                }
                c.raw_skel = d.base + std::uint64_t(c.skh & 0x1FFFu) * d.stride;
                c.mask = d.mask;
                valid.push_back(c);
            }
            cands.swap(valid);
        }
    }
    if (cands.empty()) {
        reuse_last();
        return 0;
    }

    // Stage B: back-pointers of all skeleton handle entries in one scatter.
    {
        std::vector<Read> rs;
        rs.reserve(cands.size());
        for (const auto &c : cands) rs.emplace_back(c.raw_skel, skel_entry_size);
        bool called = true;
        try {
            backend.read_many(rs, Phase::Details);
        } catch (...) {
            called = false;
        }
        std::vector<Cand> valid;
        valid.reserve(cands.size());
        for (std::size_t k = 0; k < cands.size(); ++k) {
            if (!called || k >= rs.size() || !rs[k].ok()) {
                ++st.rejected;
                continue;
            }
            std::uint64_t bp = 0;
            std::memcpy(&bp, rs[k].data.data() + skel_off_backptr, 8);
            const std::int32_t off = static_cast<std::int32_t>(static_cast<std::uint32_t>(bp & cands[k].mask));
            const std::uint64_t comp = cands[k].raw_skel - static_cast<std::uint64_t>(static_cast<std::int64_t>(off));
            if (!plausible_ptr(comp)) {
                ++st.rejected;
                continue;
            }
            cands[k].comp = comp;
            valid.push_back(cands[k]);
        }
        cands.swap(valid);
    }
    if (cands.empty()) {
        reuse_last();
        return 0;
    }

    // Stage C: pose counts (+0x220 countA, +0x250 countB; first sane value in 1..512 wins).
    {
        std::vector<Read> rs;
        rs.reserve(cands.size() * 2);
        for (const auto &c : cands) {
            rs.emplace_back(c.comp + pose_off_count_a, 4u);
            rs.emplace_back(c.comp + pose_off_count_b, 4u);
        }
        bool called = true;
        try {
            backend.read_many(rs, Phase::Details);
        } catch (...) {
            called = false;
        }
        std::vector<Cand> valid;
        valid.reserve(cands.size());
        for (std::size_t k = 0; k < cands.size(); ++k) {
            if (!called || k * 2 + 1 >= rs.size() || (!rs[k * 2].ok() && !rs[k * 2 + 1].ok())) {
                ++st.rejected;
                continue;
            }
            std::uint32_t a = 0, b = 0;
            if (rs[k * 2].ok()) std::memcpy(&a, rs[k * 2].data.data(), 4);
            if (rs[k * 2 + 1].ok()) std::memcpy(&b, rs[k * 2 + 1].data.data(), 4);
            std::int64_t n = 0;
            if (a >= static_cast<std::uint32_t>(min_bones) && a <= static_cast<std::uint32_t>(max_bones)) n = a;
            else if (b >= static_cast<std::uint32_t>(min_bones) && b <= static_cast<std::uint32_t>(max_bones)) n = b;
            if (n <= 0) {
                ++st.rejected;
                continue;
            }
            cands[k].count = n;
            valid.push_back(cands[k]);
        }
        cands.swap(valid);
    }
    if (cands.empty()) {
        reuse_last();
        return 0;
    }

    // ref stat-table probe (health/shield): budgeted per tick against the player's object bases.
    {
        std::vector<StatTarget> stat_targets;
        stat_targets.reserve(cands.size());
        for (const auto &c : cands) stat_targets.push_back(StatTarget{c.pid, {c.so_addr, c.comp, c.raw_skel}});
        ensure_stats(backend, st, stat_targets, now);
    }

    // Stage D: all bone arrays in one scatter stage.
    {
        std::vector<Read> rs;
        rs.reserve(cands.size());
        for (const auto &c : cands) rs.emplace_back(c.comp + pose_off_bones, static_cast<std::uint32_t>(c.count) * bone_stride);
        bool called = true;
        try {
            backend.read_many(rs, Phase::Details);
        } catch (...) {
            called = false;
        }
        for (std::size_t k = 0; k < cands.size(); ++k) {
            const auto &c = cands[k];
            if (!called || k >= rs.size() || !rs[k].ok() || rs[k].data.size() != std::size_t(c.count) * bone_stride) {
                ++st.rejected;
                continue;
            }
            const auto *bones = rs[k].data.data();
            // Validate all records: finite local position, sane quaternion norm.
            float zmin = 1e9f, zmax = -1e9f;
            bool ok_rig = true;
            for (std::int64_t i = 0; i < c.count; ++i) {
                float q[4], p[4];
                std::memcpy(q, bones + std::size_t(i) * bone_stride, 16);
                std::memcpy(p, bones + std::size_t(i) * bone_stride + 16, 16);
                if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2]) ||
                    std::fabs(p[0]) > 4.f || std::fabs(p[1]) > 4.f || std::fabs(p[2]) > 4.f || !valid_quat(q)) {
                    ok_rig = false;
                    break;
                }
                zmin = std::min(zmin, p[2]);
                zmax = std::max(zmax, p[2]);
            }
            if (!ok_rig || zmin < -0.5f || zmax < 1.2f || zmax > 2.6f) {
                ++st.rejected;
                continue;
            }
            const auto map = local_joint_index_for(c.count);
            std::array<Vec3, 14> joints{};
            bool joints_ok = true;
            for (std::size_t j = 0; j < 14; ++j) {
                const int bi = map[j];
                if (bi < 0 || bi >= c.count) {
                    joints_ok = false;
                    break;
                }
                float p[4];
                std::memcpy(p, bones + std::size_t(bi) * bone_stride + 16, 16);
                const Vec3 r = qrot(c.quat, p);
                joints[j] = Vec3{double(c.root[0]) + r.x, double(c.root[1]) + r.y, double(c.root[2]) + r.z};
            }
            if (!joints_ok) {
                ++st.rejected;
                continue;
            }
            const bool player = is_player_rig(c.count);
            Entity e;
            e.id = entity_id_base + static_cast<std::uint64_t>(c.index & 0xFFFF);
            e.kind = player ? EntityKind::Player : EntityKind::AI;
            e.label = player ? "player" : "ai";
            e.team = player && c.team;
            e.team_id = player ? c.team_id : 0;
            if (const auto *nm = lookup_name(st, c.pid)) e.name = *nm;
            e.health = 100.f;
            e.shield = 0.f;
            if (const auto *sv = lookup_stat(st, c.pid)) {
                e.health = std::clamp(sv->health, 0.f, 1.f) * 100.f;
                e.shield = std::clamp(sv->shield, 0.f, 1.f);
            }
            e.rig_bones = static_cast<std::uint16_t>(c.count);
            e.bones.reserve(14);
            for (std::size_t j = 0; j < 14; ++j)
                e.bones.push_back(baseline::Vec3{joints[j].x, joints[j].y, joints[j].z});
            const double h = zmax > 1.9f ? big_rig_height : standing_height;
            e.feet = baseline::Vec3{double(c.root[0]), double(c.root[1]), double(c.root[2])};
            e.head = baseline::Vec3{e.feet.x, e.feet.y, e.feet.z + h};
            // Box top follows the actual head joint: the box stops at the head bone location
            // (crouched / leaning characters are no longer drawn at a fixed standing height).
            if (std::isfinite(joints[3].x) && std::isfinite(joints[3].y) && std::isfinite(joints[3].z))
                e.head = baseline::Vec3{joints[3].x, joints[3].y, joints[3].z};
            st.entities.push_back(e);
            if (c.index >= 0 && c.index < static_cast<int>(player_array::slots)) {
                st.last[static_cast<std::size_t>(c.index)] = e;
                st.last_pose[static_cast<std::size_t>(c.index)] = c.pose;
                st.last_valid[static_cast<std::size_t>(c.index)] = 1;
            }
            ++st.ok;
        }
    }
    reuse_last();
    return st.ok;
}

} // namespace baseline::skeleton::direct
