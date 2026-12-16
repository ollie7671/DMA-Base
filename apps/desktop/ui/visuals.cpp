#include "ui.hpp"

namespace goji {
void UI::visual() {
    auto &p = state.cfg();
    auto &vis = p.visuals;
    const bool world = state.tab == 2, snapshotTab = state.tab == 3;
    constexpr float x = 123, w = 443;
    ImGui::PushID(state.tab);
    if (snapshotTab) {
        card(102, 151, 485, 246, "Snapshot box", Icon::Box);
        toggle("Box", p.settings.boxes, 526, 178, 40, false);
        tip("Toggle bounding box");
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
        auto &a = state.tab == 0 ? vis.players : vis.ai;
        card(102, 151, 485, 246, "Bounding box", Icon::Box);
        toggle("Box", a.box, 526, 178, 40, false);
        tip("Toggle bounding box");
        int style = a.corner ? 0 : 1;
        combo("Box style", style, {"Corners", "Full"}, x, 232, w);
        if ((style == 0) != a.corner) a.corner = style == 0;
        slider("Thickness", a.box_thickness, 1, 5, .1f, "%.1f px", x, 278, w);
        toggle("Fill box", a.fill, x, 324, w);
        color_swatch("Box color", a.color, a.custom_color, x, 369, w);
        card(102, 415, 485, 225, "Labels & indicators", Icon::Tag);
        if (tool("extras", Icon::Sliders, 550, 442, "More label settings"))
            ImGui::OpenPopup("More");
        if (ImGui::BeginPopup("More")) {
            ImGui::PushItemWidth(221 * s);
            ImGui::TextUnformatted("Label size");
            ImGui::SliderFloat("##size", &a.label_size, 11, 22, "%.0f px");
            ImGui::Checkbox("Skeleton", &a.skeleton);
            ImGui::TextUnformatted("Skeleton thickness");
            ImGui::SliderFloat("##bones", &a.skeleton_thickness, 1, 5, "%.1f px");
            if (state.tab == 0) {
                ImGui::Checkbox("Shell icon", &a.shell_icons);
                ImGui::Checkbox("Shell name", &a.shell_names);
                ImGui::Checkbox("Backpack rarity", &a.backpack);
            }
            ImGui::PopItemWidth();
            ImGui::EndPopup();
        }
        toggle("Name", a.name, x, 493, w);
        toggle("Distance", a.distance, x, 534, w);
        toggle("Health bar", a.health, x, 575, w);
        toggle("Shield", a.shield, x, 616, w);
    }
    preview(false);
    ImGui::PopID();
}

void UI::preview(bool big) {
    auto &p = state.cfg();
    const bool world = state.tab == 2, snapshotTab = state.tab == 3;
    const float x = big ? 12 : 605, y = big ? 12 : 151, w = big ? 1036 : 429, h = big ? 642 : 489;
    const float mid = x + w / 2, top = y + 54, bottom = y + h - 1, available = bottom - top;
    card(x, y, w, h, world ? "World preview" : snapshotTab ? "Snapshot preview" : "Entity preview", Icon::Scan);
    if (!snapshotTab) {
        auto &vis0 = state.cfg().visuals;
        if (world) {
            if (tool("show", vis0.loot ? Icon::Eye : Icon::Hide, x + w - 67, y + 27,
                     vis0.loot ? "Hide indicators" : "Show indicators"))
                vis0.loot = !vis0.loot;
        } else {
            auto &a = state.tab == 0 ? vis0.players : vis0.ai;
            if (tool("show", a.enabled ? Icon::Eye : Icon::Hide, x + w - 67, y + 27,
                     a.enabled ? "Hide indicators" : "Show indicators"))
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
    if (snapshotTab) {
        auto snap = host.runtime ? host.runtime->snapshot : nullptr;
        if (snap && snap->world_ready && !snap->entities.empty()) {
            goji_app::draw_entities(d, snap.get(), p.settings, true, pt(x + 1, top), sz(w - 2, available), s);
        } else {
            center(mid, top + available * .5f, snap ? "Waiting for snapshot data" : "No snapshot", muted, 16);
        }
        d->PopClipRect();
        return;
    }
    auto &vis = p.visuals;
    if (world) {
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
    auto &a = state.tab == 0 ? vis.players : vis.ai;
    // A static artboard. The controls style only this illustration.
    const float artH = available * 1.015f, artW = artH * host.artAspect;
    const float l = mid - artW / 2, r = mid + artW / 2;
    d->AddImage(state.pink ? host.pinkArt : host.art, pt(l, top), pt(r, top + artH));
    auto fade = [&](float lf, float tf, float rf, float uf, Color lt, Color rt, Color rb, Color lb) {
        d->AddRectFilledMultiColor(pt(lf, tf), pt(rf, uf), lt, rt, rb, lb);
    };
    const auto clear = alpha(black, 0);
    fade(l, top, l + 33, bottom, black, clear, clear, black);
    fade(r - 33, top, r, bottom, clear, black, black, clear);
    fade(x, top, x + w, top + 42, black, black, clear, clear);
    fade(x, bottom - 126, x + w, bottom - 16, clear, clear, black, black);
    fill(x, bottom - 16, w, 16, black);
    const float L = l + 13, R = r - 13, T = top + 30, B = bottom - 89;
    const Color c = a.custom_color ? ImGui::ColorConvertFloat4ToU32({a.color[0], a.color[1], a.color[2], 1}) : accent;
    if (a.enabled) {
        if (a.box) {
            if (a.fill)
                fill(L, T, R - L, B - T, alpha(c, 33));
            if (a.corner) {
                for (int i = 0; i < 4; ++i) {
                    const float u = i & 1 ? R : L, z = i & 2 ? B : T;
                    stroke(u, z, u + (i & 1 ? -28 : 28), z, c, a.box_thickness);
                    stroke(u, z, u, z + (i & 2 ? -28 : 28), c, a.box_thickness);
                }
            } else
                border(L, T, R - L, B - T, c, 1, a.box_thickness);
        }
        if (a.skeleton) {
            const float joints[][2] = {{.24f, .16f}, {.31f, .32f}, {.42f, .45f}, {.51f, .59f},
                                       {.38f, .69f}, {.31f, .78f}, {.64f, .64f}, {.72f, .75f},
                                       {.56f, .46f}, {.53f, .65f}, {.84f, .6f}};
            const int links[][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5},
                                    {3, 6}, {6, 7}, {2, 8}, {8, 9}, {6, 10}};
            for (auto &e : links) {
                auto &m = joints[e[0]];
                auto &n = joints[e[1]];
                stroke(l + artW * m[0], top + artH * m[1], l + artW * n[0], top + artH * n[1], white,
                       a.skeleton_thickness);
            }
            for (auto &j : joints)
                dot(l + artW * j[0], top + artH * j[1], 3, c);
        }
        if (a.name)
            text(L, bottom - 60,
                 state.tab == 0   ? "Godzilla"
                 : state.tab == 1 ? "Titan"
                                   : "Godzilla  /  01",
                 white, a.label_size + 3, bold);
        if (a.distance)
            right(R, bottom - 60, state.tab == 1 ? "86 m" : "120 m", label, a.label_size + 1);
        if (a.health) {
            fill(L, bottom - 32, R - L - 65, 5, rgb(47, 52, 66), 3);
            fill(L, bottom - 32, (R - L - 65) * .84f, 5, c, 3);
            right(R, bottom - 30, "84 HP", white, 14, bold);
        }
        if (a.shield) {
            fill(L, bottom - 20, R - L - 65, 3, edge, 2);
            fill(L, bottom - 20, (R - L - 65) * .52f, 3, white, 2);
        }
        if (a.shell_icons)
            glyph(Icon::Shield, L + 22, T + 22, 18, white);
        if (a.shell_names)
            text(L + 40, T + 22, "Titan", white, 14, bold);
        if (a.backpack)
            right(R - 20, T + 22, "Epic", white, 14, bold);
    }
    d->PopClipRect();
}
} // namespace goji
