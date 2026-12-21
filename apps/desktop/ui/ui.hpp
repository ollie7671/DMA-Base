#pragma once
#include "host.hpp"
#include "icons.hpp"
#include "../runtime.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

namespace goji {
using Color = ImU32;
constexpr Color rgb(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }
constexpr Color ice = rgb(58, 199, 255), rose = rgb(255, 94, 172), white = rgb(242, 245, 251);
constexpr Color body = rgb(24, 25, 33), shell = rgb(16, 17, 23), panel = rgb(18, 19, 26),
                well = rgb(29, 31, 41);
constexpr Color line = rgb(42, 44, 56), edge = rgb(49, 52, 67), label = rgb(203, 207, 220),
                muted = rgb(147, 153, 174);
inline Color alpha(Color c, int a) { return (c & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT); }
// Player-facing pages only: the lab / performance / diagnostics / misc / fuser pages were
// development tools and are no longer part of the menu.
inline const char *pages[] = {"Visuals", "Aim", "Connection", "Settings", "Configs"};
inline const char *visualTabs[] = {"Players", "Team", "Enemies", "Loot", "World", "Server"};
inline const char *profiles[] = {"Default profile", "Minimal", "Detailed"};
inline constexpr Icon pageIcons[] = {Icon::Eye, Icon::Aim, Icon::Plug, Icon::Settings, Icon::Layers};
constexpr int page_count = 5;
// Vertical scroll range (logical px) of each page's content; 0 = fits without scrolling.
float page_scroll_max(int page);

struct State {
    goji_app::Runtime *runtime = nullptr;
    int page = 0, tab = 0, profile = 0;
    bool pink = false, expanded = false, showTips = true, reduceMotion = false;
    float scroll = 0.f, scroll_target = 0.f;
    float initial_scroll = 0.f; // first-page scroll (capture shots)
    char search[100] = {};
    goji_app::UiProfile &cfg() { return runtime->profiles[profile]; }
    const goji_app::UiProfile &cfg() const { return runtime->profiles[profile]; }
    Color accent() const { return pink ? rose : ice; }
    void reset(int i) {
        runtime->reset_profile(i);
        if (i == profile) pink = cfg().settings.evolved;
    }
    explicit State(Host &h, goji_app::Runtime *rt)
        : runtime(rt), page(std::clamp(h.startPage, 0, page_count - 1)), tab(std::clamp(h.startTab, 0, 5)) {
        if (h.startPink) cfg().settings.evolved = true;
        pink = cfg().settings.evolved;
        initial_scroll = h.startScroll;
    }
};
extern ImFont *normal, *bold, *logo;
struct UI {
    Host &host;
    State &state;
    ImDrawList *d;
    ImVec2 origin;
    float s;
    float scroll = 0.f;
    Color accent;
    explicit UI(Host &h, State &st)
        : host(h), state(st), d(ImGui::GetWindowDrawList()), origin(ImGui::GetWindowPos()), s(h.scale),
          accent(st.accent()) {}
    // Logical y -> screen y, shifted up by the page scroll offset (0 for rail/header/title).
    ImVec2 pt(float x, float y) const { return {origin.x + x * s, origin.y + (y - scroll) * s}; }
    ImVec2 sz(float w, float h) const { return {w * s, h * s}; }
    ImVec2 snap(float x, float y) const {
        return {origin.x + std::round(x * s), origin.y + std::round((y - scroll) * s)};
    }
    void fill(float x, float y, float w, float h, Color c, float r = 0) {
        d->AddRectFilled(snap(x, y), snap(x + w, y + h), c, r * s);
    }
    void border(float x, float y, float w, float h, Color c, float r = 0, float weight = 1) {
        d->AddRect(snap(x, y), snap(x + w, y + h), c, r * s, weight * s);
    }
    void stroke(float x, float y, float X, float Y, Color c, float weight = 1) {
        d->AddLine(snap(x, y), snap(X, Y), c, weight * s);
    }
    void dot(float x, float y, float r, Color c) { d->AddCircleFilled(pt(x, y), r * s, c, 32); }
    void glyph(Icon i, float x, float y, float sz, Color c) { icon(d, i, pt(x, y), sz * s, c); }
    float width(const char *t, float size, ImFont *font) const {
        return font->CalcTextSizeA(size * s, 10000, 0, t).x / s;
    }
    void text(float x, float y, const char *t, Color c = label, float sz = 16, ImFont *f = nullptr,
              float align = 0) {
        if (!f)
            f = normal;
        if (align != 0)
            x -= align * width(t, sz, f);
        d->AddText(f, sz * s, snap(x, y - sz * .5f), c, t);
    }
    void center(float x, float y, const char *t, Color c, float sz, ImFont *f = nullptr) {
        text(x, y, t, c, sz, f, .5f);
    }
    void right(float x, float y, const char *t, Color c = muted, float sz = 15, ImFont *f = nullptr) {
        text(x, y, t, c, sz, f, 1);
    }
    bool hit(const char *id, float x, float y, float w, float h);
    void tip(const char *t);
    bool tool(const char *id, Icon i, float x, float y, const char *hint, bool active = false);
    bool button(const char *id, float x, float y, float w, bool primary = false);
    void card(float x, float y, float w, float h, const char *title, Icon i);
    void toggle(const char *id, bool &v, float x, float cy, float w, bool showLabel = true);
    void slider(const char *id, float &v, float lo, float hi, float step, const char *fmt, float x, float cy,
                float w);
    template <class T>
    void slider_num(const char *id, T &value, double lo, double hi, double step, const char *fmt, float x,
                    float cy, float w) {
        float v = static_cast<float>(value);
        slider(id, v, static_cast<float>(lo), static_cast<float>(hi), static_cast<float>(step), fmt, x, cy, w);
        if constexpr (std::is_integral<T>::value) {
            T next = static_cast<T>(std::llround(v));
            if (next != value) value = next;
        } else {
            T next = static_cast<T>(v);
            if (next != value) value = next;
        }
    }
    bool choose(const char *id, int &value, const char *const *options, int count, float x, float cy, float w,
                Icon leading = Icon::Chevron, bool theme = false);
    bool combo(const char *id, int &value, std::initializer_list<const char *> items, float x, float cy,
               float w);
    void color_swatch(const char *id, std::array<float, 4> &color, bool &custom, float x, float cy, float w,
                      const std::array<float, 4> *fallback = nullptr);
    // Custom key bind: shows the bound key name (VK code), click and press any key to rebind; Esc cancels.
    bool key_bind(const char *id, int &key, float x, float cy, float w, const int *conflict1 = nullptr,
                  const int *conflict2 = nullptr, bool lab = false);
    void rail();
    void header();
    void searchBox();
    void title();
    void visual();
    void preview(bool big);
    void lab();
    void aim();
    void connection();
    void settings();
    void configs();
    void performance();
    void diagnostics();
    void misc();
    void fuser();
    void content();
};
void apply_style(float scale, Color a);
} // namespace goji
