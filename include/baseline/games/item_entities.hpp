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
#include "baseline/games/ref_loot_type_keys.hpp"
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

inline bool loot_kind(std::uint8_t k) { return k == 5 || k == 9 || k == 13 || k == 19; } // ref live /loot: pool kinds 5 (Tick Nest), 9, 19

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
    // Type-key lane: desc-slot dword0 (0xC000xxxx, constant per ref type_hash) -> ref_loot_type_keys.hpp.
    std::uint64_t pool = 0, desc_table = 0;
    bool meta_ok = false;
    double meta_ms = -1e9;
    struct TypeDesc { std::uint64_t base = 0; std::uint32_t stride = 0, id = 0; bool ok = false; double ms = -1e9; };
    std::array<TypeDesc, 0x400> tdesc{};
    std::unordered_map<std::uint32_t, std::uint32_t> type_keys; // handle -> key (absent = not resolved yet)
    int key_resolved = 0, key_reads = 0;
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
        // Unknown non-0xFFFFFFFF archetype tag: container/object with no table name.
        // (ref names it from its own type_hash - record+0xA8 is the coarser TSV def_tag family;
        // the +0xBC u16 is NOT an item id: live match comparison against ref /loot showed it
        // mislabels e.g. Coffer/Core Storage, so keep the generic label until type_hash is read.)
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

// Type-key lane (ref_loot_type_keys.hpp): for a loot handle h the descriptor slot
//   desc[(h>>13)&0x3FF] row (base + (h&0x1FFF)*stride, 0x20-byte component family)
// has dword0 = 0xC000xxxx, constant per ref type_hash.  Budgeted: at most key_budget handles and
// their descriptor rows per tick; descriptor rows cached 2 s.  Reading the key lets the publish
// step override the coarse record+0xA8 name with ref's exact container name.
inline constexpr int key_budget = 12;

inline void resolve_type_keys(Backend &backend, Address base, State &st, double now) {
    if (!st.meta_ok || now - st.meta_ms > header_refresh_ms) {
        if (now - st.meta_ms < 200.0) return; // at most one meta attempt per 200 ms
        st.meta_ms = now;
        std::vector<Read> r;
        r.emplace_back(base + refcore::rva_handle_pool, 8u);
        scatter(backend, r);
        if (!r[0].ok() || r[0].data.size() < 8) return;
        std::uint64_t pool = 0;
        std::memcpy(&pool, r[0].data.data(), 8);
        if (pool < 0x10000ULL) return;
        std::vector<Read> r2;
        r2.emplace_back(pool, 8u);
        scatter(backend, r2);
        if (!r2[0].ok() || r2[0].data.size() < 8) return;
        std::uint64_t dt = 0;
        std::memcpy(&dt, r2[0].data.data(), 8);
        if (dt < 0x10000ULL) return;
        st.pool = pool;
        st.desc_table = dt;
        st.meta_ok = true;
    }
    std::vector<std::uint32_t> need;
    for (const auto &kv : st.tracks) {
        if (need.size() >= static_cast<std::size_t>(key_budget)) break;
        if (st.type_keys.find(kv.first) == st.type_keys.end()) need.push_back(kv.first);
    }
    if (need.empty()) return;
    std::vector<std::uint32_t> descs;
    for (const std::uint32_t h : need) {
        const std::uint32_t d = refcore::split_handle(h).desc;
        if (d >= st.tdesc.size()) continue;
        const auto &e = st.tdesc[d];
        if (e.ok && now - e.ms < 2000.0) continue;
        if (std::find(descs.begin(), descs.end(), d) == descs.end()) descs.push_back(d);
    }
    if (!descs.empty()) {
        std::vector<Read> rs;
        rs.reserve(descs.size());
        for (const std::uint32_t d : descs)
            rs.emplace_back(st.desc_table + std::uint64_t(d) * refcore::desc_stride, refcore::desc_stride);
        scatter(backend, rs);
        for (std::size_t k = 0; k < descs.size(); ++k) {
            auto &e = st.tdesc[descs[k]];
            if (k >= rs.size() || !rs[k].ok() || rs[k].data.size() < refcore::desc_stride) {
                e.ok = false;
                e.ms = -1e9;
                continue;
            }
            const auto pd = refcore::parse_desc(rs[k].data.data());
            e.base = pd.base;
            e.stride = pd.stride;
            e.id = pd.id;
            e.ms = now;
            // Loot handles live in the 0x20-stride component family (desc rows ~959..964 live).
            e.ok = refcore::desc_ok(pd) && pd.stride == 0x20u;
        }
    }
    std::vector<std::uint32_t> cand;
    for (const std::uint32_t h : need) {
        const auto hr = refcore::split_handle(h);
        if (hr.desc >= st.tdesc.size()) continue;
        if (!st.tdesc[hr.desc].ok) continue;
        cand.push_back(h);
    }
    if (cand.empty()) return;
    std::vector<Read> rs;
    rs.reserve(cand.size());
    for (const std::uint32_t h : cand) {
        const auto hr = refcore::split_handle(h);
        const auto &e = st.tdesc[hr.desc];
        rs.emplace_back(e.base + std::uint64_t(hr.index) * e.stride, 4u);
    }
    scatter(backend, rs);
    for (std::size_t k = 0; k < cand.size(); ++k) {
        ++st.key_reads;
        if (k >= rs.size() || !rs[k].ok() || rs[k].data.size() < 4) continue;
        st.type_keys.emplace(cand[k], u32(rs[k].data.data(), 0)); // non-0xC000xxxx -> no table name
    }
}

// One feed tick: refresh the master header once per second, scan rec_slice records round-robin,
// discover/repair the position lane, update tracks with expiry and publish loot entities.
inline void step(Backend &backend, Address base, State &st, double now) {
    st.entities.clear();
    st.live = 0;
    st.decor = 0;
    st.unknown = 0;
    st.key_resolved = 0;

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
            // Newly seen handle: drop any cached type key (a recycled slot may be a new type).
            if (st.tracks.find(handle) == st.tracks.end()) st.type_keys.erase(handle);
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

    // 3b. Resolve the ref type-key (desc-slot dword0) for new loot handles (budgeted).
    if (st.lane.ok) resolve_type_keys(backend, base, st, now);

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
        // Exact ref type-key name (desc-slot dword0 -> ref_loot_type_keys.hpp): overrides the coarse
        // record+0xA8 label for containers and any item whose key is unambiguous.
        const typekey::Row *kr = nullptr;
        const typekey::Hint *kh = nullptr;
        if (const auto kit = st.type_keys.find(t.handle); kit != st.type_keys.end()) {
            kr = typekey::find(kit->second);
            if (!kr) kh = typekey::hint(kit->second); // ambiguous item key: category hint only
        }
        if (kr) ++st.key_resolved;
        // Collapse stale master-pool duplicates (same def/tag at the same quantised position).
        const std::uint64_t dk = (std::uint64_t(t.def ? t.def : t.a8_unused) << 32) ^ (std::uint64_t(int(std::lround(t.pos[0] * 2.f)) & 0xFFFFF) << 12) ^ (std::uint64_t(int(std::lround(t.pos[1] * 2.f)) & 0xFFF) << 24) ^ std::uint64_t(int(std::lround(t.pos[2] * 2.f)) & 0xFFF);
        if (!seen_pos.emplace(dk, 1).second) continue;
        if (t.def || kr) ++st.decor;
        else if (t.category == 0xFF) ++st.unknown;
        Entity e;
        e.id = loot_entity_id_base | static_cast<std::uint64_t>(t.handle);
        e.kind = EntityKind::Loot;
        e.label = "loot";
        e.name = kr ? kr->name : t.name;
        e.def = t.def;
        e.item_id = t.item_id;
        e.category = kr ? kr->category : (kh ? kh->category : t.category);
        e.tier = kr ? kr->tier : t.tier;
        e.is_item = kr ? (kr->is_item != 0) : t.is_item;
        e.opened = t.opened;
        e.feet = ::baseline::Vec3{t.pos[0], t.pos[1], t.pos[2]};
        e.head = ::baseline::Vec3{t.pos[0], t.pos[1], t.pos[2] + 0.35f};
        out.push_back(std::move(e));
    }
    st.live = static_cast<int>(out.size());
}

} // namespace baseline::skeleton::item
