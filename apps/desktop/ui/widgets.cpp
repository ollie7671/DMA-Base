#include "ui.hpp"
#include <stdexcept>

namespace goji {
bool UI::hit(const char *id, float x, float y, float w, float h) {
    ImGui::SetCursorScreenPos(snap(x, y));
    bool pressed = ImGui::InvisibleButton(id, sz(w, h), ImGuiButtonFlags_EnableNav);
    if (ImGui::IsItemHovered())
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return pressed;
}
void UI::tip(const char *t) {
    if (t && state.showTips &&
        ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_NoSharedDelay))
        ImGui::SetTooltip("%s", t);
}
bool UI::tool(const char *id, Icon i, float x, float y, const char *hint, bool active) {
    bool r = hit(id, x - 16, y - 16, 32, 32);
    bool over = ImGui::IsItemHovered();
    if (over || active)
        fill(x - 16, y - 16, 32, 32, active ? alpha(accent, 28) : well, 7);
    glyph(i, x, y, 19, active ? accent : over ? white : muted);
    tip(hint);
    return r;
}
bool UI::button(const char *id, float x, float y, float w, bool primary) {
    bool r = hit(id, x, y - 18, w, 36);
    bool over = ImGui::IsItemHovered();
    fill(x, y - 18, w, 36, primary ? alpha(accent, over ? 255 : 227) : (over ? edge : well), 7);
    if (!primary)
        border(x, y - 18, w, 36, edge, 7);
    center(x + w * .5f, y, id, primary ? shell : white, 15, bold);
    return r;
}
void UI::card(float x, float y, float w, float h, const char *title, Icon i) {
    fill(x, y, w, h, panel, 12);
    border(x, y, w, h, line, 12);
    glyph(i, x + 29, y + 27, 20, accent);
    text(x + 49, y + 27, title, white, 17, bold);
    fill(x + 19, y + 53, w - 38, 1, line);
}
void UI::toggle(const char *id, bool &v, float x, float cy, float w, bool showLabel) {
    if (hit(id, x, cy - 17, w, 34))
        v = !v;
    bool over = ImGui::IsItemHovered();
    if (showLabel)
        text(x, cy, id, over ? white : label);
    auto *storage = ImGui::GetStateStorage();
    const ImGuiID key = ImGui::GetItemID();
    const float a = v ? 1.f : 0.f;
    float f = storage->GetFloat(key, a);
    f = state.reduceMotion ? a : f + (a - f) * std::min(1.f, ImGui::GetIO().DeltaTime * 24);
    storage->SetFloat(key, f);
    const float r = x + w;
    fill(r - 36, cy - 10, 36, 20, v ? accent : (over ? rgb(77, 82, 103) : rgb(55, 58, 74)), 10);
    dot(r - 26 + f * 16, cy, 7, v ? rgb(10, 21, 31) : (over ? white : rgb(178, 183, 201)));
}
void UI::slider(const char *id, float &v, float lo, float hi, float step, const char *fmt, float x, float cy,
                float w) {
    const float len = std::min(w * .37f, 175.f), left = x + w - 74 - len;
    hit(id, left - 6, cy - 16, len + 12, 32);
    bool active = ImGui::IsItemActive(), over = ImGui::IsItemHovered();
    if (active && ImGui::IsMouseDown(0)) {
        const float part = (ImGui::GetMousePos().x / s - origin.x / s - left) / len;
        v = lo + std::round(part * (hi - lo) / step) * step;
    }
    if (ImGui::IsItemFocused()) {
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow))
            v -= step;
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow))
            v += step;
    }
    v = std::clamp(v, lo, hi);
    const float f = (v - lo) / (hi - lo);
    text(x, cy, id, over ? white : label);
    fill(left, cy - 2, len, 4, edge, 3);
    if (f > 0)
        fill(left, cy - 2, len * f, 4, accent, 3);
    if (over || active)
        dot(left + len * f, cy, 10, alpha(accent, 38));
    dot(left + len * f, cy, 6, accent);
    char value[32];
    std::snprintf(value, sizeof(value), fmt, v);
    right(x + w, cy, value, white, 15, bold);
}
bool UI::choose(const char *id, int &value, const char *const *options, int count, float x, float cy, float w,
                Icon leading, bool theme) {
    ImGui::PushID(id);
    const float h = leading == Icon::Chevron ? 32 : 38;
    bool changed = false;
    if (hit("select", x, cy - h / 2, w, h))
        ImGui::OpenPopup("list");
    bool open = ImGui::IsPopupOpen("list"), over = ImGui::IsItemHovered();
    fill(x, cy - h / 2, w, h, over ? rgb(37, 40, 53) : well, 7);
    border(x, cy - h / 2, w, h, open ? accent : over ? edge : line, 7);
    if (theme) {
        dot(x + 20, cy, 8, alpha(accent, 42));
        dot(x + 20, cy, 5, accent);
    } else if (leading != Icon::Chevron)
        glyph(leading, x + 21, cy, 19, muted);
    text(x + (theme ? 35 : leading == Icon::Chevron ? 13 : 39), cy, options[value], white, 15);
    glyph(Icon::Chevron, x + w - 19, cy, 16, over ? white : muted);
    const float ph = 12 + count * 34;
    ImGui::SetNextWindowPos(snap(x, cy + h / 2 + ph + 6 > 666 ? cy - h / 2 - ph - 5 : cy + h / 2 + 5));
    ImGui::SetNextWindowSize(sz(w, ph));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, sz(6, 6));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, sz(0, 0));
    if (ImGui::BeginPopup("list", ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoMove)) {
        for (int i = 0; i < count; ++i) {
            ImVec2 pos = ImGui::GetCursorScreenPos();
            const float inset = theme ? 27 : 10;
            ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0, .5f));
            bool pick =
                ImGui::Selectable(("##opt" + std::to_string(i)).c_str(), value == i, 0, sz(w - 12, 34));
            ImGui::PopStyleVar();
            auto *dl = ImGui::GetWindowDrawList();
            if (theme)
                dl->AddCircleFilled({pos.x + 13 * s, pos.y + 17 * s}, 4.5f * s, i ? rose : ice);
            dl->AddText(normal, 15 * s, {std::round(pos.x + inset * s), std::round(pos.y + 9.5f * s)},
                        value == i ? white : label, options[i]);
            if (value == i)
                icon(dl, Icon::Check, {pos.x + (w - 28) * s, pos.y + 17 * s}, 15 * s, accent);
            if (pick) {
                changed = value != i;
                value = i;
            }
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
    ImGui::PopID();
    return changed;
}
bool UI::combo(const char *id, int &value, std::initializer_list<const char *> items, float x, float cy,
               float w) {
    text(x, cy, id);
    return choose(id, value, items.begin(), int(items.size()), x + w - 184, cy, 184);
}
void UI::color_swatch(const char *id, std::array<float, 4> &v, bool &vCustom, float x, float cy, float w,
                      const std::array<float, 4> *fallback) {
    ImGui::PushID(id);
    text(x, cy, id);
    if (!vCustom) {
        if (fallback) {
            v = *fallback; // not custom: the swatch shows the colour actually used (theme default / label colour)
        } else {
            auto a = ImGui::ColorConvertU32ToFloat4(accent);
            v[0] = a.x;
            v[1] = a.y;
            v[2] = a.z;
            v[3] = 1.f;
        }
    }
    const float left = x + w - 184;
    if (hit("color", left, cy - 16, 140, 32))
        ImGui::OpenPopup("Color picker");
    fill(left, cy - 16, 140, 32, ImGui::IsItemHovered() ? edge : well, 7);
    Color c = ImGui::ColorConvertFloat4ToU32({v[0], v[1], v[2], 1});
    char hex[10];
    std::snprintf(hex, sizeof(hex), "#%02X%02X%02X", c & 255, (c >> 8) & 255, (c >> 16) & 255);
    fill(left + 10, cy - 8, 16, 16, c, 4);
    text(left + 37, cy, hex, white, 14, bold);
    glyph(Icon::Chevron, left + 122, cy, 15, muted);
    ImGui::SetNextWindowPos(snap(left + 5, cy - 155));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, sz(12, 12));
    if (ImGui::BeginPopup("Color picker")) {
        ImGui::SetNextItemWidth(235 * s);
        if (ImGui::ColorPicker3("##color", v.data(),
                                ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_DisplayHex))
            vCustom = true;
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
    if (tool("reset color", Icon::Reset, x + w - 16, cy, fallback ? "Use default color" : "Use theme color"))
        vCustom = false;
    ImGui::PopID();
}
bool UI::key_bind(const char *id, int &key, float x, float cy, float w, const int *conflict1, const int *conflict2,
                  bool lab) {
    text(x, cy, id);
    const float bw = 184, bx = x + w - bw;
    const bool capturing = state.runtime && state.runtime->key_capture.target == &key;
    if (hit(id, bx, cy - 16, bw, 32)) {
        if (!state.runtime) return false;
        if (capturing) state.runtime->key_capture = {};
        else state.runtime->begin_key_capture(key, lab, conflict1, conflict2);
    }
    const bool over = ImGui::IsItemHovered();
    fill(bx, cy - 16, bw, 32, capturing ? alpha(accent, 26) : (over ? edge : well), 7);
    border(bx, cy - 16, bw, 32, capturing ? accent : line, 7);
    const std::string label = capturing ? std::string("Press a key... (Esc cancels)") : goji_app::key_name(key);
    text(bx + 13, cy, label.c_str(), capturing ? accent : white, capturing ? 12.f : 14.f, bold);
    tip(lab ? "Click, then press any key or main-PC mouse button (Mouse 1 = left click) to bind it"
            : "Click, then press any key to bind it (stored as a Windows VK code)");
    return capturing;
}
} // namespace goji
