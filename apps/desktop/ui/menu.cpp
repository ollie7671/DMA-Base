#include "ui.hpp"
#include <cctype>
#include <stdexcept>

namespace goji {
ImFont *normal = nullptr, *bold = nullptr, *logo = nullptr;

void loadFonts() {
    auto &io = ImGui::GetIO();
    auto load = [&](const char *filename) {
        auto *f = io.Fonts->AddFontFromFileTTF(filename, 16);
        if (!f)
            throw std::runtime_error("Font missing. Extract the whole GojiWare folder.");
        return f;
    };
    normal = load("assets/Inter-Medium.ttf");
    bold = load("assets/Inter-Semibold.ttf");
    logo = load("assets/Exo2-ExtraBoldItalic.ttf");
    io.FontDefault = normal;
}
void apply_style(float scale, Color a) {
    auto &t = ImGui::GetStyle();
    t.PopupRounding = 9 * scale;
    t.FrameRounding = 6 * scale;
    t.PopupBorderSize = 1;
    t.WindowBorderSize = 0;
    t.WindowPadding = {12 * scale, 12 * scale};
    t.ItemSpacing = {7 * scale, 8 * scale};
    t.FramePadding = {8 * scale, 6 * scale};
    t.ScrollbarSize = 6 * scale;
    auto set = [&](ImGuiCol id, Color c) { t.Colors[id] = ImGui::ColorConvertU32ToFloat4(c); };
    set(ImGuiCol_WindowBg, body);
    set(ImGuiCol_PopupBg, rgb(24, 26, 36));
    set(ImGuiCol_Border, edge);
    set(ImGuiCol_Text, white);
    set(ImGuiCol_TextDisabled, muted);
    set(ImGuiCol_FrameBg, well);
    set(ImGuiCol_FrameBgHovered, edge);
    set(ImGuiCol_FrameBgActive, edge);
    set(ImGuiCol_Button, well);
    set(ImGuiCol_ButtonHovered, edge);
    set(ImGuiCol_ButtonActive, alpha(a, 64));
    set(ImGuiCol_Header, alpha(a, 32));
    set(ImGuiCol_HeaderHovered, alpha(a, 47));
    set(ImGuiCol_HeaderActive, alpha(a, 64));
    set(ImGuiCol_CheckMark, a);
    set(ImGuiCol_SliderGrab, a);
    set(ImGuiCol_SliderGrabActive, a);
    set(ImGuiCol_NavCursor, a);
    set(ImGuiCol_TextSelectedBg, alpha(a, 68));
    set(ImGuiCol_Separator, edge);
}
void UI::rail() {
    fill(0, 0, 76, 666, shell);
    fill(75, 0, 1, 666, line);
    // An angular G with dorsal fins, drawn at the current display scale.
    const ImVec2 mark[] = {pt(17, 25), pt(24, 29), pt(25, 16), pt(33, 23), pt(42, 12), pt(45, 23),
                           pt(60, 23), pt(54, 30), pt(35, 30), pt(27, 39), pt(25, 46), pt(31, 51),
                           pt(44, 51), pt(47, 43), pt(33, 43), pt(39, 36), pt(57, 36), pt(49, 57),
                           pt(28, 57), pt(17, 49), pt(20, 38)};
    d->AddConcavePolyFilled(mark, IM_ARRAYSIZE(mark), accent);
    const int order[] = {0, 1, 2, 3, 5, 6, 7, 8, 4};
    const int ys[] = {112, 170, 228, 286, 344, 402, 460, 518, 618};
    fill(20, 257, 36, 1, line);
    fill(20, 576, 36, 1, line);
    for (int j = 0; j < page_count; ++j) {
        int i = order[j];
        float y = float(ys[j]);
        if (hit(pages[i], 14, y - 23, 47, 46)) {
            state.page = i;
            state.search[0] = 0;
            state.expanded = false;
        }
        bool on = state.page == i, hover = ImGui::IsItemHovered();
        if (on)
            fill(0, y - 14, 3, 28, accent, 2);
        if (on || hover)
            fill(14, y - 23, 47, 46, on ? alpha(accent, 28) : well, 10);
        glyph(pageIcons[i], 37.5f, y, 24, on ? accent : hover ? white : muted);
        tip(pages[i]);
    }
}
void UI::header() {
    fill(76, 0, 984, 72, shell);
    fill(76, 71, 984, 1, line);
    text(101, 36, "GOJI", white, 30, logo);
    text(101 + width("GOJI", 30, logo), 36, "WARE", accent, 30, logo);
    fill(248, 26, 1, 20, edge);
    const std::string mode = host.runtime ? host.runtime->mode_label() : "UI PREVIEW";
    text(269, 37, mode.c_str(), muted, 13, bold);
    if (choose("profile", state.profile, profiles, 3, 715, 36, 218, Icon::Layers)) {
        state.pink = state.cfg().settings.evolved;
        if (host.runtime) host.runtime->place_monitor = true;
    }
    fill(955, 25, 1, 22, line);
    if (tool("minimize", Icon::Minimize, 985, 36, "Minimize"))
        host.minimize = true;
    if (tool("close", Icon::Close, 1025, 36, "Close"))
        host.close = true;
}
void UI::title() {
    text(102, 111, pages[state.page], white, 27, bold);
    if (state.page == 0) {
        const int widths[] = {90, 52, 75, 101};
        float x = 228;
        fill(207, 99, 1, 24, edge);
        for (int i = 0; i < 4; ++i) {
            float w = float(widths[i]);
            if (hit(visualTabs[i], x, 93, w, 36))
                state.tab = i;
            bool sel = i == state.tab;
            if (sel || ImGui::IsItemHovered())
                fill(x, 93, w, 36, sel ? alpha(accent, 29) : line, 8);
            center(x + w * .5f, 111, visualTabs[i],
                   sel                      ? accent
                   : ImGui::IsItemHovered() ? white
                                            : muted,
                   15, sel ? bold : normal);
            x += w + 3;
        }
    }
    bool &evolved = state.cfg().settings.evolved;
    int which = evolved ? 1 : 0;
    const char *mood[] = {"Atomic Blue", "Evolved Pink"};
    if (choose("theme", which, mood, 2, 861, 111, 173, Icon::Palette, true)) {
        evolved = which == 1;
        state.pink = evolved;
    }
}
void UI::searchBox() {
    const bool focus = ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_K, ImGuiInputFlags_RouteGlobal);
    const float x = 412;
    fill(x, 17, 289, 38, well, 8);
    glyph(Icon::Search, x + 20, 36, 18, muted);
    ImGui::SetCursorScreenPos(snap(x + 33, 20));
    ImGui::SetNextItemWidth(202 * s);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, 0u);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, sz(3, 8));
    if (focus)
        ImGui::SetKeyboardFocusHere();
    bool enter =
        ImGui::InputTextWithHint("##search", "Search settings", state.search, sizeof state.search,
                                 ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_EscapeClearsAll |
                                     ImGuiInputTextFlags_AutoSelectAll);
    bool active = ImGui::IsItemActive();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    border(x, 17, 289, 38, active ? accent : line, 8);
    if (!state.search[0]) {
        border(x + 228, 25, 51, 22, edge, 5);
        center(x + 253, 36, "Ctrl K", muted, 12, bold);
        return;
    }
    if (tool("clear search", Icon::Close, x + 268, 36, "Clear search") ||
        ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        state.search[0] = 0;
        return;
    }
    struct Entry {
        int page, tab;
        const char *title;
    };
    static const Entry entries[] = {
        {0, 0, "Visuals / Players"}, {0, 0, "Player box style and thickness"},
        {0, 0, "Player box color and fill"}, {0, 0, "Player name, distance and health bar"},
        {0, 0, "Player skeleton and label size"}, {0, 0, "Draw category filter"},
        {0, 1, "AI / AI category filter"}, {0, 1, "AI box style, color, skeleton"},
        {0, 2, "World / Radar"}, {0, 2, "Radar range"}, {0, 2, "Radar labels and distance"},
        {0, 2, "Radar camera FOV wedge"}, {0, 3, "Snapshot"},
        {0, 3, "Snapshot ESP controls"}, {0, 3, "Label color and font size"}, {0, 3, "Read skeleton"},
        {1, 0, "Virtual aim lab"}, {1, 0, "FOV circle and snaplines"}, {1, 0, "Activation and priority"},
        {1, 0, "Selection and local key"}, {1, 0, "Keep target lock"}, {1, 0, "Visible only"},
        {1, 0, "Skip friendly"}, {1, 0, "Acquisition field of view"}, {1, 0, "Smoothing"},
        {1, 0, "Release cone"}, {1, 0, "Dead zone"}, {1, 0, "Maximum range"},
        {1, 0, "Response / half-life / speed / acceleration"}, {1, 0, "Sensitivity calibration"},
        {1, 0, "DPI / cm360 / vertical ratio / invert"}, {1, 0, "Hip and ADS camera FOV"},
        {1, 0, "Aim presets"}, {1, 0, "Simulation options and report"},
        {2, 0, "Aim / Aimbot"}, {2, 0, "Enable aimbot"}, {2, 0, "Aim at live skeleton"},
        {2, 0, "Activation and local key"}, {2, 0, "Target bone and priority"}, {2, 0, "Aim cones"},
        {2, 0, "Dead zone"}, {2, 0, "Response / half-life / speed / acceleration"},
        {2, 0, "Counts per tick and stale threshold"}, {2, 0, "Keep target lock"},
        {2, 0, "Invert vertical"}, {2, 0, "Sensitivity calibration"}, {2, 0, "ABCurves shaping"},
        {2, 0, "MAKCU output status"}, {2, 0, "Test move"},
        {3, 0, "Connection / Source"}, {3, 0, "Connect and disconnect"}, {3, 0, "Show entities"},
        {3, 0, "Show session details"}, {3, 0, "Hide stale data"}, {3, 0, "MAKCU COM port"},
        {4, 0, "Settings / Profiles"}, {4, 0, "Reset profile"}, {4, 0, "Saved presets"},
        {4, 0, "Local hotkeys"}, {4, 0, "Display and frame cap"}, {4, 0, "Interface font"},
        {4, 0, "Theme / Atomic Blue / Evolved Pink"}, {4, 0, "Tooltips and reduce motion"},
        {4, 0, "Hide menu / close application"},
        {5, 0, "Performance / Timings"}, {5, 0, "Frame time graph"}, {5, 0, "Acquisition timing"},
        {5, 0, "Acquisition totals"}, {5, 0, "Copy report"},
        {6, 0, "Diagnostics / Replay"}, {6, 0, "Guided capture"}, {6, 0, "Camera alignment"},
        {6, 0, "Memory inspection"}, {6, 0, "Recording and replay"}, {6, 0, "Live snapshot diagnostics"},
        {7, 0, "Misc / MAKCU mouse test"}, {7, 0, "MAKCU connect and test move"}, {7, 0, "MAKCU nudge X Y"},
        {7, 0, "Aim output monitor"}, {7, 0, "About GojiWare"},
        {8, 0, "Fuser display"}, {8, 0, "Fuser MAKCU input"}, {8, 0, "Fuser resolution and frame cap"}};
    auto lower = [](std::string t) {
        for (char &c : t)
            c = char(std::tolower(static_cast<unsigned char>(c)));
        return t;
    };
    const auto query = lower(state.search);
    std::vector<Entry> results;
    for (const auto &e : entries)
        if (lower(e.title).find(query) != std::string::npos)
            results.push_back(e);
    const float height = 16 + std::clamp(int(results.size()), 1, 9) * 38;
    const ImVec2 mouse = ImGui::GetMousePos();
    if (!active && !enter && ImGui::IsMouseClicked(0) &&
        (mouse.x < x * s || mouse.x > (x + 335) * s || mouse.y < 17 * s || mouse.y > (61 + height) * s)) {
        state.search[0] = 0;
        return;
    }
    ImGui::SetNextWindowPos(snap(x, 61));
    ImGui::SetNextWindowSize(sz(335, height));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, sz(8, 8));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8 * s);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, sz(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(.05f, .5f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, rgb(29, 31, 42));
    ImGui::Begin("##results", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoFocusOnAppearing);
    if (results.empty())
        ImGui::TextDisabled("No matching settings");
    for (const auto &e : results) {
        if (ImGui::Selectable(e.title, false, 0, sz(0, 38)) || enter) {
            state.page = e.page;
            state.tab = e.tab;
            state.search[0] = 0;
            break;
        }
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(4);
}

void draw(Host &host, State &st) {
    st.pink = st.cfg().settings.evolved;
    apply_style(host.scale, st.accent());
    const auto &io = ImGui::GetIO();
    const float pw = 1060 * host.scale, ph = 666 * host.scale;
    ImGui::SetNextWindowPos({std::floor((io.DisplaySize.x - pw) * .5f), std::floor((io.DisplaySize.y - ph) * .5f)});
    ImGui::SetNextWindowSize({pw, ph});
    ImGui::PushFont(normal, 15 * host.scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("GojiWare", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBringToFrontOnFocus |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    UI ui(host, st);
    if (!st.expanded) {
        ui.rail();
        ui.header();
        ui.title();
        // Scrollable content region (below the page title, right of the icon rail).
        static int last_page = -1;
        if (st.page != last_page) {
            st.scroll = st.scroll_target = 0.f;
            last_page = st.page;
        }
        const float maxScroll = page_scroll_max(st.page);
        st.scroll_target = std::clamp(st.scroll_target, 0.f, maxScroll);
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const float lx = (mouse.x - ui.origin.x) / host.scale, ly = (mouse.y - ui.origin.y) / host.scale;
        if (lx >= 76 && lx < 1060 && ly >= 144 && ly < 666 && !st.expanded &&
            !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)) {
            const float wheel = ImGui::GetIO().MouseWheel;
            if (wheel != 0.f) st.scroll_target = std::clamp(st.scroll_target - wheel * 56.f, 0.f, maxScroll);
        }
        st.scroll += (st.scroll_target - st.scroll) * std::min(1.f, ImGui::GetIO().DeltaTime * 18.f);
        if (std::abs(st.scroll_target - st.scroll) < 0.25f) st.scroll = st.scroll_target;
        ui.scroll = st.scroll;
        const ImVec2 clipMin(ui.origin.x + 76 * ui.s, ui.origin.y + 144 * ui.s);
        const ImVec2 clipMax(ui.origin.x + 1060 * ui.s, ui.origin.y + 666 * ui.s);
        ui.d->PushClipRect(clipMin, clipMax, true);
        ImGui::PushClipRect(clipMin, clipMax, true);
        ImGui::PushID(st.page);
        ui.content();
        ImGui::PopID();
        ImGui::PopClipRect();
        ui.d->PopClipRect();
        ui.scroll = 0;
        if (maxScroll > 0.f) {
            // Slim scroll indicator on the right edge of the content region.
            const float trackTop = 152.f, trackH = 492.f;
            const float thumbH = std::max(36.f, trackH * 492.f / (492.f + maxScroll));
            const float thumbY = trackTop + (trackH - thumbH) * (st.scroll / maxScroll);
            ui.fill(1051, trackTop, 4, trackH, line, 2);
            ui.fill(1051, thumbY, 4, thumbH, alpha(st.accent(), 210), 2);
        }
        ui.searchBox();
    } else {
        ui.preview(true);
        if (ImGui::IsKeyPressed(ImGuiKey_Escape))
            st.expanded = false;
    }
    ui.border(0, 0, 1060, 666, edge, 14);
    ImGui::End();
    ImGui::PopFont();
}
} // namespace goji
