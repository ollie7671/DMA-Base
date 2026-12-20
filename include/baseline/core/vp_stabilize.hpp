#pragma once
#include "baseline/core/snapshot.hpp"
#include <algorithm>
#include <cmath>

namespace baseline {
// Stabiliser for Marathon's view-projection input (live trace 2026-12-20, 250 Hz):
//  - The camera root alternates between two camera objects that share the same view/eye:
//      * the rendered world camera: focal ratio fy/fx equals the screen aspect (live 16:9:
//        0.82727/1.47071, ratio 1.7778) and its focal animates with the dynamic FOV while the
//        player moves (0.82727 -> 0.63623 -> 0.82727);
//      * a secondary camera object with a different aspect (live 1.7581 = 0.79117/1.39095,
//        1.7708 at widest FOV) and ~4.5% smaller focal.  Using it drew off-centre bones ~4.5%
//        closer to the screen centre than the rendered models.
//    The two flip near-random tick to tick.
// Rules:
//  - A tick from the rendered camera (fy/fx == screen aspect) is always adopted: its view rows
//    immediately and its focal every tick (dynamic FOV animation followed without lag).
//  - A tick from the other camera still contributes its fresh view rows (scaled to the held
//    projection) but its focal is never adopted once the rendered camera has been seen.
//  - Fallback when the aspect never matches any tick (overlay window aspect differs from the
//    game's render aspect): the first focal is held, small focal drift (<= follow_eps) is
//    followed every tick, and a persistent different focal is adopted after adopt_ticks ticks.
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
            seen_render_ = aspect > 0.1 && std::fabs((nfy / nfx) / aspect - 1.0) <= aspect_eps;
            return cur_;
        }
        const double rfx = nfx / fx_, rfy = nfy / fy_;
        const bool view_changed = view_diff(n, nfx, nfy, cur_, fx_, fy_) > view_eps;
        const bool n_render = aspect > 0.1 && std::fabs((nfy / nfx) / aspect - 1.0) <= aspect_eps;
        const bool follow = n_render ||
                            (!seen_render_ && std::fabs(rfx - 1.0) <= follow_eps && std::fabs(rfy - 1.0) <= follow_eps);
        if (follow) {
            // Rendered camera (or fallback drift): adopt the fresh view and the incoming focal.
            if (view_changed) {
                cur_ = n;
            } else {
                for (int i = 0; i < 4; ++i) {
                    cur_.m[i] = static_cast<float>(double(cur_.m[i]) * rfx);
                    cur_.m[4 + i] = static_cast<float>(double(cur_.m[4 + i]) * rfy);
                }
            }
            fx_ = nfx;
            fy_ = nfy;
            cand_count_ = 0;
            if (n_render) seen_render_ = true;
            return cur_;
        }
        // Other camera object (or an aspect-less fallback).  Keep the held projection on this
        // tick's fresh view; adopt the incoming focal only in fallback mode if it persists.
        if (cand_count_ > 0 && std::fabs(nfx - cand_fx_) <= cand_eps * nfx && std::fabs(nfy - cand_fy_) <= cand_eps * nfy)
            ++cand_count_;
        else {
            cand_fx_ = nfx;
            cand_fy_ = nfy;
            cand_count_ = 1;
        }
        if (cand_count_ >= adopt_ticks && !seen_render_) {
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
        seen_render_ = false;
        cand_count_ = 0;
    }
    int adopt_ticks = 8;
    double aspect = 16.0 / 9.0; // screen / overlay aspect ratio (fy/fx of the rendered camera)
    double aspect_eps = 2e-3;   // relative tolerance for "this tick is the rendered camera"
    double view_eps = 2e-4;     // normalised-view change above noise: real camera motion
    double follow_eps = 2.5e-2; // fallback (no aspect match): focal drift followed immediately
    double cand_eps = 1.5e-3;   // tolerance for consecutive ticks to count as the same candidate
private:
    bool have_ = false, seen_render_ = false;
    Matrix cur_{};
    double fx_ = 0, fy_ = 0, cand_fx_ = 0, cand_fy_ = 0;
    int cand_count_ = 0;
};
} // namespace baseline
