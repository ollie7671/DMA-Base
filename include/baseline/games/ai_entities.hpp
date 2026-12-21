#pragma once
// AI / enemy ESP: AI entity components resolved through the 0x209087A..0x209087E component pools,
// plus their skeletons.
//
// Live-verified chain (2026-12-20, Marathon PID 30116, build 249798):
//   poolB descriptor rows with ids 0x209087A..0x209087E (rows 0x3C4..0x3C0), stride 0x20,
//   mask 0xFFFFFFFF.  AI components are spread over ALL of these rows (live match: 28 in row
//   0x3C0, 1 in row 0x3C1, 1 in row 0x3C3) - scanning only 0x209087E missed most AI.
//   handle = (row << 13) | slot, slot 0..0x1FFF
//   raw = desc.base + slot * 0x20; backPtr = *(u64*)(raw + 8)
//   comp = raw - (int32)(backPtr & mask)             (same back-pointer rule as the skeleton rows)
//   comp + 0x04  u32 def_id   (0x80A636E6 Recruit, 0x80A97319 Grenadier, 0x80A96705 Assault
//                              Trooper, 0x80A96C46 Grenadier Cmdr, ...)
//   comp + 0x20  u32 schema   (0x80A63676 / 0x80A961F3 / 0x80A9660C ...)
//   comp + 0x28  u32 posoff   -> float4 {x, y, z, w} at comp + posoff (w 2.11..3.43)
//   comp + 0x4C  u32 pose handle -> desc row 0x80872 (stride 0x150) -> SObject:
//        +0x0C self handle == pose; +0xC0 quat (x,y,z,w); +0x4C skeleton handle
//   skeleton handle -> one of the same 5 pool rows -> back-pointer -> bone component:
//        +0x220 countA, +0x250 countB, +0x260 count x 0x20 records [unit quat 4f][local xyz,1]
//        local xyz are rig-space (absolute) like the player local rig; joint index tables per
//        schema from ref's rig layout table (ref_tables::ai_rig_layout).
//        world joint = root (comp position, z - 0.5) + qrot(SObject quat, local)
//   health anchor (float 0..1) by schema:
//      0x80A63676 -> 0x1BB8   0x80A961F3 -> 0x1F18   0x80A9660C -> 0x1F78
//      0x80A62B06 -> 0x2478   0x80A96C72 -> 0x1CF8
//   unknown schemas: scanned once (seven-float stat block, see find_anchor).
// Discovery walks 256 slots per tick round-robin over the 5 rows and validates comp+0x04
// against the AI def-id set.
#include "baseline/games/direct_skeleton.hpp"
#include "baseline/games/ref_tables.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace baseline::skeleton::ai {

inline constexpr std::uint32_t desc_ai_min = 0x209087Au, desc_ai_max = 0x209087Eu;
inline constexpr std::uint32_t desc_pose_entity = 0x80872u;
inline constexpr std::uint32_t ai_slots = 0x2000;   // slot mask 0x1FFF
inline constexpr std::uint32_t ai_stride = 0x20;
inline constexpr std::uint32_t off_defid = 0x04, off_schema = 0x20, off_posoff = 0x28, off_pose = 0x4C;
inline constexpr std::uint32_t sobject_size = 0x150, sobject_off_self = 0x0C, sobject_off_skel = 0x4C, sobject_off_quat = 0xC0;
inline constexpr std::uint32_t bone_off_count_a = 0x220, bone_off_count_b = 0x250, bone_off_bones = 0x260, bone_stride = 0x20;
inline constexpr double row_refresh_ms = 30000.0;
inline constexpr std::uint32_t disc_slice = 256;
inline constexpr float ai_height = 1.90f;
inline constexpr float ai_pos_z_offset = -0.5f; // comp position float4 z sits ~0.5 m above the feet (matches ref /ai z)
inline constexpr double track_timeout_ms = 1000.0;
inline constexpr std::uint64_t ai_entity_id_base = 0x4149000000000000ULL;
inline constexpr int max_ai_rows = 8;

inline bool known_ai_def(std::uint32_t d) {
    static constexpr std::uint32_t ids[] = {0x80A96705u, 0x80A636E6u, 0x80A97319u, 0x80A96C46u,
                                            0x80A97383u, 0x80A62D82u, 0x80A97676u, 0x80AB0D66u,
                                            0x80A96533u};
    for (const auto x : ids)
        if (x == d) return true;
    return false;
}

inline bool plausible_ai_comp(std::uint32_t def, std::uint32_t schema, std::uint32_t posoff) {
    // The pool row holds many other 0x80xxxxxx components; the AI def-id set is the reliable
    // discriminator (a looser shape check let ~380 non-AI components in and slowed the tick).
    if (!known_ai_def(def)) return false;
    if (posoff < 0x100 || posoff > 0x2000) return false;
    return (schema >> 24) == 0x80;
}

struct Track {
    std::uint32_t row = 0, slot = 0, handle = 0;
    std::uint64_t comp = 0;
    std::uint32_t def_id = 0, schema = 0, posoff = 0, anchor = 0, pose = 0;
    double seen_ms = 0, ok_ms = 0;
    // skeleton (filled per tick)
    bool has_pose = false, has_bones = false;
    float quat[4]{};
    std::array<baseline::Vec3, 14> joints{};
};

struct State {
    bool rows_ok = false;
    double rows_ms = -1e9;
    std::uint32_t nrows = 0;
    std::array<std::uint32_t, max_ai_rows> row_index{};
    std::array<std::uint64_t, max_ai_rows> row_base{};
    std::array<std::uint32_t, max_ai_rows> row_mask{};
    bool pose_ok = false;
    std::uint64_t pose_base = 0;
    std::uint32_t row_cursor = 0, cursor = 0; // discovery position (row index, slot)
    int disc_scans = 0, disc_adds = 0, live = 0, skel_ok = 0;
    std::vector<Track> tracks;
    std::vector<Entity> entities;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> anchor_cache; // schema -> health anchor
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

inline std::uint32_t builtin_anchor(std::uint32_t schema) {
    switch (schema) {
    case 0x80A63676u: return 0x1BB8u;
    case 0x80A961F3u: return 0x1F18u;
    case 0x80A9660Cu: return 0x1F78u;
    case 0x80A62B06u: return 0x2478u; // Ghost / Ghost Cmdr
    case 0x80A96C72u: return 0x1CF8u; // Scout
    default: return 0;
    }
}

// Skill/type height above the feet (skeleton head-top dz from the 1900-match capture).
inline float ai_height_for(std::uint32_t schema) {
    switch (schema) {
    case 0x80A63676u: return 1.58f; // Recruit
    case 0x80A961F3u: return 1.52f; // Grenadier / Grenadier Cmdr / TOX Warden
    case 0x80A9660Cu: return 1.72f; // Assault Trooper / Assault Cmdr
    default: return ai_height;
    }
}

// Unknown schema: find the seven-float stat block (relative offsets below) inside
// comp + 0x1000 .. comp + 0x2800; the block starts with health (0..1), most entries 1.0.
inline std::uint32_t find_anchor(Backend &backend, std::uint64_t comp) {
    std::vector<Read> rs;
    rs.emplace_back(comp + 0x1000u, 0x1800u);
    scatter(backend, rs);
    if (rs.empty() || !rs[0].ok() || rs[0].data.size() != 0x1800u) return 0;
    const auto *b = reinterpret_cast<const float *>(rs[0].data.data());
    static constexpr int rel[7] = {0, 0x58, 0xA8, 0xE4, 0x134, 0x1EC, 0x224};
    for (int o = 0x800 / 4; o < 0x1700 / 4; ++o) {
        bool ok = true;
        int ones = 0;
        for (int r = 0; r < 7; ++r) {
            const float v = b[o + rel[r] / 4];
            if (!(v >= 0.f && v <= 1.0f)) {
                ok = false;
                break;
            }
            if (v == 1.0f) ++ones;
        }
        if (ok && ones >= 4) return 0x1000u + static_cast<std::uint32_t>(o * 4);
    }
    return 0;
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
    return n > 0.80 && n < 1.20;
}

inline void step(Backend &backend, Address base, direct::State &dirst, State &st, double now) {
    st.entities.clear();
    st.live = 0;
    st.skel_ok = 0;
    if (!direct::ensure_meta(backend, base, dirst, now)) return;
    if (!st.rows_ok || now - st.rows_ms > row_refresh_ms) {
        st.rows_ms = now;
        std::vector<Read> rs;
        rs.reserve(direct::desc_rows);
        for (std::uint32_t r = 0; r < direct::desc_rows; ++r)
            rs.emplace_back(dirst.desc_table + std::uint64_t(r) * direct::desc_stride, direct::desc_stride);
        scatter(backend, rs);
        st.nrows = 0;
        st.pose_ok = false;
        st.pose_base = 0;
        for (std::uint32_t r = 0; r < direct::desc_rows && r < rs.size(); ++r) {
            if (!rs[r].ok()) continue;
            const auto *b = rs[r].data.data();
            std::uint64_t bse = 0;
            std::uint32_t stride = 0, mask = 0, id = 0;
            std::memcpy(&bse, b + direct::desc_off_base, 8);
            std::memcpy(&stride, b + direct::desc_off_stride, 4);
            std::memcpy(&mask, b + direct::desc_off_mask, 4);
            std::memcpy(&id, b + direct::desc_off_id, 4);
            if (!direct::plausible_ptr(bse)) continue;
            if (id == desc_pose_entity && stride == sobject_size && mask == 0) {
                st.pose_ok = true;
                st.pose_base = bse;
            } else if (st.nrows < max_ai_rows && id >= desc_ai_min && id <= desc_ai_max &&
                       stride == ai_stride && mask == 0xFFFFFFFFu) {
                st.row_index[st.nrows] = r;
                st.row_base[st.nrows] = bse;
                st.row_mask[st.nrows] = mask;
                ++st.nrows;
            }
        }
        st.rows_ok = st.nrows > 0;
        if (!st.rows_ok) {
            st.tracks.clear();
            return;
        }
        if (st.row_cursor >= st.nrows) st.row_cursor = 0;
    }

    // Discovery: validate comp+0x04 (def_id) for one slice of one row per tick (rows round-robin).
    {
        const std::uint32_t ri = st.row_cursor % st.nrows;
        const std::uint64_t rb = st.row_base[ri];
        const std::uint32_t rmask = st.row_mask[ri];
        const std::uint32_t rindex = st.row_index[ri];
        std::vector<Read> rs;
        rs.emplace_back(rb + std::uint64_t(st.cursor) * ai_stride, disc_slice * ai_stride);
        scatter(backend, rs);
        if (!rs.empty() && rs[0].ok() && rs[0].data.size() == disc_slice * ai_stride) {
            struct Cand {
                std::uint32_t slot;
                std::uint64_t comp;
            };
            std::vector<Cand> cand;
            cand.reserve(disc_slice);
            for (std::uint32_t k = 0; k < disc_slice; ++k) {
                const std::uint32_t slot = st.cursor + k;
                if (slot >= ai_slots) break;
                const auto *e = rs[0].data.data() + std::size_t(k) * ai_stride;
                std::uint64_t bp = 0;
                std::memcpy(&bp, e + 8, 8);
                if (bp == 0 || bp == 0xFFFFFFFFFFFFFFFFULL) continue;
                const std::int32_t off = static_cast<std::int32_t>(static_cast<std::uint32_t>(bp & rmask));
                const std::uint64_t raw = rb + std::uint64_t(slot) * ai_stride;
                const std::uint64_t comp = raw - static_cast<std::uint64_t>(static_cast<std::int64_t>(off));
                if (!direct::plausible_ptr(comp)) continue;
                bool have = false;
                for (const auto &t : st.tracks)
                    if (t.row == rindex && t.slot == slot && t.comp == comp) {
                        have = true;
                        break;
                    }
                if (!have) cand.push_back({slot, comp});
            }
            if (!cand.empty()) {
                std::vector<Read> cr;
                cr.reserve(cand.size());
                for (const auto &c : cand) cr.emplace_back(c.comp + off_defid, 4u);
                scatter(backend, cr);
                for (std::size_t i = 0; i < cand.size() && i < cr.size(); ++i) {
                    if (!cr[i].ok() || cr[i].data.size() != 4) continue;
                    std::uint32_t def = 0;
                    std::memcpy(&def, cr[i].data.data(), 4);
                    if (!known_ai_def(def)) continue;
                    Track *ex = nullptr;
                    for (auto &t : st.tracks)
                        if (t.row == rindex && t.slot == cand[i].slot) {
                            ex = &t;
                            break;
                        }
                    if (ex) {
                        ex->comp = cand[i].comp;
                        ex->def_id = def;
                        ex->seen_ms = now;
                    } else {
                        Track t;
                        t.row = rindex;
                        t.slot = cand[i].slot;
                        t.handle = (rindex << 13) | cand[i].slot;
                        t.comp = cand[i].comp;
                        t.def_id = def;
                        t.seen_ms = now;
                        st.tracks.push_back(t);
                        ++st.disc_adds;
                    }
                }
            }
        }
        st.cursor += disc_slice;
        if (st.cursor >= ai_slots) {
            st.cursor = 0;
            st.row_cursor = (st.row_cursor + 1) % st.nrows;
            ++st.disc_scans;
        }
    }
    if (st.tracks.empty()) return;

    // Stage 1: live comp headers (def_id / schema / posoff / pose handle).
    {
        std::vector<Read> rs;
        rs.reserve(st.tracks.size());
        for (const auto &t : st.tracks) rs.emplace_back(t.comp, 0x50u);
        scatter(backend, rs);
        std::vector<Track> keep;
        keep.reserve(st.tracks.size());
        for (std::size_t i = 0; i < st.tracks.size() && i < rs.size(); ++i) {
            if (!rs[i].ok() || rs[i].data.size() < 0x50) continue;
            const auto *b = rs[i].data.data();
            std::uint32_t def = 0, schema = 0, posoff = 0, pose = 0;
            std::memcpy(&def, b + off_defid, 4);
            std::memcpy(&schema, b + off_schema, 4);
            std::memcpy(&posoff, b + off_posoff, 4);
            std::memcpy(&pose, b + off_pose, 4);
            if (!plausible_ai_comp(def, schema, posoff)) continue;
            Track t = st.tracks[i];
            t.def_id = def;
            t.schema = schema;
            t.posoff = posoff;
            t.pose = pose;
            t.ok_ms = now;
            keep.push_back(t);
        }
        st.tracks.swap(keep);
    }
    if (st.tracks.empty()) return;

    // Anchor lookup (builtin table, then learned cache, then one-time stat-block scan).
    for (auto &t : st.tracks) {
        t.anchor = builtin_anchor(t.schema);
        if (!t.anchor)
            for (const auto &kv : st.anchor_cache)
                if (kv.first == t.schema) t.anchor = kv.second;
        if (!t.anchor) {
            const std::uint32_t a = find_anchor(backend, t.comp);
            if (a) {
                st.anchor_cache.emplace_back(t.schema, a);
                for (auto &u : st.tracks)
                    if (u.schema == t.schema) u.anchor = a;
                t.anchor = a;
            }
        }
    }

    // Stage 2: position float4 + health float per track.
    std::vector<std::array<float, 4>> pos4(st.tracks.size());
    std::vector<float> hp(st.tracks.size(), 1.0f);
    {
        std::vector<Read> rs;
        for (const auto &t : st.tracks) {
            rs.emplace_back(t.comp + t.posoff, 0x10u);
            rs.emplace_back(t.comp + (t.anchor ? t.anchor : t.posoff), 4u);
        }
        scatter(backend, rs);
        for (std::size_t i = 0; i < st.tracks.size(); ++i) {
            const auto &t = st.tracks[i];
            if (2 * i + 1 >= rs.size() || !rs[2 * i].ok() || rs[2 * i].data.size() != 0x10) continue;
            std::memcpy(pos4[i].data(), rs[2 * i].data.data(), 16);
            if (t.anchor && rs[2 * i + 1].ok() && rs[2 * i + 1].data.size() == 4) {
                float h = 1.0f;
                std::memcpy(&h, rs[2 * i + 1].data.data(), 4);
                if (std::isfinite(h) && h >= -0.01f && h <= 1.5f) hp[i] = std::clamp(h, 0.f, 1.f);
            }
        }
    }

    // Stage 3: AI skeleton chain  comp+0x4C pose -> SObject (0x80872) -> +0x4C skeleton handle
    // -> pool-row back-pointer -> bone component (counts +0x220/+0x250, bones +0x260).
    if (st.pose_ok && st.pose_base) {
        // S1: SObject read for each track with a pose handle.
        struct PoseRead {
            std::size_t ti;
        };
        std::vector<std::size_t> with_pose;
        std::vector<Read> rs;
        for (std::size_t i = 0; i < st.tracks.size(); ++i) {
            auto &t = st.tracks[i];
            t.has_pose = false;
            if (t.pose == 0 || t.pose == 0xFFFFFFFFu) continue;
            with_pose.push_back(i);
            rs.emplace_back(st.pose_base + std::uint64_t(t.pose & 0x1FFFu) * sobject_size, 0xD0u);
        }
        scatter(backend, rs);
        struct SkelCand {
            std::size_t ti;
            std::uint32_t skh;
            std::uint32_t ri;
            std::uint64_t raw;
        };
        std::vector<SkelCand> skc;
        for (std::size_t k = 0; k < with_pose.size() && k < rs.size(); ++k) {
            if (!rs[k].ok() || rs[k].data.size() < 0xD0) continue;
            auto &t = st.tracks[with_pose[k]];
            const auto *o = rs[k].data.data();
            std::uint32_t self = 0, skh = 0;
            std::memcpy(&self, o + sobject_off_self, 4);
            std::memcpy(&skh, o + sobject_off_skel, 4);
            std::memcpy(t.quat, o + sobject_off_quat, 16);
            if (self != t.pose || skh == 0 || skh == 0xFFFFFFFFu || !valid_quat(t.quat)) continue;
            t.has_pose = true;
            const std::uint32_t row = (skh >> 13) & 0x3FFu;
            std::uint32_t ri = 0xFFFFFFFFu;
            for (std::uint32_t r = 0; r < st.nrows; ++r)
                if (st.row_index[r] == row) {
                    ri = r;
                    break;
                }
            if (ri == 0xFFFFFFFFu) continue;
            const std::uint64_t raw = st.row_base[ri] + std::uint64_t(skh & 0x1FFFu) * ai_stride;
            skc.push_back({with_pose[k], skh, ri, raw});
        }
        // S2: skeleton handle entry back-pointers -> bone component.
        struct BoneCand {
            std::size_t ti;
            std::uint64_t comp;
        };
        std::vector<BoneCand> bcs;
        {
            std::vector<Read> rr;
            for (const auto &c : skc) rr.emplace_back(c.raw, 0x10u);
            scatter(backend, rr);
            for (std::size_t k = 0; k < skc.size() && k < rr.size(); ++k) {
                if (!rr[k].ok() || rr[k].data.size() < 0x10) continue;
                std::uint64_t bp = 0;
                std::memcpy(&bp, rr[k].data.data() + 8, 8);
                if (bp == 0 || bp == 0xFFFFFFFFFFFFFFFFULL) continue;
                const std::int32_t off = static_cast<std::int32_t>(static_cast<std::uint32_t>(bp & st.row_mask[skc[k].ri]));
                const std::uint64_t comp = skc[k].raw - static_cast<std::uint64_t>(static_cast<std::int64_t>(off));
                if (!direct::plausible_ptr(comp)) continue;
                bcs.push_back({skc[k].ti, comp});
            }
        }
        // S3: bone counts (+0x220 countA / +0x250 countB).
        struct BoneRead {
            std::size_t ti;
            std::uint64_t comp;
            std::uint32_t n;
            std::uint32_t layout_n;
        };
        std::vector<BoneRead> brs;
        {
            std::vector<Read> rr;
            rr.reserve(bcs.size() * 2);
            for (const auto &c : bcs) {
                rr.emplace_back(c.comp + bone_off_count_a, 4u);
                rr.emplace_back(c.comp + bone_off_count_b, 4u);
            }
            scatter(backend, rr);
            for (std::size_t k = 0; k < bcs.size(); ++k) {
                if (2 * k + 1 >= rr.size()) break;
                std::uint32_t a = 0, b = 0;
                if (rr[2 * k].ok() && rr[2 * k].data.size() == 4) std::memcpy(&a, rr[2 * k].data.data(), 4);
                if (rr[2 * k + 1].ok() && rr[2 * k + 1].data.size() == 4) std::memcpy(&b, rr[2 * k + 1].data.data(), 4);
                std::uint32_t n = 0;
                if (a >= 10 && a <= 64) n = a;
                else if (b >= 10 && b <= 64) n = b;
                if (!n) continue;
                brs.push_back({bcs[k].ti, bcs[k].comp, n, n});
            }
        }
        // S4: bone records, mapped through the rig layout, FK = root + qrot(SObject quat, local).
        {
            std::vector<Read> rr;
            rr.reserve(brs.size());
            for (const auto &c : brs) rr.emplace_back(c.comp + bone_off_bones, c.n * bone_stride);
            scatter(backend, rr);
            for (std::size_t k = 0; k < brs.size() && k < rr.size(); ++k) {
                auto &t = st.tracks[brs[k].ti];
                const auto &p = pos4[brs[k].ti];
                if (!rs[0].data.empty() && false) {
                }
                if (!rr[k].ok() || rr[k].data.size() != std::size_t(brs[k].n) * bone_stride) continue;
                const auto *bones = rr[k].data.data();
                const auto *lay = games::ref_tables::ai_rig_layout(t.schema, brs[k].n);
                if (!lay || lay->bones != brs[k].n) continue;
                const float root[3] = {p[0], p[1], p[2] + ai_pos_z_offset};
                const std::uint8_t *ix = lay->idx;
                static constexpr int from_layout[14] = {0, 1, 2, 3, 4, 6, 8, 5, 7, 9, 12, 14, 13, 15};
                bool ok = true;
                std::array<baseline::Vec3, 14> j{};
                for (int c = 0; c < 14; ++c) {
                    const int bi = ix[from_layout[c]];
                    if (bi >= int(brs[k].n)) {
                        ok = false;
                        break;
                    }
                    float q[4], loc[4];
                    std::memcpy(q, bones + std::size_t(bi) * bone_stride, 16);
                    std::memcpy(loc, bones + std::size_t(bi) * bone_stride + 16, 16);
                    if (!std::isfinite(loc[0]) || !std::isfinite(loc[1]) || !std::isfinite(loc[2]) ||
                        std::fabs(loc[0]) > 3.f || std::fabs(loc[1]) > 3.f || std::fabs(loc[2]) > 3.f || !valid_quat(q)) {
                        ok = false;
                        break;
                    }
                    const Vec3 r = qrot(t.quat, loc);
                    j[c] = baseline::Vec3{root[0] + r.x, root[1] + r.y, root[2] + r.z};
                }
                if (!ok) continue;
                t.joints = j;
                t.has_bones = true;
                ++st.skel_ok;
            }
        }
    }

    // Build entities.
    for (std::size_t i = 0; i < st.tracks.size(); ++i) {
        const auto &t = st.tracks[i];
        const auto &f = pos4[i];
        if (!std::isfinite(f[0]) || !std::isfinite(f[1]) || !std::isfinite(f[2])) continue;
        if (std::fabs(f[0]) > 4000.f || std::fabs(f[1]) > 4000.f || std::fabs(f[2]) > 1000.f) continue;
        if (std::fabs(f[2]) < 1.0f) continue;                  // junk comps sit at z = 0
        if (!(f[3] >= 1.0f && f[3] <= 8.0f)) continue;        // AI pos w is 2.1..3.9; junk is 0/nan
        if (t.anchor && hp[i] <= 0.01f) continue;              // dead
        Entity e;
        e.id = ai_entity_id_base | t.handle;
        e.kind = EntityKind::AI;
        e.label = "ai";
        if (const char *nm = games::ref_tables::ai_display_name(t.def_id, 0)) e.name = nm;
        else if (known_ai_def(t.def_id)) e.name = "AI";
        else { char nb[24]; std::snprintf(nb, sizeof nb, "AI %08X", t.def_id); e.name = nb; }
        e.health = hp[i] * 100.f;
        const double fz = double(f[2]) + double(ai_pos_z_offset);
        e.feet = baseline::Vec3{double(f[0]), double(f[1]), fz};
        e.head = baseline::Vec3{double(f[0]), double(f[1]), fz + double(ai_height_for(t.schema))};
        if (t.has_bones) {
            e.bones.assign(t.joints.begin(), t.joints.end());
            const auto &h = t.joints[3];
            if (std::isfinite(h.x) && std::isfinite(h.y) && std::isfinite(h.z))
                e.head = h;
        }
        st.entities.push_back(std::move(e));
        ++st.live;
    }
}

} // namespace baseline::skeleton::ai
