#pragma once
// MVIS visibility map loader + occlusion test (own code; format reversed from ref's
// FUN_1801dc110 MVIS reader in ref_payload_new.dll, 2026-12-22).
//
// File layout (all little-endian):
//   header 0x18 bytes:
//     "MVIS" (4) | u32 version = 1 | u64 payload_size (= file size - 0x18) |
//     u64 payload_hash = FNV-1a 64 of the payload (offset 0xcbf29ce484222325, prime 0x100000001b3)
//   payload:
//     u32 mesh_count, u32 instance_count
//     mesh_count x { u32 vert_count, u32 index_count (multiple of 3),
//                    vert_count x 3 floats (x, y, z), index_count x u32 indices }
//     instance_count x 52 bytes: u32 mesh_index + 12 floats (3x4 row-major affine matrix):
//       wx = m0*x + m1*y + m2*z + m3
//       wy = m4*x + m5*y + m6*z + m7
//       wz = m8*x + m9*y + m10*z + m11
// ref's loader also guards: mesh_count 1..499999, instance_count 1..4999999, vert_count <= 1e7,
// index_count <= 3e7, index_count % 3 == 0, all floats finite.
// ref then builds an Embree scene per mesh + an instanced top-level scene; GojiWare instead builds
// a BVH over the instance world AABBs and runs Moller-Trumbore per triangle.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace baseline::vischeck {

struct Vec3f { float x = 0, y = 0, z = 0; };
struct Mesh {
    std::uint32_t voff = 0, ioff = 0, vcount = 0, icount = 0;
    float bbmin[3]{1e30f, 1e30f, 1e30f}, bbmax[3]{-1e30f, -1e30f, -1e30f};
};
struct Instance {
    std::uint32_t mesh = 0;
    float m[12]{};
    float bbmin[3]{1e30f, 1e30f, 1e30f}, bbmax[3]{-1e30f, -1e30f, -1e30f};
};
struct Node {
    float bbmin[3]{1e30f, 1e30f, 1e30f}, bbmax[3]{-1e30f, -1e30f, -1e30f};
    std::uint32_t left = 0, right = 0, first = 0, count = 0; // count > 0 -> leaf over order[first..first+count)
};

inline std::uint64_t fnv1a64(const std::uint8_t *p, std::size_t n) {
    std::uint64_t h = 0xcbf29ce484222325ULL;
    for (std::size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 0x100000001b3ULL; }
    return h;
}

struct Scene {
    std::vector<Vec3f> verts;
    std::vector<std::uint32_t> idx;
    std::vector<Mesh> meshes;
    std::vector<Instance> inst;
    std::vector<std::uint32_t> order;
    std::vector<Node> nodes;
    float bbmin[3]{1e30f, 1e30f, 1e30f}, bbmax[3]{-1e30f, -1e30f, -1e30f};
    std::uint64_t hash = 0;

    static Vec3f xf(const Instance &in, float x, float y, float z) {
        return {in.m[0] * x + in.m[1] * y + in.m[2] * z + in.m[3],
                in.m[4] * x + in.m[5] * y + in.m[6] * z + in.m[7],
                in.m[8] * x + in.m[9] * y + in.m[10] * z + in.m[11]};
    }

    void build_bvh() {
        order.resize(inst.size());
        for (std::uint32_t i = 0; i < order.size(); ++i) order[i] = i;
        nodes.clear();
        nodes.reserve(inst.size() * 2 + 1);
        auto grow = [](float *mn, float *mx, const float *mn2, const float *mx2) {
            for (int k = 0; k < 3; ++k) { mn[k] = std::min(mn[k], mn2[k]); mx[k] = std::max(mx[k], mx2[k]); }
        };
        auto build = [&](auto &&self, std::uint32_t first, std::uint32_t count) -> std::uint32_t {
            const std::uint32_t ni = static_cast<std::uint32_t>(nodes.size());
            nodes.emplace_back();
            Node nd;
            for (std::uint32_t i = 0; i < count; ++i) {
                const Instance &in = inst[order[first + i]];
                grow(nd.bbmin, nd.bbmax, in.bbmin, in.bbmax);
            }
            nodes[ni] = nd;
            if (count <= 4) { nodes[ni].first = first; nodes[ni].count = count; return ni; }
            // split on the largest centroid extent at the median
            float cmn[3]{1e30f, 1e30f, 1e30f}, cmx[3]{-1e30f, -1e30f, -1e30f};
            for (std::uint32_t i = 0; i < count; ++i) {
                const Instance &in = inst[order[first + i]];
                for (int k = 0; k < 3; ++k) {
                    const float c = 0.5f * (in.bbmin[k] + in.bbmax[k]);
                    cmn[k] = std::min(cmn[k], c); cmx[k] = std::max(cmx[k], c);
                }
            }
            int ax = 0;
            for (int k = 1; k < 3; ++k) if (cmx[k] - cmn[k] > cmx[ax] - cmn[ax]) ax = k;
            const std::uint32_t mid = count / 2;
            std::nth_element(order.begin() + first, order.begin() + first + mid, order.begin() + first + count,
                             [&](std::uint32_t a, std::uint32_t b) {
                                 const float ca = inst[a].bbmin[ax] + inst[a].bbmax[ax];
                                 const float cb = inst[b].bbmin[ax] + inst[b].bbmax[ax];
                                 return ca < cb;
                             });
            const std::uint32_t l = self(self, first, mid);
            const std::uint32_t r = self(self, first + mid, count - mid);
            nodes[ni].left = l; nodes[ni].right = r; nodes[ni].count = 0;
            return ni;
        };
        if (!inst.empty()) build(build, 0, static_cast<std::uint32_t>(inst.size()));
    }

    static bool seg_aabb(const float mn[3], const float mx[3], const double a[3], const double d[3]) {
        double t0 = 0.0, t1 = 1.0;
        for (int i = 0; i < 3; ++i) {
            if (std::abs(d[i]) < 1e-12) {
                if (a[i] < mn[i] || a[i] > mx[i]) return false;
            } else {
                const double inv = 1.0 / d[i];
                double u0 = (mn[i] - a[i]) * inv, u1 = (mx[i] - a[i]) * inv;
                if (u0 > u1) std::swap(u0, u1);
                t0 = std::max(t0, u0); t1 = std::min(t1, u1);
                if (t0 > t1) return false;
            }
        }
        return true;
    }

    // True when the segment from -> to crosses any triangle of the scene (any hit counts as an
    // occluder).  Endpoint tolerance t in (1e-4, 1 - 1e-4) avoids self-hits.
    bool occluded(Vec3f from, Vec3f to) const {
        if (nodes.empty()) return false;
        const double a[3]{from.x, from.y, from.z};
        const double d[3]{double(to.x) - from.x, double(to.y) - from.y, double(to.z) - from.z};
        if (d[0] == 0.0 && d[1] == 0.0 && d[2] == 0.0) return false;
        std::uint32_t stack[64];
        int sp = 0;
        stack[sp++] = 0;
        while (sp > 0) {
            const Node &nd = nodes[stack[--sp]];
            if (!seg_aabb(nd.bbmin, nd.bbmax, a, d)) continue;
            if (!nd.count) {
                if (nd.left && sp < 64) stack[sp++] = nd.left;
                if (nd.right && sp < 64) stack[sp++] = nd.right;
                continue;
            }
            for (std::uint32_t k = 0; k < nd.count; ++k) {
                const Instance &in = inst[order[nd.first + k]];
                if (!seg_aabb(in.bbmin, in.bbmax, a, d)) continue;
                if (in.mesh >= meshes.size()) continue;
                const Mesh &me = meshes[in.mesh];
                const std::uint32_t *ix = idx.data() + me.ioff;
                for (std::uint32_t t = 0; t + 2 < me.icount; t += 3) {
                    const Vec3f v0 = xf(in, verts[ix[t]].x, verts[ix[t]].y, verts[ix[t]].z);
                    const Vec3f v1 = xf(in, verts[ix[t + 1]].x, verts[ix[t + 1]].y, verts[ix[t + 1]].z);
                    const Vec3f v2 = xf(in, verts[ix[t + 2]].x, verts[ix[t + 2]].y, verts[ix[t + 2]].z);
                    const double e1[3]{v1.x - v0.x, v1.y - v0.y, v1.z - v0.z};
                    const double e2[3]{v2.x - v0.x, v2.y - v0.y, v2.z - v0.z};
                    const double p[3]{d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0]};
                    const double det = e1[0] * p[0] + e1[1] * p[1] + e1[2] * p[2];
                    if (std::abs(det) < 1e-12) continue;
                    const double inv = 1.0 / det;
                    const double tv[3]{a[0] - v0.x, a[1] - v0.y, a[2] - v0.z};
                    const double u = (tv[0] * p[0] + tv[1] * p[1] + tv[2] * p[2]) * inv;
                    if (u < 0.0 || u > 1.0) continue;
                    const double q[3]{tv[1] * e1[2] - tv[2] * e1[1], tv[2] * e1[0] - tv[0] * e1[2], tv[0] * e1[1] - tv[1] * e1[0]};
                    const double v = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) * inv;
                    if (v < 0.0 || u + v > 1.0) continue;
                    const double tt = (e2[0] * q[0] + e2[1] * q[1] + e2[2] * q[2]) * inv;
                    if (tt > 1e-4 && tt < 1.0 - 1e-4) return true;
                }
            }
        }
        return false;
    }
};

namespace detail {
inline std::uint32_t rd32(const std::uint8_t *p) { std::uint32_t v; std::memcpy(&v, p, 4); return v; }
inline std::uint64_t rd64(const std::uint8_t *p) { std::uint64_t v; std::memcpy(&v, p, 8); return v; }
inline float rdf(const std::uint8_t *p) { float v; std::memcpy(&v, p, 4); return v; }
} // namespace detail

// Parse an MVIS image.  On failure returns false and (optionally) sets *err.
inline bool parse(const std::uint8_t *data, std::size_t len, Scene &out, std::string *err = nullptr) {
    auto fail = [&](const char *m) { if (err) *err = m; return false; };
    out = Scene{};
    if (!data || len < 0x18 || std::memcmp(data, "MVIS", 4) != 0) return fail("bad MVIS magic or too small");
    if (detail::rd32(data + 4) != 1) return fail("unsupported MVIS version");
    const std::uint64_t payload = detail::rd64(data + 8);
    if (payload < 8 || payload + 0x18 != len) return fail("invalid MVIS payload size");
    const std::uint64_t want = detail::rd64(data + 16);
    const std::uint8_t *pl = data + 0x18;
    if (fnv1a64(pl, static_cast<std::size_t>(payload)) != want) return fail("MVIS payload hash mismatch");
    out.hash = want;
    std::size_t pos = 0;
    auto need = [&](std::size_t n) { return n <= payload && pos <= payload - n; };
    if (!need(8)) return fail("truncated MVIS payload");
    const std::uint32_t nm = detail::rd32(pl + pos); pos += 4;
    const std::uint32_t ni = detail::rd32(pl + pos); pos += 4;
    if (nm < 1 || nm > 499999u || ni < 1 || ni > 4999999u) return fail("implausible MVIS mesh/instance counts");
    out.meshes.reserve(nm);
    for (std::uint32_t m = 0; m < nm; ++m) {
        if (!need(8)) return fail("truncated MVIS payload (mesh header)");
        const std::uint32_t vc = detail::rd32(pl + pos); pos += 4;
        const std::uint32_t ic = detail::rd32(pl + pos); pos += 4;
        if (vc > 10000000u || ic > 30000000u || ic % 3 != 0) return fail("invalid MVIS mesh counts");
        Mesh me;
        me.vcount = vc; me.icount = ic;
        me.voff = static_cast<std::uint32_t>(out.verts.size());
        me.ioff = static_cast<std::uint32_t>(out.idx.size());
        if (!need(std::size_t(vc) * 12 + std::size_t(ic) * 4)) return fail("truncated MVIS mesh data");
        out.verts.reserve(out.verts.size() + vc);
        for (std::uint32_t v = 0; v < vc; ++v) {
            const float x = detail::rdf(pl + pos), y = detail::rdf(pl + pos + 4), z = detail::rdf(pl + pos + 8);
            pos += 12;
            if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return fail("non-finite MVIS vertex");
            out.verts.push_back({x, y, z});
            me.bbmin[0] = std::min(me.bbmin[0], x); me.bbmin[1] = std::min(me.bbmin[1], y); me.bbmin[2] = std::min(me.bbmin[2], z);
            me.bbmax[0] = std::max(me.bbmax[0], x); me.bbmax[1] = std::max(me.bbmax[1], y); me.bbmax[2] = std::max(me.bbmax[2], z);
        }
        out.idx.reserve(out.idx.size() + ic);
        for (std::uint32_t i = 0; i < ic; ++i) {
            const std::uint32_t v = detail::rd32(pl + pos); pos += 4;
            if (v >= vc) return fail("MVIS index out of range");
            out.idx.push_back(v);
        }
        out.meshes.push_back(me);
    }
    if (!need(std::size_t(ni) * 52)) return fail("truncated MVIS instance table");
    out.inst.reserve(ni);
    for (std::uint32_t k = 0; k < ni; ++k) {
        const std::uint8_t *r = pl + pos; pos += 52;
        const std::uint32_t mi = detail::rd32(r);
        bool okf = true;
        Instance in; in.mesh = mi;
        for (int f = 0; f < 12; ++f) { in.m[f] = detail::rdf(r + 4 + f * 4); if (!std::isfinite(in.m[f])) okf = false; }
        if (mi >= nm || !okf) continue; // ref skips invalid instances
        const Mesh &me = out.meshes[mi];
        float mn[3]{1e30f, 1e30f, 1e30f}, mx[3]{-1e30f, -1e30f, -1e30f};
        for (int c = 0; c < 8; ++c) {
            const float x = (c & 1) ? me.bbmax[0] : me.bbmin[0];
            const float y = (c & 2) ? me.bbmax[1] : me.bbmin[1];
            const float z = (c & 4) ? me.bbmax[2] : me.bbmin[2];
            const Vec3f w = Scene::xf(in, x, y, z);
            const float wv[3]{w.x, w.y, w.z};
            for (int a = 0; a < 3; ++a) { mn[a] = std::min(mn[a], wv[a]); mx[a] = std::max(mx[a], wv[a]); }
        }
        std::memcpy(in.bbmin, mn, 12); std::memcpy(in.bbmax, mx, 12);
        for (int a = 0; a < 3; ++a) { out.bbmin[a] = std::min(out.bbmin[a], mn[a]); out.bbmax[a] = std::max(out.bbmax[a], mx[a]); }
        out.inst.push_back(in);
    }
    if (out.inst.empty()) return fail("no valid MVIS instances");
    out.build_bvh();
    return true;
}

inline bool load_file(const std::string &path, Scene &out, std::string *err = nullptr) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { if (err) *err = "cannot open map file"; return false; }
    std::vector<std::uint8_t> buf((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return parse(buf.data(), buf.size(), out, err);
}

} // namespace baseline::vischeck
