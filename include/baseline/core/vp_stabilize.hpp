#pragma once
#include "baseline/core/snapshot.hpp"
#include <algorithm>
#include <cmath>

namespace baseline {
// Stabiliser for Marathon's view-projection input (live trace 2026-12-20, 250 Hz):
//  - The camera root alternates between two camera objects that share the same view/eye but
//    differ in focal scale: the world camera the user sees (p00/p11 0.79117/1.39095 at rest,
//    FOV setting 105) and a second camera (+4.5% / +5.7% focal, 0.82727/1.47070).  The flip is
//    near-random tick to tick.
//  - The world camera's focal is NOT constant while the player moves: the game applies a smooth
//    dynamic FOV animation (live trace: fx 0.79117 -> 0.60600 -> 0.79117 over ~1 s of
//    movement/stop, ~0.03-0.25% per tick).
// Rules:
//  - View rows (0, 1, 3 normalised by the focal terms) are adopted from every fresh tick at once
//    (no latency while turning/translating).
//  - The held (primary) camera's focal is followed every tick when the incoming focal is within
//    follow_eps of it, so smooth FOV animation is tracked without lag.
//  - A focal further away (the alternating secondary camera, or a real FOV jump such as ADS) is
//    ignored for rendering and adopted only when it persists for adopt_ticks consecutive ticks;
//    its fresh view is still used with the held projection in the meantime.
class VpStabilizer {
public:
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
        const double rfx = nfx / fx_, rfy = nfy / fy_;
        const bool view_changed = view_diff(n, nfx, nfy, cur_, fx_, fy_) > view_eps;
        const bool same_camera = std::fabs(rfx - 1.0) <= follow_eps && std::fabs(rfy - 1.0) <= follow_eps;
        if (same_camera) {
            if (view_changed) {
                cur_ = n; // fresh view and focal
            } else {
                // Same view with a small focal drift (FOV animation while the camera is still):
                // follow the focal by scaling the held focal rows.
                for (int i = 0; i < 4; ++i) {
                    cur_.m[i] = static_cast<float>(double(cur_.m[i]) * rfx);
                    cur_.m[4 + i] = static_cast<float>(double(cur_.m[4 + i]) * rfy);
                }
            }
            fx_ = nfx;
            fy_ = nfy;
            cand_count_ = 0;
            return cur_;
        }
        // Different focal: the alternating secondary camera or a real focal jump.  Keep the held
        // projection on this tick's fresh view; adopt the new focal only if it persists.
        if (cand_count_ > 0 && std::fabs(nfx - cand_fx_) <= cand_eps * nfx && std::fabs(nfy - cand_fy_) <= cand_eps * nfy)
            ++cand_count_;
        else {
            cand_fx_ = nfx;
            cand_fy_ = nfy;
            cand_count_ = 1;
        }
        if (cand_count_ >= adopt_ticks) {
            cur_ = n;
            fx_ = nfx;
            fy_ = nfy;
            cand_count_ = 0;
            return cur_;
        }
        if (view_changed) {
            Matrix out = n;
            for (int i = 0; i < 4; ++i) {
                out.m[i] = static_cast<float>(double(n.m[i]) * (fx_ / nfx));
                out.m[4 + i] = static_cast<float>(double(n.m[4 + i]) * (fy_ / nfy));
            }
            cur_ = out;
        }
        return cur_;
    }
    void reset() {
        have_ = false;
        cand_count_ = 0;
    }
    int adopt_ticks = 8;
    double view_eps = 2e-4;  // normalised-view change above noise: real camera motion
    double follow_eps = 2.5e-2; // relative focal change followed immediately (FOV animation)
    double cand_eps = 1.5e-3;   // tolerance for consecutive ticks to count as the same candidate
private:
    bool have_ = false;
    Matrix cur_{};
    double fx_ = 0, fy_ = 0, cand_fx_ = 0, cand_fy_ = 0;
    int cand_count_ = 0;
};
} // namespace baseline
