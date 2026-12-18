#include "ui.hpp"

namespace goji {
namespace {
struct SnapshotLook {
    bool boxes, corner, filled, labels, health, skeletons;
    float thickness, font;
    std::array<float, 4> color;
    bool operator==(const SnapshotLook &o) const {
        return boxes == o.boxes && corner == o.corner && filled == o.filled && labels == o.labels &&
               health == o.health && skeletons == o.skeletons && thickness == o.thickness && font == o.font &&
               color == o.color;
    }
};
SnapshotLook snapshot_look(const goji_app::UiProfile &p) {
    return {p.settings.boxes, p.settings.corner_boxes, p.settings.filled, p.settings.labels,
            p.settings.health_bars, p.settings.skeletons, p.settings.box_thickness, p.settings.font_px,
            p.settings.box_color};
}
// The Snapshot tab is the global look (master switches + default style). When one of its
// controls changes, both live categories (Players, AI) inherit the new look; the Players / AI
// tabs can then be tuned independently.
void apply_snapshot_look(goji_app::UiProfile &p) {
    for (auto *a : {&p.visuals.players, &p.visuals.ai}) {
        a->box = p.settings.boxes;
        a->corner = p.settings.corner_boxes;
        a->fill = p.settings.filled;
        a->name = p.settings.labels;
        a->health = p.settings.health_bars;
        a->skeleton = p.settings.skeletons;
        a->color = p.settings.box_color;
        a->custom_color = false;
        a->box_thickness = p.settings.box_thickness;
        a->label_size = p.settings.font_px;
    }
}
} // namespace

void UI::visual() {
    auto &p = state.cfg();
    auto &vis = p.visuals;
    const bool world = state.tab == 2, snapshotTab = state.tab == 3;
    constexpr float x = 123, w = 443;
    ImGui::PushID(state.tab);
    if (snapshotTab) {
        const auto before = snapshot_look(p);
        card(102, 151, 485, 246, "Snapshot box", Icon::Box);
        toggle("Box", p.settings.boxes, 526, 178, 40, false);
        tip("Master switch for boxes (both categories)");
        int style = p.settings.corner_boxes ? 0 : 1;
        combo("Box style", style, {"Corners", "Full"}, x, 232, w);
        p.settings.corner_boxes = style == 0;
        slider("Thickness", p.settings.box_thickness, 1, 5, .1f, "%.1f px", x, 278, w);
        toggle("Fill box", p.settings.filled, x, 324, w);
        color_swatch("Box color", p.settings.box_color, p.settings.box_color_custom, x, 369, w);
        card(102, 415, 485, 225, "Labels & indicators", Icon::Tag);
        if (tool("extras", Icon::Sliders, 550, 442, "More label settings"))
            ImGui::OpenPopup("More");
        if (ImGui::BeginPopup("More")) {
            ImGui::PushItemWidth(221 * s);
            ImGui::TextUnformatted("Label size");
            ImGui::SliderFloat("##size", &p.settings.font_px, 10, 40, "%.0f px");
            ImGui::ColorEdit4("Label color", p.settings.text_color.data(),
                              ImGuiColorEditFlags_NoInputs);
            if (ImGui::Button("Use theme color")) {
                auto a = ImGui::ColorConvertU32ToFloat4(accent);
                p.settings.text_color = {a.x, a.y, a.z, 1.f};
                p.settings.text_color_custom = false;
            }
            ImGui::PopItemWidth();
            ImGui::EndPopup();
        }
        toggle("Labels", p.settings.labels, x, 493, w);
        toggle("Health bar", p.settings.health_bars, x, 534, w);
        toggle("Read skeleton", p.settings.skeletons, x, 575, w);
        toggle("Corner box", p.settings.corner_boxes, x, 616, w);
        if (!(before == snapshot_look(p))) apply_snapshot_look(p);
    } else if (world) {
        card(102, 151, 485, 246, "Loot", Icon::Layers);
        toggle("Loot", vis.loot, 526, 178, 40, false);
        combo("Minimum rarity", vis.min_rarity,
              {"Common", "Uncommon", "Rare", "Epic", "Legendary"}, x, 233, w);
        combo("Loot type", vis.loot_type, {"All", "Weapon", "Armor", "Medical", "Material"}, x, 281, w);
        toggle("Server list", vis.servers, x, 329, w);
        toggle("Distance", vis.loot_distance, x, 370, w);
        card(102, 415, 485, 225, "Radar", Icon::Map);
        toggle("Radar", vis.radar, 526, 442, 40, false);
        float range = static_cast<float>(vis.radar_range);
        slider("Radar range", range, 5, 100, 5, "%.0f m", x, 501, w);
        if (range != static_cast<float>(vis.radar_range)) vis.radar_range = range;
        text(x, 554, "Map markers", white, 16, bold);
        dot(x + 6, 591, 5, accent);
        text(x + 22, 591, "Supply cache", muted, 15);
        dot(x + 217, 591, 5, white);
        text(x + 233, 591, "Location", muted, 15);
    } else {
        // Visuals > Players / AI: real per-category ESP style for the live snapshot entities.
        auto &a = state.tab == 0 ? vis.players : vis.ai;
        const bool on = state.tab == 0;
        card(102, 151, 485, 246, on ? "Player box" : "AI box", Icon::Box);
        toggle("Draw category", a.enabled, 526, 178, 40, false);
        tip(on ? "Draw / hide live Player entities" : "Draw / hide live AI entities");
        text(123, 200, on ? "Applies to live snapshot entities classified as Player" : "Applies to live snapshot entities classified as AI",
             muted, 13);
        int style = a.corner ? 0 : 1;
        combo("Box style", style, {"Corners", "Full"}, x, 253, w);
        if ((style == 0) != a.corner) a.corner = style == 0;
        slider("Thickness", a.box_thickness, 1, 5, .1f, "%.1f px", x, 299, w);
        toggle("Fill box", a.fill, x, 345, w);
        color_swatch("Box color", a.color, a.custom_color, x, 390, w);
        card(102, 415, 485, 225, "Labels & indicators", Icon::Tag);
        if (tool("extras", Icon::Sliders, 550, 442, "More label settings"))
            ImGui::OpenPopup("More");
        if (ImGui::BeginPopup("More")) {
            ImGui::PushItemWidth(221 * s);
            ImGui::TextUnformatted("Label size");
            ImGui::SliderFloat("##size", &a.label_size, 11, 22, "%.0f px");
            ImGui::Checkbox("Skeleton", &a.skeleton);
            ImGui::SameLine();
            ImGui::TextDisabled("(live 14-joint bones)");
            ImGui::TextUnformatted("Skeleton thickness");
            ImGui::SliderFloat("##bones", &a.skeleton_thickness, 1, 5, "%.1f px");
            ImGui::PopItemWidth();
            ImGui::EndPopup();
        }
        toggle("Name", a.name, x, 493, w);
        toggle("Distance", a.distance, x, 534, w);
        toggle("Health bar", a.health, x, 575, w);
        toggle("Read skeleton", a.skeleton, x, 616, w);
    }
    preview(false);
    ImGui::PopID();
}

void UI::preview(bool big) {
    auto &p = state.cfg();
    const bool world = state.tab == 2, snapshotTab = state.tab == 3;
    const float x = big ? 12 : 605, y = big ? 12 : 151, w = big ? 1036 : 429, h = big ? 642 : 489;
    const float mid = x + w / 2, top = y + 54, bottom = y + h - 1, available = bottom - top;
    card(x, y, w, h, world ? "World preview" : snapshotTab ? "Live snapshot" : state.tab == 0 ? "Players (live snapshot)" : "AI (live snapshot)", Icon::Scan);
    if (!snapshotTab) {
        auto &vis0 = state.cfg().visuals;
        if (world) {
            if (tool("show", vis0.loot ? Icon::Eye : Icon::Hide, x + w - 67, y + 27,
                     vis0.loot ? "Hide indicators" : "Show indicators"))
                vis0.loot = !vis0.loot;
        } else {
            auto &a = state.tab == 0 ? vis0.players : vis0.ai;
            if (tool("show", a.enabled ? Icon::Eye : Icon::Hide, x + w - 67, y + 27,
                     a.enabled ? "Hide category" : "Draw category"))
                a.enabled = !a.enabled;
        }
    }
    if (tool("enlarge", big ? Icon::Close : Icon::Expand, x + w - 29, y + 27,
             big ? "Back to menu (Esc)" : "Expand preview"))
        state.expanded = !big;
    const Color black = rgb(3, 8, 13);
    fill(x + 1, top, w - 2, available, black, 11);
    fill(x + 1, top, w - 2, 14, black);
    d->PushClipRect(pt(x + 1, top), pt(x + w - 1, bottom - 5), true);
    if (!world) {
        // Live snapshot preview (Snapshot tab: everything; Players / AI tabs: that category only).
        auto snap = host.runtime ? host.runtime->snapshot : nullptr;
        if (snap && snap->world_ready && !snap->entities.empty()) {
            baseline::visuals::Settings filtered = p.visuals;
            if (state.tab == 0) filtered.ai.enabled = false;
            else if (state.tab == 1) filtered.players.enabled = false;
            goji_app::draw_entities(d, snap.get(), p.settings, &filtered, true, pt(x + 1, top), sz(w - 2, available), s);
        } else {
            center(mid, top + available * .5f, snap ? "Waiting for snapshot data" : "No snapshot", muted, 16);
        }
        d->PopClipRect();
        return;
    }
    auto &vis = p.visuals;
    {
        const float rad = available * .35f, cy = top + available * .45f;
        for (int i = -15; i <= 15; ++i) {
            stroke(mid + i * 25, top, mid + i * 25, bottom, rgb(16, 25, 34));
            stroke(x, cy + i * 25, x + w, cy + i * 25, rgb(16, 25, 34));
        }
        const float range = static_cast<float>(vis.radar_range);
        const int rarity = std::clamp(vis.min_rarity, 0, 4), kind = std::clamp(vis.loot_type, 0, 4);
        if (vis.loot && vis.radar) {
            for (int j = 1; j <= 4; ++j)
                d->AddCircle(pt(mid, cy), s * rad * j / 4, alpha(accent, j == 4 ? 175 : 55), 96);
            stroke(mid - rad, cy, mid + rad, cy, alpha(accent, 88));
            stroke(mid, cy - rad, mid, cy + rad, alpha(accent, 88));
            dot(mid, cy, 5, white);
            center(mid, cy - rad - 14, "N", muted, 13, bold);
            if (vis.loot && range >= 12) {
                const char *kinds[] = {"Cache", "Weapon", "Armor", "Medical", "Material"};
                const char *quality[] = {"Common", "Uncommon", "Rare", "Epic", "Legendary"};
                float f = std::min(1.f, 40.f / range);
                float dx = mid + rad * .32f * f, dy = cy - rad * .48f * f;
                dot(dx, dy, 11, alpha(accent, 46));
                dot(dx, dy, 5, accent);
                std::string t = std::string(quality[rarity]) + " " + kinds[kind] + (vis.loot_distance ? "  /  12 m" : "");
                center(dx, dy - 22, t.c_str(), white, 14, bold);
            }
            char rng[24];
            std::snprintf(rng, sizeof(rng), "%.0f m", range);
            center(mid, cy + rad + 18, rng, muted, 14);
        } else
            center(mid, cy, "Radar off", muted, 16);
        if (vis.loot && vis.servers)
            center(mid, bottom - 23, "Sample server    /    24 of 48    /    36 ms", white, 14);
        d->PopClipRect();
        return;
    }
}
} // namespace goji
