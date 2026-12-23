#pragma once
// Loot / item ESP reader.  OFFLINE-DESIGNED from ref's payload decompile + capture ground truth
// (NOT yet live-verified - the FPGA was held by ref while this was written).
//
// Reverse-engineered chain (ref FUN_1801a4990 master scan, FUN_1801834e0 position lane finder,
// FUN_180187240 position decrypt):
//   master table header RVA 0x34600F20: ptr@+0x08, stride@+0x10 (0x150), count@+0x14 (0x2000)
//   record +0x08  u8  kind / pool_kind: 9, 13 and 19 are loot/container rows (mask 0x82200)
//   record +0x4C  u32 handle (cache key)
//   position lane is DYNAMIC: a 16-byte XOR-encrypted float4 (w == 1.0f sentinel) at an unknown
//   offset plus a u32 key-stub RVA at an unknown offset.  The lane is re-discovered by the same
//   sentinel scan ref uses (stub offset holds a plausible code RVA in every sampled record;
//   cipher offset decrypts with the evaluated key to w == 1.0f and plausible xyz), so game
//   updates that move the lane are handled automatically.
//   def hash / item id: ref resolves these through its entity cache + loadout-field scan; here
//   the record words are matched against the ref loot tables (loot_tables.hpp, lifted from the
//   payload .data): a 4-byte word found in loot_defs => container/object name, category, tier;
//   otherwise a u16 word in the +0xC0..0xCF field blob found in loot_items => loose item.
//   Anything unmatched is shown as "Loot"/"Container"/"World object" by pool_kind.
// Discovery walks rec_slice records per tick round-robin over the 0x2000 master pool slots.
#include "baseline/games/direct_skeleton.hpp"
#include "baseline/games/loot_tables.hpp"
#include "baseline/games/loot_names.hpp"
#include "baseline/games/ref_core.hpp"
#include "baseline/games/ref_container_tags.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace baseline::skeleton::item {

inline constexpr std::uint32_t rva_master_header = 0x34600F20u;
inline constexpr std::uint32_t master_stride = 0x150u, master_slots = 0x2000u;
inline constexpr std::uint32_t off_kind = 0x08u, off_handle = 0x4Cu;
inline constexpr std::uint32_t rec_slice = 192u;          // master records scanned per tick
inline constexpr double track_timeout_ms = 6000.0;
inline constexpr double header_refresh_ms = 1000.0, lane_retry_ms = 2000.0;
inline constexpr std::uint64_t loot_entity_id_base = 0x4C4F4F5400000000ULL; // "LOOT"

inline bool loot_kind(std::uint8_t k) { return k == 9 || k == 13 || k == 19; }

inline std::uint32_t u32(const std::uint8_t *p, std::size_t off) {
    std::uint32_t v;
    std::memcpy(&v, p + off, 4);
    return v;
}
inline std::uint16_t u16(const std::uint8_t *p, std::size_t off) {
    std::uint16_t v;
    std::memcpy(&v, p + off, 2);
    return v;
}

inline bool plausible_pos(float x, float y, float z) {
    return std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && std::abs(x) < 5000.f &&
           std::abs(y) < 5000.f && std::abs(z) < 2000.f;
}

// XOR-decrypt the 16-byte position lane: key repeated twice, w must be the 1.0f sentinel.
inline bool decrypt_lane(const std::uint8_t *rec, std::uint32_t cipher, std::uint64_t key, float out[3]) {
    if (cipher + 16 > master_stride) return false;
    float v[3];
    if (!refcore::decrypt_position(rec + cipher, key, v)) return false;
    if (!plausible_pos(v[0], v[1], v[2])) return false;
    out[0] = v[0]; out[1] = v[1]; out[2] = v[2];
    return true;
}

struct Lane {
    bool ok = false;
    std::uint32_t cipher = 0, stub = 0;
    double ok_ms = -1e9;
};

struct Track {
    std::uint32_t handle = 0, def = 0;
    std::uint16_t item_id = 0;
    std::uint8_t pool_kind = 0, category = 0xFF, tier = 0;
    bool is_item = false, opened = false;
    float pos[3]{};
    double seen_ms = 0;
    std::string name;
    std::uint32_t a8_unused = 0;
};

struct State {
    bool header_ok = false;
    double header_ms = -1e9, header_try_ms = -1e9;
    std::uint64_t table = 0;
    std::uint32_t stride = 0, count = 0;
    Lane lane;
    double lane_try_ms = -1e9;
    player_array::KeyEval eval;
    std::unordered_map<std::uint32_t, std::uint64_t> keys; // stub RVA -> evaluated 64-bit key
    std::uint32_t cursor = 0;                              // next master slot (round-robin)
    std::vector<std::uint8_t> sample;                      // sampled loot-kind records for lane discovery
    std::size_t sample_n = 0;
    std::unordered_map<std::uint32_t, Track> tracks;
    std::vector<Entity> entities;
    int live = 0, decor = 0, unknown = 0, evals = 0, lane_fails = 0, scanned = 0;
};

inline void scatter(Backend &backend, std::vector<Read> &rs) {
    bool called = true;
    try {
        backend.read_many(rs, Phase::Details);
    } catch (...) {
        called = false;
    }
    if (!called)
        for (auto &r : rs) r.received = 0, r.prepared = false;
}

inline std::uint64_t key_for(Backend &backend, Address base, State &st, std::uint32_t rva) {
    const auto it = st.keys.find(rva);
    if (it != st.keys.end()) return it->second;
    ++st.evals;
    const std::uint64_t key = st.eval.evaluate(backend, base, base + rva);
    st.keys.emplace(rva, key);
    return key;
}

// Lane discovery (port of ref FUN_1801834e0): find a stub offset whose word is a plausible
// code RVA in every sampled record, evaluate the key for each, then pick the cipher offset
// whose XOR with that key yields w == 1.0f and plausible xyz in (almost) all records.
inline Lane discover_lane(Backend &backend, Address base, State &st, const std::vector<std::uint8_t> &recs,
                          std::size_t nrec, const std::uint32_t *prefer_stub = nullptr,
                          const std::uint32_t *prefer_cipher = nullptr) {
    Lane best;
    if (nrec < 3) return best;
    const std::uint32_t stride = st.stride;
    std::vector<std::uint32_t> stub_offs;
    for (std::uint32_t off = 0; off + 4 <= stride && stub_offs.size() < 24; off += 4) {
        bool all = true;
        for (std::size_t i = 0; i < nrec && all; ++i) {
            const std::uint32_t v = u32(&recs[i * stride], off);
            if (v < 0x1000u || v >= 0x40000000u) all = false;
        }
        if (all) stub_offs.push_back(off);
    }
    int best_pass = -1, best_pref = 1 << 30;
    for (const std::uint32_t so : stub_offs) {
        std::vector<std::uint64_t> keys(nrec, 0);
        bool all_keys = true;
        for (std::size_t i = 0; i < nrec; ++i) {
            keys[i] = key_for(backend, base, st, u32(&recs[i * stride], so));
            if (!keys[i]) {
                all_keys = false;
                break;
            }
        }
        if (!all_keys) continue;
        for (std::uint32_t co = 0; co + 16 <= stride; co += 4) {
            int pass = 0;
            for (std::size_t i = 0; i < nrec; ++i) {
                float p[3];
                if (decrypt_lane(&recs[i * stride], co, keys[i], p)) ++pass;
            }
            const int pref = (prefer_stub ? std::abs(int(so) - int(*prefer_stub)) : 0) +
                             (prefer_cipher ? std::abs(int(co) - int(*prefer_cipher)) : 0);
            if (pass > best_pass || (pass == best_pass && pref < best_pref)) {
                best_pass = pass;
                best_pref = pref;
                best.ok = true;
                best.cipher = co;
                best.stub = so;
            }
        }
    }
    // Live sample sets include zero-position item records (~4/16) whose w is 0.99999988 and whose
    // record may be stale: accept a candidate that decodes at least half the samples (and >= 3).
    if (best.ok && best_pass < std::max(3, static_cast<int>(nrec / 2))) best.ok = false;
    return best;
}

// Exact-match a record word against the ref def table (containers / world objects), else a
// field-blob u16 against the item table (loose items).
inline void classify(const std::uint8_t *rec, Track &t) {
    // SObject+0xA8 archetype tag (colleague's container_archetype_names / items_named tables).
    const std::uint32_t a8 = u32(rec, 0xA8);
    if (a8 != 0xFFFFFFFFu) {
        // ref's own container/object type table (ref_container_tags.hpp, payload .rdata RVA 0x387178):
        // exact name + category + tier for the ref /loot type_hash family (351 entries).
        if (const auto *xt = reftags::find(a8); xt && xt->name && *xt->name) {
            t.def = a8; t.category = xt->category; t.tier = xt->tier; t.is_item = false; t.name = xt->name; return;
        }
        if (const char *cn = loot::container_archetype_name(a8); cn && *cn) {
            t.def = a8; t.category = 0xFF; t.tier = 0; t.is_item = false; t.name = cn; return;
        }
        if (const char *in = loot::item_def_name(a8); in && *in) {
            t.def = a8; t.category = 0xFF; t.tier = 0; t.is_item = true; t.name = in; return;
        }
        if (const char *cm = loot::container_candidate_mode(a8); cm && *cm) {
            t.def = a8; t.category = 0xFF; t.tier = 0; t.is_item = false; t.name = cm; return;
        }
        // Unknown non-0xFFFFFFFF archetype tag (live social-space family e.g. 0x80AA8000 "reward
        // crates" / 0x80AAD17C ... not in the TSV tables): the +0xBC u16 is a valid item-table id
        // (live verified: 0x18..0x1B -> "Tier 10..13 Expedition Rewards", 0x5A -> "CyberAcme
        // Loadout Override", 0x78 -> "NuCaloric Loadout Override", 0xBC -> "Traxus Loadout Override").
        if (const auto *it = loot::find_item(u16(rec, 0xBC)); it && it->id != 0) {
            t.def = a8; t.item_id = it->id; t.category = it->category; t.tier = it->tier;
            t.is_item = false; t.name = it->name;
            return;
        }
        t.def = a8; t.category = 0xFF; t.tier = 0; t.is_item = false;
        t.name = t.pool_kind == 13 ? "World object" : "Container";
        return;
    }
    for (std::uint32_t off = 0; off + 4 <= master_stride; off += 4) {
        if (const auto *d = loot::find_def(u32(rec, off)); d) {
            t.def = d->def;
            t.category = d->category;
            t.tier = d->tier;
            t.is_item = false;
            t.name = d->name;
            return;
        }
    }
    // rec+0xBC..0xBE is the item id for loose items live (0x14a Cosmetics, 0x15c 24XS Ammo Pack, ...);
    // the 0xC0..0xCF field blob is the ref loadout-field area kept as a secondary candidate.
    for (std::uint32_t off = 0xBC; off + 2 <= 0xD0; off += 2) {
        if (const auto *it = loot::find_item(u16(rec, off)); it && it->id != 0) {
            t.item_id = it->id;
            t.category = it->category;
            t.tier = it->tier;
            t.is_item = true;
            t.name = it->name;
            return;
        }
    }
    t.is_item = t.pool_kind == 19;
    t.category = 0xFF;
    t.name = t.pool_kind == 9 ? "Container" : t.pool_kind == 13 ? "World object" : "Loot";
}

// ref search semantics (FUN_18018a670 search routine, dec_lootsearch.c: nearest unsearched loot row
// with handle != 0 inside radius; marks row+0x88 = opened and logs "searched: %s (%.1f m)").
// "opened" tracks are hidden when LootStyle::hide_opened is on.  Returns the marked track's name
// (empty when nothing is in range).
inline std::string mark_searched(State &st, const float pos[3], float radius) {
    Track *best = nullptr;
    double best_d2 = double(radius) * double(radius);
    for (auto &kv : st.tracks) {
        Track &t = kv.second;
        if (t.opened || !t.handle) continue;
        const double dx = double(t.pos[0]) - double(pos[0]);
        const double dy = double(t.pos[1]) - double(pos[1]);
        const double dz = double(t.pos[2]) - double(pos[2]);
        const double d2 = dx * dx + dy * dy + dz * dz;
        if (d2 <= best_d2) { best_d2 = d2; best = &t; }
    }
    if (!best) return {};
    best->opened = true;
    return best->name;
}

// One feed tick: refresh the master header once per second, scan rec_slice records round-robin,
// discover/repair the position lane, update tracks with expiry and publish loot entities.
inline void step(Backend &backend, Address base, State &st, double now) {
    st.entities.clear();
    st.live = 0;
    st.decor = 0;
    st.unknown = 0;

    // 1. Master table header: ptr@+8, stride@+0x10, count@+0x14.
    if (!st.header_ok || now - st.header_ms > header_refresh_ms) {
        if (now - st.header_try_ms > 400.0) {
            st.header_try_ms = now;
            std::vector<Read> r;
            r.emplace_back(base + rva_master_header, 0x20u);
            scatter(backend, r);
            if (r[0].ok() && r[0].data.size() >= 0x18) {
                const std::uint8_t *p = r[0].data.data();
                std::uint64_t ptr = 0;
                std::memcpy(&ptr, p + 8, 8);
                const std::uint32_t stride = u32(p, 0x10), count = u32(p, 0x14);
                if (ptr > 0x100000000ULL && stride >= 0x100u && stride <= 0x400u && count >= 1 && count <= 0x4000u) {
                    if (ptr != st.table || stride != st.stride || count != st.count || st.lane.stub >= stride) {
                        st.lane = Lane{};
                        st.sample.clear();
                        st.sample_n = 0;
                        st.cursor = 0;
                        st.keys.clear();
                    }
                    st.table = ptr;
                    st.stride = stride;
                    st.count = count;
                    st.header_ok = true;
                    st.header_ms = now;
                } else if (now - st.header_ms > 5000.0) {
                    st.header_ok = false;
                }
            }
        }
        if (!st.header_ok) return;
    }

    // 2. Round-robin scan of rec_slice master records.
    const std::uint32_t stride = st.stride;
    const std::uint32_t todo = std::min(rec_slice, st.count);
    std::vector<Read> recs;
    recs.reserve(1);
    for (int i = 0; i < 1; ++i) {
        std::uint32_t first = std::min(st.cursor, st.count - 1);
        std::uint32_t n = std::min(todo, st.count - first);
        recs.emplace_back(st.table + static_cast<std::uint64_t>(first) * stride, n * stride);
    }
    scatter(backend, recs);
    std::uint32_t first = std::min(st.cursor, st.count - 1);
    std::uint32_t n = std::min(todo, st.count - first);
    if (recs[0].ok() && recs[0].data.size() >= static_cast<std::size_t>(n) * stride) {
        const std::uint8_t *buf = recs[0].data.data();
        int fails = 0, loot_n = 0;
        for (std::uint32_t i = 0; i < n; ++i) {
            const std::uint8_t *rec = buf + static_cast<std::size_t>(i) * stride;
            const std::uint8_t kind = rec[off_kind];
            if (!loot_kind(kind)) continue;
            ++loot_n;
            ++st.scanned;
            // Sample loot-kind records for lane discovery while the lane is unknown.
            if (!st.lane.ok && st.sample_n < 16) {
                if (st.sample.size() < 16 * stride) st.sample.resize(16 * stride);
                std::memcpy(&st.sample[st.sample_n * stride], rec, stride);
                ++st.sample_n;
            }
            if (!st.lane.ok) continue;
            const std::uint32_t handle = u32(rec, off_handle);
            if (handle == 0 || handle == 0xFFFFFFFFu) continue;
            const std::uint32_t stub_rva = u32(rec, st.lane.stub);
            const std::uint64_t key = stub_rva ? key_for(backend, base, st, stub_rva) : 0;
            float pos[3];
            if (!decrypt_lane(rec, st.lane.cipher, key, pos)) {
                ++fails;
                continue;
            }
            Track t;
            t.handle = handle;
            t.pool_kind = kind;
            t.pos[0] = pos[0];
            t.pos[1] = pos[1];
            t.pos[2] = pos[2];
            t.seen_ms = now;
            classify(rec, t);
            st.tracks[handle] = t;
        }
        if (st.lane.ok && loot_n > 0 && fails > loot_n / 2 + 1) {
            // Lane no longer decrypts: re-discover it from fresh samples.
            ++st.lane_fails;
            st.lane = Lane{};
            st.sample_n = 0;
            st.sample.clear();
        }
        st.cursor = (first + n) % st.count;
    }

    // 3. Lane discovery once enough loot-kind records were sampled.
    if (!st.lane.ok && st.sample_n >= 3 && now - st.lane_try_ms > lane_retry_ms) {
        st.lane_try_ms = now;
        const std::uint32_t ps = 0xCCu, pc = 0x10u; // only a tie-break preference
        Lane found = discover_lane(backend, base, st, st.sample, st.sample_n, &ps, &pc);
        if (found.ok) {
            found.ok_ms = now;
            st.lane = found;
            st.sample_n = 0;
            st.sample.clear();
        } else if (st.sample_n >= 16) {
            st.sample_n = 0; // drop the sample and collect a fresh one
        }
    }

    // 4. Expire stale tracks and publish loot entities.
    for (auto it = st.tracks.begin(); it != st.tracks.end();) {
        if (now - it->second.seen_ms > track_timeout_ms)
            it = st.tracks.erase(it);
        else
            ++it;
    }
    auto &out = st.entities;
    out.reserve(st.tracks.size());
    std::unordered_map<std::uint64_t, int> seen_pos;
    for (const auto &kv : st.tracks) {
        const Track &t = kv.second;
        // Collapse stale master-pool duplicates (same def/tag at the same quantised position).
        const std::uint64_t dk = (std::uint64_t(t.def ? t.def : t.a8_unused) << 32) ^ (std::uint64_t(int(std::lround(t.pos[0] * 2.f)) & 0xFFFFF) << 12) ^ (std::uint64_t(int(std::lround(t.pos[1] * 2.f)) & 0xFFF) << 24) ^ std::uint64_t(int(std::lround(t.pos[2] * 2.f)) & 0xFFF);
        if (!seen_pos.emplace(dk, 1).second) continue;
        if (t.def) ++st.decor;
        else if (t.category == 0xFF) ++st.unknown;
        Entity e;
        e.id = loot_entity_id_base | static_cast<std::uint64_t>(t.handle);
        e.kind = EntityKind::Loot;
        e.label = "loot";
        e.name = t.name;
        e.def = t.def;
        e.item_id = t.item_id;
        e.category = t.category;
        e.tier = t.tier;
        e.is_item = t.is_item;
        e.opened = t.opened;
        e.feet = ::baseline::Vec3{t.pos[0], t.pos[1], t.pos[2]};
        e.head = ::baseline::Vec3{t.pos[0], t.pos[1], t.pos[2] + 0.35f};
        out.push_back(std::move(e));
    }
    st.live = static_cast<int>(out.size());
}

} // namespace baseline::skeleton::item
