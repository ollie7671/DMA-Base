#pragma once
#include "imgui.h"
#include <cmath>
#include <initializer_list>

namespace goji {

enum class Icon {
    Eye,
    Aim,
    Plug,
    Settings,
    Pulse,
    File,
    Grid,
    Search,
    Layers,
    Chevron,
    Minimize,
    Close,
    Reset,
    Box,
    Tag,
    Scan,
    Expand,
    Check,
    Sliders,
    Palette,
    Camera,
    Clock,
    Monitor,
    Bolt,
    Mouse,
    Info,
    Code,
    Chart,
    Spark,
    User,
    Map,
    Copy,
    Shield,
    Arrow,
    Plus,
    Minus,
    Hide
};

// Geometry is in a 24-unit square. Paths use unrounded coordinates so that
// diagonals and circular details share a center at fractional DPI scales.
inline void icon(ImDrawList *d, Icon glyph, ImVec2 center, float size, ImU32 color) {
    const float s = size / 24.f;
    const float width = 1.8f * s;
    constexpr float pi = 3.14159265f;
    constexpr ImDrawFlags open = ImDrawFlags_CapSquare | ImDrawFlags_AALineEnds;
    auto p = [=](float x, float y) { return ImVec2(center.x + (x - 12) * s, center.y + (y - 12) * s); };
    auto stroke = [&](bool closed = false) {
        d->PathStroke(color, width, closed ? ImDrawFlags_Closed : open);
    };
    auto path = [&](std::initializer_list<ImVec2> points, bool closed = false) {
        for (auto v : points)
            d->PathLineTo(p(v.x, v.y));
        stroke(closed);
    };
    auto line = [&](float x, float y, float u, float v) { path({{x, y}, {u, v}}); };
    auto ring = [&](float x, float y, float r) {
        d->PathArcTo(p(x, y), r * s, 0, 2 * pi * 23 / 24, 23);
        stroke(true);
    };
    auto dot = [&](float x, float y, float r = 1.2f) { d->AddCircleFilled(p(x, y), r * s, color, 12); };
    auto rect = [&](float x, float y, float u, float v, float radius) {
        d->PathRect(p(x, y), p(u, v), radius * s);
        stroke(true);
    };
    auto curve = [&](float x, float y, float u, float v, float a, float b) {
        d->PathBezierCubicCurveTo(p(x, y), p(u, v), p(a, b), 8);
    };

    switch (glyph) {
    case Icon::Eye:
        d->PathLineTo(p(2, 12));
        curve(7, 2.5f, 17, 2.5f, 22, 12);
        curve(17, 21.5f, 7, 21.5f, 2, 12);
        stroke();
        ring(12, 12, 3.2f);
        break;
    case Icon::Hide:
        d->PathLineTo(p(5.8f, 7.3f));
        curve(4.2f, 8.5f, 3, 10, 2, 12);
        curve(5, 18, 12, 21, 16.7f, 17.3f);
        stroke();
        d->PathLineTo(p(9.5f, 5.3f));
        curve(14.7f, 4, 19, 6.5f, 22, 12);
        d->PathLineTo(p(20.1f, 14.7f));
        stroke();
        d->PathArcTo(center, 3.1f * s, pi * .25f, pi * 1.25f, 10);
        stroke();
        line(3, 3, 21, 21);
        break;
    case Icon::Aim:
        ring(12, 12, 7.7f);
        line(2, 12, 7, 12);
        line(17, 12, 22, 12);
        line(12, 2, 12, 7);
        line(12, 17, 12, 22);
        dot(12, 12);
        break;
    case Icon::Plug:
        line(14, 8, 18, 4);
        line(17, 11, 21, 7);
        line(10, 5, 20, 15);
        d->PathLineTo(p(11, 6));
        d->PathLineTo(p(7, 10));
        curve(1.7f, 15.3f, 9.7f, 23.3f, 15, 18);
        d->PathLineTo(p(19, 14));
        stroke();
        line(7, 18, 3, 22);
        break;
    case Icon::Settings:
        for (int i = 0; i < 8; ++i) {
            const float a = i * pi / 4;
            for (float offset : {-.26f, -.14f, .14f, .26f}) {
                const float r = std::abs(offset) < .2f ? 10.f : 7.8f;
                d->PathLineTo(p(12 + r * std::cos(a + offset), 12 + r * std::sin(a + offset)));
            }
        }
        stroke(true);
        ring(12, 12, 3.2f);
        break;
    case Icon::Pulse:
        path({{2, 12}, {6, 12}, {9, 3}, {14, 21}, {17, 12}, {22, 12}});
        break;
    case Icon::File:
        path({{5, 2.5f}, {14, 2.5f}, {20, 8.5f}, {20, 21.5f}, {5, 21.5f}}, true);
        path({{14, 3}, {14, 8.5f}, {19, 8.5f}});
        line(9, 12.5f, 16, 12.5f);
        line(9, 16.5f, 14, 16.5f);
        break;
    case Icon::Grid:
        for (float x : {3.f, 14.f})
            for (float y : {3.f, 14.f})
                rect(x, y, x + 7, y + 7, 1.6f);
        break;
    case Icon::Search:
        ring(10.5f, 10.5f, 7.2f);
        line(16, 16, 21, 21);
        break;
    case Icon::Layers:
        path({{2.5f, 7.5f}, {12, 2.7f}, {21.5f, 7.5f}, {12, 12.3f}}, true);
        for (float y : {12.f, 16.5f})
            path({{3, y}, {12, y + 4.5f}, {21, y}});
        break;
    case Icon::Chevron:
        path({{6, 9}, {12, 15}, {18, 9}});
        break;
    case Icon::Minimize:
    case Icon::Minus:
        line(5, 12, 19, 12);
        break;
    case Icon::Close:
        line(5, 5, 19, 19);
        line(5, 19, 19, 5);
        break;
    case Icon::Reset:
        d->PathArcTo(center, 8.3f * s, -.86f * pi, .82f * pi, 32);
        stroke();
        path({{3.5f, 3}, {3.5f, 9}, {9.5f, 9}});
        break;
    case Icon::Box:
    case Icon::Scan:
    case Icon::Expand:
        for (float a : {-1.f, 1.f})
            for (float b : {-1.f, 1.f}) {
                d->PathLineTo(p(12 + 4 * a, 12 + 9 * b));
                d->PathLineTo(p(12 + 7 * a, 12 + 9 * b));
                d->PathBezierQuadraticCurveTo(p(12 + 9 * a, 12 + 9 * b), p(12 + 9 * a, 12 + 7 * b), 4);
                d->PathLineTo(p(12 + 9 * a, 12 + 4 * b));
                stroke();
            }
        if (glyph == Icon::Scan)
            line(3, 12, 21, 12);
        if (glyph == Icon::Box)
            for (float k : {3.f, 21.f}) {
                line(11.4f, k, 12.6f, k);
                line(k, 11.4f, k, 12.6f);
            }
        break;
    case Icon::Tag:
        path({{3, 3}, {12, 3}, {21.5f, 12.5f}, {12.5f, 21.5f}, {3, 12}}, true);
        dot(7.6f, 7.6f, 1.45f);
        break;
    case Icon::Check:
        path({{4, 12}, {9, 17}, {20, 6}});
        break;
    case Icon::Sliders:
        for (float y : {5.f, 12.f, 19.f}) {
            const float x = y == 12 ? 15.5f : 8.5f;
            line(3, y, x - 2.8f, y);
            ring(x, y, 2.35f);
            line(x + 2.8f, y, 21, y);
        }
        break;
    case Icon::Palette:
        d->PathLineTo(p(12, 2.5f));
        curve(24, 2.5f, 25, 16.5f, 16, 14.6f);
        curve(11, 13.5f, 18, 21.5f, 12, 21.5f);
        curve(-.6f, 21.5f, -.6f, 2.5f, 12, 2.5f);
        stroke();
        dot(7, 13);
        dot(8, 8);
        dot(13, 6.8f);
        dot(17, 10);
        break;
    case Icon::Camera:
        path({{3, 7}, {7.5f, 7}, {9.5f, 4}, {14.5f, 4}, {16.5f, 7}, {21, 7}, {21, 20}, {3, 20}}, true);
        ring(12, 13, 3.6f);
        break;
    case Icon::Clock:
        ring(12, 12, 9.2f);
        path({{12, 6.5f}, {12, 12}, {15.5f, 14}});
        break;
    case Icon::Monitor:
        rect(2.5f, 3.5f, 21.5f, 16.5f, 2);
        line(12, 17, 12, 20);
        line(8, 20.5f, 16, 20.5f);
        break;
    case Icon::Bolt:
        path({{14, 2}, {4, 13.5f}, {11, 13.5f}, {10, 22}, {20, 10.5f}, {13, 10.5f}}, true);
        break;
    case Icon::Mouse:
        rect(5, 2.5f, 19, 21.5f, 7);
        line(12, 6.5f, 12, 10);
        break;
    case Icon::Info:
        ring(12, 12, 9.2f);
        dot(12, 8);
        line(12, 12, 12, 16);
        break;
    case Icon::Code:
        path({{7, 7}, {2, 12}, {7, 17}});
        path({{17, 7}, {22, 12}, {17, 17}});
        line(14, 4, 10, 20);
        break;
    case Icon::Chart:
        path({{3, 3}, {3, 21}, {21, 21}});
        line(8, 16, 8, 12);
        line(13, 16, 13, 5);
        line(18, 16, 18, 9);
        break;
    case Icon::Spark:
        d->PathLineTo(p(12, 2));
        curve(13.5f, 9, 15, 10.5f, 22, 12);
        curve(15, 13.5f, 13.5f, 15, 12, 22);
        curve(10.5f, 15, 9, 13.5f, 2, 12);
        curve(9, 10.5f, 10.5f, 9, 12, 2);
        stroke();
        break;
    case Icon::User:
        ring(12, 7.2f, 4.2f);
        d->PathLineTo(p(4, 21));
        curve(4, 12, 20, 12, 20, 21);
        stroke();
        break;
    case Icon::Map:
        path({{3, 5.5f}, {9, 3}, {15, 5.5f}, {21, 3}, {21, 18.5f}, {15, 21}, {9, 18.5f}, {3, 21}}, true);
        line(9, 3.5f, 9, 18);
        line(15, 6, 15, 20.5f);
        break;
    case Icon::Copy:
        rect(8, 8, 21, 21, 2);
        path({{4.5f, 16}, {3, 16}, {3, 3}, {16, 3}, {16, 4.5f}});
        break;
    case Icon::Shield:
        d->PathLineTo(p(12, 2.3f));
        d->PathLineTo(p(20, 5.5f));
        curve(20, 14.5f, 20, 17, 12, 21.7f);
        curve(4, 17, 4, 14.5f, 4, 5.5f);
        stroke(true);
        break;
    case Icon::Arrow:
        line(3, 12, 20, 12);
        path({{14, 5.5f}, {20.5f, 12}, {14, 18.5f}});
        break;
    case Icon::Plus:
        line(4, 12, 20, 12);
        line(12, 4, 12, 20);
        break;
    }
}

} // namespace goji
