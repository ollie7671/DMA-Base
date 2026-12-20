#pragma once
#include "baseline/core/snapshot.hpp"
#include <algorithm>
#include <cmath>

namespace baseline {
// Stabiliser for Marathon's view-projection input.  The game's camera root alternates between two
// camera objects that share the same view/eye but differ in projection scale (p00/p11 0.79117/
// 1.39095 vs 0.82727/1.47071, FOV ~104 vs ~101 deg) on a near-random tick-to-tick schedule.
// The view part (rows 0, 1 and 3 normalised by the focal terms) is taken from every fresh tick
// immediately, so boxes/bones follow the camera with zero added latency while the mouse moves.
// Only the projection scale is debounced: the incoming scale replaces the held one after it has
// persisted for `adopt_ticks` consecutive ticks, so the alternating camera objects do not wobble
// the whole frame while the view is still.
class VpStabilizer {
public:
    // Focal terms of the column-vector VP matrix: row0.xyz = p00 * (view col0 xyz), row1.xyz =
    // p11 * (view col1 xyz).  The two alternating cameras differ only in p00/p11 (and row2 depth).
    static double fx(const Matrix &m) {
        return std::sqrt(double(m.m[0]) * m.m[0] + double(m.m[1]) * m.m[1] + double(m.m[2]) * m.m[2]);
    }
    static double fy(const Matrix &m) {
        return std::sqrt(double(m.m[4]) * m.m[4] + double(m.m[5]) * m.m[5] + double(m.m[6]) * m.m[6]);
    }
    // Max element difference of the projection-normalised view rows (0, 1, 3).  Rows 0/1 are
    // divided by the focal terms; row 3 (-view col2) carries no projection scale.
    static double view_diff(const Matrix &a, double afx, double afy, const Matrix &b, double bfx, double bfy) {
        double d = 0;
        for (int i = 0; i < 4; ++i) {
            d = std::max(d, std::fabs(double(a.m[i]) / afx - double(b.m[i]) / bfx));
            d = std::max(d, std::fabs(double(a.m[4 + i]) / afy - double(b.m[4 + i]) / bfy));
            d = std::max(d, std::fabs(double(a.m[12 + i]) - double(b.m[12 + i])));
        }
        return d;
    }
    // Feed one raw VP sample; returns the stabilised VP to render with this tick.
    Matrix update(const Matrix &n) {
        const double nfx = fx(n), nfy = fy(n);
        if (!(nfx > 0.05) || !(nfy > 0.05)) return have_ ? cur_ : n;
        if (!have_) {
            cur_ = n;
            fx_ = nfx;
            fy_ = nfy;
            have_ = true;
            return cur_;
        }
        const bool view_changed = view_diff(n, nfx, nfy, cur_, fx_, fy_) > view_eps;
        if (view_changed) {
            // Camera moved / turned: adopt the fresh view now, keep the debounced projection scale.
            Matrix out = n;
            for (int i = 0; i < 4; ++i) {
                out.m[i] = static_cast<float>(double(n.m[i]) * (fx_ / nfx));
                out.m[4 + i] = static_cast<float>(double(n.m[4 + i]) * (fy_ / nfy));
            }
            cur_ = out;
        }
        const bool proj_diff = std::fabs(nfx / fx_ - 1.0) > proj_eps || std::fabs(nfy / fy_ - 1.0) > proj_eps;
        if (proj_diff) {
            if (cand_count_ > 0 && std::fabs(nfx - cand_fx_) <= 1e-4 * nfx && std::fabs(nfy - cand_fy_) <= 1e-4 * nfy)
                ++cand_count_;
            else {
                cand_fx_ = nfx;
                cand_fy_ = nfy;
                cand_count_ = 1;
            }
            if (cand_count_ >= adopt_ticks) {
                const double sx = cand_fx_ / fx_, sy = cand_fy_ / fy_;
                for (int i = 0; i < 4; ++i) {
                    cur_.m[i] = static_cast<float>(double(cur_.m[i]) * sx);
                    cur_.m[4 + i] = static_cast<float>(double(cur_.m[4 + i]) * sy);
                }
                fx_ = cand_fx_;
                fy_ = cand_fy_;
                cand_count_ = 0;
            }
        } else {
            cand_count_ = 0;
        }
        return cur_;
    }
    void reset() {
        have_ = false;
        cand_count_ = 0;
    }
    int adopt_ticks = 8;
    double view_eps = 2e-4; // normalised-view change above noise: treat as real camera motion
    double proj_eps = 2e-3; // relative focal change above which a projection switch is considered
private:
    bool have_ = false;
    Matrix cur_{};
    double fx_ = 0, fy_ = 0, cand_fx_ = 0, cand_fy_ = 0;
    int cand_count_ = 0;
};
} // namespace baseline
