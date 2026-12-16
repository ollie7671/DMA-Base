#pragma once
// Portable analysis helpers for the interactive `discover` wizard.
#include "baseline/diagnostics/scout.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace baseline::scout {

using Vec3d = std::array<double, 3>;

inline Vec3d load_vec3_f32(const std::uint8_t* p) {
    return {static_cast<double>(load_le<float>(p)), static_cast<double>(load_le<float>(p + 4)),
            static_cast<double>(load_le<float>(p + 8))};
}

inline Vec3d load_vec3_f64(const std::uint8_t* p) {
    return {load_le<double>(p), load_le<double>(p + 8), load_le<double>(p + 16)};
}

inline double vec3_distance(const Vec3d& a, const Vec3d& b) {
    const double dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

inline bool finite_vec3(const Vec3d& v, double limit = 1e8) {
    for (double c : v)
        if (!std::isfinite(c) || std::fabs(c) > limit) return false;
    return true;
}

struct Vec3Candidate {
    bool f64{};
    std::size_t offset{};
    bool stable{};       // still_a and still_b are equal within tolerance
    bool moved{};        // at least one component changed beyond movement tolerance
    bool strafe_changed{};
    int changed_components{};
    double still_delta{};
    double move_delta{};
    double strafe_delta{};
    Vec3d still{}, moved_values{}, strafe_values{};
};

// Scan a region snapshot for 3-component vectors that stay stable while idle
// and change when the player moves. `strafe` may be null if not captured.
inline std::vector<Vec3Candidate> find_vec3_candidates(
    const std::uint8_t* still_a, const std::uint8_t* still_b,
    const std::uint8_t* moved, const std::uint8_t* strafe,
    std::size_t size, bool f64) {
    std::vector<Vec3Candidate> candidates;
    if (!still_a || !still_b || !moved) return candidates;
    const std::size_t width = f64 ? 8 : 4;
    const std::size_t triple = width * 3;
    if (size < triple) return candidates;
    auto read = [&](const std::uint8_t* buf, std::size_t offset) {
        return f64 ? load_vec3_f64(buf + offset) : load_vec3_f32(buf + offset);
    };
    for (std::size_t offset = 0; offset + triple <= size; offset += width) {
        const Vec3d a = read(still_a, offset), b = read(still_b, offset);
        const Vec3d m = read(moved, offset);
        if (!finite_vec3(a) || !finite_vec3(b) || !finite_vec3(m)) continue;
        if (strafe && !finite_vec3(read(strafe, offset))) continue;
        const Vec3d s = strafe ? read(strafe, offset) : Vec3d{};
        Vec3Candidate c;
        c.f64 = f64; c.offset = offset; c.still = a; c.moved_values = m; c.strafe_values = s;
        // Stability tolerance scales gently with coordinate magnitude.
        for (int k = 0; k < 3; ++k) {
            const double scale = std::max({1.0, std::fabs(a[k]), std::fabs(b[k])});
            const double delta = std::fabs(a[k] - b[k]);
            c.still_delta = std::max(c.still_delta, delta);
            const double move_tol = std::max(0.005, 1e-5 * scale);
            if (std::fabs(m[k] - a[k]) > move_tol) ++c.changed_components;
        }
        c.stable = c.still_delta <= std::max(1e-2, 1e-5 * std::max({1.0, std::fabs(a[0]), std::fabs(a[1]), std::fabs(a[2])}));
        c.moved = c.changed_components > 0;
        c.move_delta = vec3_distance(a, m);
        c.strafe_delta = vec3_distance(a, s);
        if (strafe) {
            int strafe_change = 0;
            for (int k = 0; k < 3; ++k) {
                const double scale = std::max(1.0, std::fabs(a[k]));
                if (std::fabs(s[k] - a[k]) > std::max(0.005, 1e-5 * scale)) ++strafe_change;
            }
            c.strafe_changed = strafe_change > 0;
        }
        candidates.push_back(c);
    }
    return candidates;
}

// Row-vector camera view helpers (memory order: row-major).
inline Vec3d row_vector_view_origin(const float* view) {
    const double v[16] = {
        view[0], view[1], view[2], view[3], view[4], view[5], view[6], view[7],
        view[8], view[9], view[10], view[11], view[12], view[13], view[14], view[15]};
    return {-(v[12] * v[0] + v[13] * v[1] + v[14] * v[2]),
            -(v[12] * v[4] + v[13] * v[5] + v[14] * v[6]),
            -(v[12] * v[8] + v[13] * v[9] + v[14] * v[10])};
}

inline double rotation_orthonormality_error(const float* view) {
    double error = 0;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            double dot = 0;
            for (int k = 0; k < 3; ++k) dot += static_cast<double>(view[i * 4 + k]) * view[j * 4 + k];
            error = std::max(error, std::fabs(dot - (i == j ? 1.0 : 0.0)));
        }
    return error;
}

inline double rotation_determinant(const float* view) {
    const double a = view[0], b = view[1], c = view[2], d = view[4], e = view[5], f = view[6],
                 g = view[8], h = view[9], i = view[10];
    return a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
}

inline double max_matrix_delta(const float* a, const float* b, std::size_t count) {
    double delta = 0;
    for (std::size_t i = 0; i < count; ++i)
        delta = std::max(delta, std::fabs(static_cast<double>(a[i]) - b[i]));
    return delta;
}

} // namespace baseline::scout
