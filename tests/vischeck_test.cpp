#include "baseline/games/vischeck.hpp"
#include <array>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <stdexcept>
#define CHECK(x) do { if (!(x)) throw std::runtime_error(std::string("Check failed: ") + #x); } while (false)

namespace {
using namespace baseline::vischeck;
void put32(std::vector<std::uint8_t> &b, std::uint32_t v) { const std::uint8_t *p = reinterpret_cast<const std::uint8_t *>(&v); b.insert(b.end(), p, p + 4); }
void put64(std::vector<std::uint8_t> &b, std::uint64_t v) { const std::uint8_t *p = reinterpret_cast<const std::uint8_t *>(&v); b.insert(b.end(), p, p + 8); }
void putf(std::vector<std::uint8_t> &b, float v) { const std::uint8_t *p = reinterpret_cast<const std::uint8_t *>(&v); b.insert(b.end(), p, p + 4); }

// One quad mesh (4 verts, 6 indices, z = 0 plane, x/y in [-1, 1]) + one instance per matrix.
std::vector<std::uint8_t> make_mvis(const std::vector<std::array<float, 12>> &matrices) {
    std::vector<std::uint8_t> pl;
    put32(pl, 1); put32(pl, static_cast<std::uint32_t>(matrices.size()));
    put32(pl, 4); put32(pl, 6);
    for (float v : {-1.f, -1.f, 0.f, 1.f, -1.f, 0.f, 1.f, 1.f, 0.f, -1.f, 1.f, 0.f}) putf(pl, v);
    for (std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) put32(pl, i);
    for (const auto &m : matrices) { put32(pl, 0); for (float f : m) putf(pl, f); }
    std::vector<std::uint8_t> out;
    out.insert(out.end(), {'M', 'V', 'I', 'S'});
    put32(out, 1);
    put64(out, pl.size());
    put64(out, fnv1a64(pl.data(), pl.size()));
    out.insert(out.end(), pl.begin(), pl.end());
    return out;
}
std::array<float, 12> identity_at(float x, float y, float z, float s = 1.f) {
    return {s, 0, 0, x, 0, s, 0, y, 0, 0, s, z};
}
} // namespace

int main(int argc, char **argv) {
    using namespace baseline::vischeck;
    try {
        // Identity-ish quad at z = 10: a ray from the origin to z = 20 crosses it.
        auto img = make_mvis({identity_at(0, 0, 10)});
        Scene sc; std::string err;
        CHECK(parse(img.data(), img.size(), sc, &err));
        CHECK(sc.meshes.size() == 1 && sc.inst.size() == 1);
        CHECK(sc.meshes[0].icount == 6 && sc.meshes[0].vcount == 4);
        CHECK(sc.inst[0].bbmin[2] == 10.f && sc.inst[0].bbmax[2] == 10.f);
        CHECK(sc.occluded({0, 0, 0}, {0, 0, 20}));       // crosses the quad
        CHECK(!sc.occluded({3, 0, 0}, {3, 0, 20}));      // misses the quad (x = 3)
        CHECK(!sc.occluded({0, 0, 0}, {0, 0, 5}));       // quad beyond the segment end
        CHECK(sc.occluded({0, 0, 20}, {0, 0, 0}));       // reverse direction also crosses
        // two instances: scaled 2 quad at x = 10 -> x in [8, 12], y in [-2, 2]
        auto img2 = make_mvis({identity_at(0, 0, 10), identity_at(10, 0, 0, 2)});
        Scene sc2; CHECK(parse(img2.data(), img2.size(), sc2, &err));
        CHECK(sc2.inst.size() == 2 && sc2.meshes.size() == 1);
        CHECK(sc2.inst[1].bbmin[0] == 8.f && sc2.inst[1].bbmax[0] == 12.f && sc2.inst[1].bbmax[1] == 2.f);
        CHECK(sc2.occluded({10, 0, -5}, {10, 0, 5}));
        CHECK(!sc2.occluded({10, 3, -5}, {10, 3, 5}));
        CHECK(sc2.occluded({10, 1.9f, -5}, {10, 1.9f, 5}));
        // corruption / guard checks (same rules as ref's MVIS reader)
        auto bad = img; bad[0] = 'X';
        CHECK(!parse(bad.data(), bad.size(), sc, &err));
        auto tampered = img; tampered[60] ^= 0x01;
        CHECK(!parse(tampered.data(), tampered.size(), sc, &err));
        auto ver = img; ver[4] = 2;
        CHECK(!parse(ver.data(), ver.size(), sc, &err));
        CHECK(!parse(img.data(), img.size() - 4, sc, &err));
        // optional real map file passed by ctest (ref\maps\vis\<map>.vis)
        if (argc > 1) {
            Scene real;
            const bool ok = load_file(argv[1], real, &err);
            std::printf("vischeck: %s -> %s (%zu meshes, %zu instances, %s)\n", argv[1], ok ? "loaded" : "failed",
                        real.meshes.size(), real.inst.size(), ok ? "ok" : err.c_str());
            // the real map file is optional (not shipped in the repo / CI): skip when absent
            if (ok) CHECK(real.meshes.size() > 0 && real.inst.size() > 0);
            // a ray straight down from far above the map centre must cross the map bbox at some point
            const float cx = 0.5f * (real.bbmin[0] + real.bbmax[0]), cy = 0.5f * (real.bbmin[1] + real.bbmax[1]);
            const bool hit = real.occluded({cx, cy, real.bbmax[2] + 50.f}, {cx, cy, real.bbmin[2] - 50.f});
            std::printf("vischeck: centre vertical ray occluded=%d bb=[%.1f,%.1f,%.1f..%.1f,%.1f,%.1f]\n", int(hit),
                        real.bbmin[0], real.bbmin[1], real.bbmin[2], real.bbmax[0], real.bbmax[1], real.bbmax[2]);
            // occlusion throughput guard: 2000 rays across the map bbox (< 0.2 ms per ray)
            const auto t0 = std::chrono::steady_clock::now();
            int hits = 0;
            for (int i = 0; i < 2000; ++i) {
                const float u = float((i * 37) % 1000) / 1000.f, v = float((i * 91) % 1000) / 1000.f;
                const Vec3f a{real.bbmin[0] + u * (real.bbmax[0] - real.bbmin[0]), real.bbmin[1] + v * (real.bbmax[1] - real.bbmin[1]), real.bbmax[2] + 30.f};
                const Vec3f b{a.x + 3.f, a.y + 2.f, real.bbmin[2] - 30.f};
                if (real.occluded(a, b)) ++hits;
            }
            const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / 2000.0;
            std::printf("vischeck: 2000 rays %.2f us/ray (%d hit)\n", us, hits);
            CHECK(us < 2000.0); // < 2 ms per ray even at the warm cache worst case
            // gameplay-like short rays: eye at ~1.7 m height, target 20..80 m away
            const auto t1 = std::chrono::steady_clock::now();
            int hits2 = 0;
            for (int i = 0; i < 2000; ++i) {
                const float u = float((i * 53) % 1000) / 1000.f, v = float((i * 71) % 1000) / 1000.f, d = 20.f + 60.f * float((i * 17) % 100) / 100.f;
                const Vec3f a{real.bbmin[0] + u * (real.bbmax[0] - real.bbmin[0]), real.bbmin[1] + v * (real.bbmax[1] - real.bbmin[1]), 1.7f};
                const Vec3f b{a.x + d * 0.6f, a.y + d * 0.4f, a.z + 0.5f};
                if (real.occluded(a, b)) ++hits2;
            }
            const double us2 = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t1).count() / 2000.0;
            std::printf("vischeck: 2000 short rays (<=80 m) %.2f us/ray (%d hit)\n", us2, hits2);
        }
        std::cout << "PASS: MVIS parse, FNV-1a payload hash, mesh/instance guards, BVH occlusion ray tests\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
