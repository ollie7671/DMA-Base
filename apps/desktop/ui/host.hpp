#pragma once

#include "imgui.h"

namespace goji_app { struct Runtime; }

namespace goji {
struct Host {
    float scale = 1.0f;
    ImTextureID art = 0, pinkArt = 0;
    float artAspect = 1.0f;
    bool minimize = false, close = false;
    int startPage = 0, startTab = 0;
    float startScroll = 0.f;
    bool startPink = false;
    goji_app::Runtime* runtime = nullptr;
    double frame_ms = 16.0;
    bool window_focused = false;
};

struct State;
void loadFonts();
void draw(Host &, State &);
} // namespace goji
