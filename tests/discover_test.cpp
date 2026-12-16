#include "baseline/diagnostics/discover.hpp"
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>

#define CHECK(x) do { if (!(x)) throw std::runtime_error(std::string("Check failed: ") + #x); } while (false)
using namespace baseline::scout;

int main() {
    try {
        // f32 position candidate: stable while idle, changes on movement.
        std::vector<std::uint8_t> a(96, 0), b(96, 0), m(96, 0), s(96, 0);
        auto put_f32 = [](std::vector<std::uint8_t>& buf, std::size_t off, float x, float y, float z) {
            std::memcpy(buf.data() + off, &x, 4);
            std::memcpy(buf.data() + off + 4, &y, 4);
            std::memcpy(buf.data() + off + 8, &z, 4);
        };
        put_f32(a, 16, 100.f, 200.f, 30.f);
        put_f32(b, 16, 100.f, 200.f, 30.f);
        put_f32(m, 16, 100.f, 260.f, 30.f);
        put_f32(s, 16, 140.f, 200.f, 30.f);
        // Unstable noise triple: changes between the two still samples.
        put_f32(a, 48, 1.f, 2.f, 3.f);
        put_f32(b, 48, 1.5f, 2.f, 3.f);
        put_f32(m, 48, 4.f, 2.f, 3.f);
        put_f32(s, 48, 1.f, 2.f, 3.f);
        // Constant triple: does not move.
        put_f32(a, 80, 7.f, 8.f, 9.f);
        put_f32(b, 80, 7.f, 8.f, 9.f);
        put_f32(m, 80, 7.f, 8.f, 9.f);
        put_f32(s, 80, 7.f, 8.f, 9.f);
        const auto candidates = find_vec3_candidates(a.data(), b.data(), m.data(), s.data(), a.size(), false);
        bool found_position = false;
        for (const auto& c : candidates) {
            if (c.offset == 16 && !c.f64) {
                CHECK(c.stable);
                CHECK(c.moved);
                CHECK(c.changed_components >= 1);
                CHECK(c.strafe_changed);
                CHECK(std::fabs(c.move_delta - 60.0) < 1e-3);
                CHECK(std::fabs(c.strafe_delta - 40.0) < 1e-3);
                found_position = true;
            }
        }
        CHECK(found_position);
        // Ensure unstable candidate is flagged and not treated as positive.
        for (const auto& c : candidates)
            if (c.offset == 48) CHECK(!c.stable);

        // f64 variant.
        std::vector<std::uint8_t> fa(64, 0), fb(64, 0), fm(64, 0), fs(64, 0);
        auto put_f64 = [](std::vector<std::uint8_t>& buf, std::size_t off, double x, double y, double z) {
            std::memcpy(buf.data() + off, &x, 8);
            std::memcpy(buf.data() + off + 8, &y, 8);
            std::memcpy(buf.data() + off + 16, &z, 8);
        };
        put_f64(fa, 8, 10.0, -20.0, 5.0);
        put_f64(fb, 8, 10.0, -20.0, 5.0);
        put_f64(fm, 8, 10.0, -35.0, 5.0);
        put_f64(fs, 8, 25.0, -20.0, 5.0);
        const auto f64cands = find_vec3_candidates(fa.data(), fb.data(), fm.data(), fs.data(), fa.size(), true);
        bool found64 = false;
        for (const auto& c : f64cands)
            if (c.offset == 8 && c.f64 && c.stable && c.moved) {
                CHECK(std::fabs(c.move_delta - 15.0) < 1e-6);
                found64 = true;
            }
        CHECK(found64);
        CHECK(find_vec3_candidates(a.data(), b.data(), m.data(), nullptr, a.size(), false).size() >= 1);

        // Camera helpers.
        float view[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 10, 20, 30, 1};
        const auto origin = row_vector_view_origin(view);
        CHECK(std::fabs(origin[0] + 10.0) < 1e-9);
        CHECK(std::fabs(origin[1] + 20.0) < 1e-9);
        CHECK(std::fabs(origin[2] + 30.0) < 1e-9);
        CHECK(rotation_orthonormality_error(view) < 1e-9);
        CHECK(std::fabs(rotation_determinant(view) - 1.0) < 1e-9);
        view[0] = 2.0f;
        CHECK(rotation_orthonormality_error(view) > 0.5);
        CHECK(std::fabs(rotation_determinant(view) - 2.0) < 1e-9);
        CHECK(std::fabs(max_matrix_delta(view, view, 16)) < 1e-12);
        std::cout << "discover tests passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
