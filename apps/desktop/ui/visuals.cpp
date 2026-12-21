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
    for (auto *a : {&p.visuals.players, &p.visuals.team, &p.visuals.ai}) {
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
    const bool loot_tab = state.tab == 3, world = state.tab == 4, snapshotTab = false, server = state.tab == 5;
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
    } else if (loot_tab) {
        // Visuals > Loot: loot / container / world-object ESP toggles, category filters and limits.
        auto &ls = vis.loot_style;
        card(102, 151, 485, 300, "Loot ESP", Icon::Box);
        toggle("Loot ESP", ls.enabled, 526, 178, 40, false);
        tip("Master switch for loot, containers and world objects (live master-table reader)");
        toggle("Loose items", ls.items, x, 214, w);
        toggle("Containers", ls.containers, x, 250, w);
        toggle("World objects", ls.objects, x, 286, w);
        toggle("Hide opened", ls.hide_opened, x, 322, w);
        toggle("Show markers", ls.marker, x, 358, w);
        toggle("Show names", ls.label, x, 394, w);
        toggle("Show distance", ls.distance, x, 430, w);
        card(102, 469, 485, 390, "Categories & filters", Icon::Sliders);
        for (int c = 0; c < 5; ++c) {
            toggle(baseline::loot::category_names[c], ls.category_on[c], x, 545 + c * 38, w);
            const auto &cc = ls.category_colors[c];
            dot(x + w - 22, 545 + c * 38, 6, rgb(int(cc[0] * 255), int(cc[1] * 255), int(cc[2] * 255)));
        }
        int tier = ls.min_tier;
        slider_num("Min tier", tier, 0, 5, 1, "%.0f", x, 740, w);
        ls.min_tier = static_cast<std::uint8_t>(std::clamp(tier, 0, 5));
        float md = static_cast<float>(ls.max_distance);
        slider("Max distance", md, 5, 200, 5, "%.0f m", x, 782, w);
        ls.max_distance = md;
        toggle("Colour by category", ls.color_by_category, x, 824, w);
        auto snap = host.runtime ? host.runtime->snapshot : nullptr;
        int n_items = 0, n_cont = 0, n_unk = 0;
        if (snap) for (const auto &e : snap->entities) if (e.kind == baseline::EntityKind::Loot) { if (e.is_item) ++n_items; else if (e.def) ++n_cont; else ++n_unk; }
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%d items | %d containers | %d unresolved", n_items, n_cont, n_unk);
        text(x, 846, buf, muted, 12);
    } else if (server) {
        // Visuals > Server: player list of everyone in the round, colour coded by team.
        card(102, 151, 932, 489, "Server player list", Icon::User);
        auto snap = host.runtime ? host.runtime->snapshot : nullptr;
        const bool have = snap && snap->world_ready;
        toggle("Show on overlay", vis.player_list, 900, 178, 40, false);
        tip("Draw the player list on the overlay as well");
        baseline::Vec3 eye{};
        const bool have_eye = have && baseline::skeleton::camera_eye_from_vp(snap->view_projection, eye);
        struct Row { const baseline::Entity *e; double dist; };
        std::vector<Row> rows;
        if (have)
            for (const auto &e : snap->entities) {
                if (e.kind == baseline::EntityKind::AI) continue;
                double dist = 0;
                if (have_eye) { const double dx = e.feet.x - eye.x, dy = e.feet.y - eye.y, dz = e.feet.z - eye.z; dist = std::sqrt(dx * dx + dy * dy + dz * dz); }
                rows.push_back({&e, dist});
            }
        std::sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
            if (a.e->team != b.e->team) return a.e->team > b.e->team;
            return a.dist < b.dist;
        });
        text(123, 214, have ? "Name" : "", muted, 13, bold);
        text(560, 214, "Team", muted, 13, bold);
        text(690, 214, "Health", muted, 13, bold);
        text(800, 214, "Distance", muted, 13, bold);
        if (!have) center(568, 390, snap ? "Waiting for snapshot data" : "No snapshot", muted, 16);
        else if (rows.empty()) center(568, 390, "No players in snapshot", muted, 16);
        int ri = 0;
        for (const auto &r : rows) {
            if (ri >= 10) break;
            const float y = 246 + ri * 34;
            const auto &e = *r.e;
            const auto &st = e.team ? vis.team : vis.players;
            const Color c = st.custom_color ? ImGui::ColorConvertFloat4ToU32(ImVec4(st.color[0], st.color[1], st.color[2], 1.f))
                                            : (e.team ? rgb(97, 255, 140) : rose);
            dot(131, y, 5, c);
            text(150, y, e.name.empty() ? "player" : e.name.c_str(), white, 15, bold);
            text(560, y, e.team ? "Team" : "Enemy", c, 14, bold);
            char hb[32]; std::snprintf(hb, sizeof hb, "%.0f HP", e.health);
            text(690, y, hb, label, 14);
            char db[32]; std::snprintf(db, sizeof db, "%.0f m", r.dist);
            text(800, y, db, label, 14);
            ++ri;
        }
    } else if (world) {
        // Visuals > World: a real radar of the live snapshot entities (the snapshot has no loot or
        // server data, so those mock controls are gone).
        card(102, 151, 485, 246, "Radar", Icon::Map);
        toggle("Radar", vis.radar, 526, 178, 40, false);
        tip("Top-down view of the live snapshot entities around the camera eye");
        text(x, 200, "Live snapshot entities relative to the camera (forward = up)", muted, 13);
        float range = static_cast<float>(vis.radar_range);
        slider("Radar range", range, 5, 100, 5, "%.0f m", x, 246, w);
        if (range != static_cast<float>(vis.radar_range)) vis.radar_range = range;
        toggle("Labels & distance", vis.radar_labels, x, 296, w);
        toggle("Camera FOV wedge", vis.radar_fov, x, 342, w);
        card(102, 415, 485, 225, "Snapshot categories", Icon::Layers);
        auto snap = host.runtime ? host.runtime->snapshot : nullptr;
        std::size_t players = 0, ai = 0;
        if (snap && snap->world_ready)
            for (const auto &e : snap->entities) (e.kind == baseline::EntityKind::AI ? ai : players)++;
        dot(x + 6, 493, 5, accent);
        text(x + 22, 493, "Players", muted, 15);
        right(x + w, 493, std::to_string(players).c_str(), white, 15, bold);
        dot(x + 6, 535, 5, rose);
        text(x + 22, 535, "Enemies", muted, 15);
        right(x + w, 535, std::to_string(ai).c_str(), white, 15, bold);
        text(x, 590, snap && snap->world_ready ? "Radar follows the snapshot camera eye and view-projection." : "Waiting for a world-ready snapshot.", muted, 13);
    } else {
        // Visuals > Players / AI: real per-category ESP style for the live snapshot entities.
        auto &a = state.tab == 0 ? vis.players : state.tab == 1 ? vis.team : vis.ai;
        card(102, 151, 485, 270, state.tab == 0 ? "Player box (enemy players)" : state.tab == 1 ? "Team box (teammates)" : "Enemy box (AI)", Icon::Box);
        toggle("Draw category", a.enabled, 526, 178, 40, false);
        tip(state.tab == 0 ? "Draw / hide enemy players" : state.tab == 1 ? "Draw / hide teammates" : "Draw / hide AI enemies");
        toggle("Box", a.box, x, 212, w);
        int style = a.corner ? 0 : 1;
        combo("Box style", style, {"Corners", "Full"}, x, 250, w);
        if ((style == 0) != a.corner) a.corner = style == 0;
        slider("Thickness", a.box_thickness, 1, 5, .1f, "%.1f px", x, 288, w);
        toggle("Fill box", a.fill, x, 326, w);
        color_swatch("Box color", a.color, a.custom_color, x, 364, w);
        // First-class skeleton colour swatch (reset returns to the label text colour).
        color_swatch("Skeleton color", a.skeleton_color, a.custom_skeleton_color, x, 402, w, &p.settings.text_color);
        card(102, 439, 485, 216, "Labels & indicators", Icon::Tag);
        if (tool("extras", Icon::Sliders, 550, 466, "More label settings"))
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
        toggle("Name", a.name, x, 509, w);
        toggle("Distance", a.distance, x, 545, w);
        toggle("Health bar", a.health, x, 581, w);
        toggle("Read skeleton", a.skeleton, x, 617, w);
    }
    preview(false);
    ImGui::PopID();
}

void UI::preview(bool big) {
    auto &p = state.cfg();
    const bool world = state.tab == 4, snapshotTab = false, server = state.tab == 5;
    const float x = big ? 12 : 605, y = big ? 12 : 151, w = big ? 1036 : 429, h = big ? 642 : 489;
    const float mid = x + w / 2, top = y + 54, bottom = y + h - 1, available = bottom - top;
    card(x, y, w, h, world ? "Radar (live snapshot)" : server ? "Server players" : state.tab == 3 ? "Loot (live snapshot)" : snapshotTab ? "Live snapshot" : state.tab == 0 ? "Players (live snapshot)" : state.tab == 1 ? "Team (live snapshot)" : "AI (live snapshot)", Icon::Scan);
    if (!snapshotTab && !server) {
        auto &vis0 = state.cfg().visuals;
        if (world) {
            if (tool("show", vis0.loot ? Icon::Eye : Icon::Hide, x + w - 67, y + 27,
                     vis0.loot ? "Hide indicators" : "Show indicators"))
                vis0.loot = !vis0.loot;
        } else if (state.tab == 3) {
            if (tool("show", vis0.loot_style.enabled ? Icon::Eye : Icon::Hide, x + w - 67, y + 27,
                     vis0.loot_style.enabled ? "Hide loot ESP" : "Draw loot ESP"))
                vis0.loot_style.enabled = !vis0.loot_style.enabled;
        } else {
            auto &a = state.tab == 0 ? vis0.players : state.tab == 1 ? vis0.team : vis0.ai;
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
    if (server) {
        auto snap = host.runtime ? host.runtime->snapshot : nullptr;
        if (!snap || !snap->world_ready) {
            center(mid, top + available * .5f, snap ? "Waiting for snapshot data" : "No snapshot", muted, 16);
        } else {
            struct PRow { const baseline::Entity *e; };
            std::vector<PRow> rows;
            for (const auto &e : snap->entities)
                if (e.kind != baseline::EntityKind::AI) rows.push_back({&e});
            std::sort(rows.begin(), rows.end(), [](const PRow &a, const PRow &b) { return a.e->team > b.e->team; });
            const auto &vis0 = p.visuals;
            int ri = 0;
            for (const auto &r : rows) {
                if (ri >= 14) break;
                const auto &e = *r.e;
                const auto &st = e.team ? vis0.team : vis0.players;
                const Color c = st.custom_color ? ImGui::ColorConvertFloat4ToU32(ImVec4(st.color[0], st.color[1], st.color[2], 1.f))
                                                : (e.team ? rgb(97, 255, 140) : rose);
                const float ry = top + 24 + ri * 30;
                dot(x + 26, ry, 5, c);
                text(x + 42, ry, e.name.empty() ? "player" : e.name.c_str(), white, 15, bold);
                text(x + w - 150, ry, e.team ? "Team" : "Enemy", c, 13, bold);
                char hb[32]; std::snprintf(hb, sizeof hb, "%.0f HP", e.health);
                right(x + w - 20, ry, hb, label, 13);
                ++ri;
            }
            if (!ri) center(mid, top + available * .5f, "No players in snapshot", muted, 16);
        }
        d->PopClipRect();
        return;
    }
    if (state.tab == 3) {
        // Loot list: nearest live loot / containers in the snapshot.
        auto snap = host.runtime ? host.runtime->snapshot : nullptr;
        if (!snap || !snap->world_ready) {
            center(mid, top + available * .5f, snap ? "Waiting for snapshot data" : "No snapshot", muted, 16);
        } else {
            baseline::Vec3 eye{};
            const bool have_eye = baseline::skeleton::camera_eye_from_vp(snap->view_projection, eye);
            struct LRow { const baseline::Entity *e; double dist; };
            std::vector<LRow> rows;
            for (const auto &e : snap->entities) {
                if (e.kind != baseline::EntityKind::Loot) continue;
                double dist = 0;
                if (have_eye) { const double dx = e.feet.x - eye.x, dy = e.feet.y - eye.y, dz = e.feet.z - eye.z; dist = std::sqrt(dx * dx + dy * dy + dz * dz); }
                rows.push_back({&e, dist});
            }
            std::sort(rows.begin(), rows.end(), [](const LRow &a, const LRow &b) { return a.dist < b.dist; });
            const auto &ls = p.visuals.loot_style;
            const int maxRows = big ? 16 : 12;
            int ri = 0;
            for (const auto &r : rows) {
                if (ri >= maxRows) break;
                const auto &e = *r.e;
                const auto &cc = ls.color_by_category && e.category < 5 ? ls.category_colors[e.category] : ls.color;
                const Color c = rgb(int(cc[0] * 255), int(cc[1] * 255), int(cc[2] * 255));
                const float ry = top + 22 + ri * (big ? 34 : 34);
                dot(x + 26, ry, 5, c);
                text(x + 42, ry, e.name.empty() ? "Loot" : e.name.c_str(), white, big ? 16 : 14, bold);
                char tb[48];
                const char *cn = e.category < 5 ? baseline::loot::category_names[e.category] : "Unknown";
                std::snprintf(tb, sizeof(tb), "%s | T%u", cn, unsigned(e.tier));
                text(x + w - 250, ry, tb, label, 13);
                char db[32];
                std::snprintf(db, sizeof(db), "%.1f m", r.dist);
                right(x + w - 20, ry, db, label, 13);
                ++ri;
            }
            if (!ri) center(mid, top + available * .5f, "No loot in snapshot", muted, 16);
            else {
                char cnt[64];
                std::snprintf(cnt, sizeof(cnt), "%zu nearby", rows.size());
                right(x + w - 68, y + 27, cnt, muted, 12);
            }
        }
        d->PopClipRect();
        return;
    }
    if (!world) {
        // Live snapshot preview (team / players / AI tabs: that category only).
        auto snap = host.runtime ? host.runtime->snapshot : nullptr;
        if (snap && snap->world_ready && !snap->entities.empty()) {
            baseline::visuals::Settings filtered = p.visuals;
            filtered.loot_style.enabled = false;
            if (state.tab == 0) { filtered.team.enabled = false; filtered.ai.enabled = false; }
            else if (state.tab == 1) { filtered.players.enabled = false; filtered.ai.enabled = false; }
            else if (state.tab == 2) { filtered.players.enabled = false; filtered.team.enabled = false; }
            goji_app::draw_entities(d, snap.get(), p.settings, &filtered, true, pt(x + 1, top), sz(w - 2, available), s);
        } else {
            center(mid, top + available * .5f, snap ? "Waiting for snapshot data" : "No snapshot", muted, 16);
        }
        d->PopClipRect();
        return;
    }
    auto &vis = p.visuals;
    {
        // Live radar: snapshot entities in the camera's right/forward frame around the camera eye.
        const float rad = available * .37f, cy = top + available * .47f;
        for (int i = -8; i <= 8; ++i) {
            stroke(mid + i * 26, top, mid + i * 26, bottom, rgb(16, 25, 34));
            stroke(x, cy + i * 26, x + w, cy + i * 26, rgb(16, 25, 34));
        }
        auto snap = host.runtime ? host.runtime->snapshot : nullptr;
        if (!vis.radar) {
            center(mid, cy, "Radar off", muted, 16);
            d->PopClipRect();
            return;
        }
        baseline::Vec3 eye{};
        const auto &m = snap ? snap->view_projection.m : std::array<float, 16>{};
        const double p00 = std::sqrt(double(m[0]) * m[0] + double(m[1]) * m[1] + double(m[2]) * m[2]);
        if (!snap || !snap->world_ready || !(p00 > 0.05) || !baseline::skeleton::camera_eye_from_vp(snap->view_projection, eye)) {
            center(mid, cy, snap && snap->world_ready ? "Camera view-projection not ready" : (snap ? "Waiting for snapshot data" : "No snapshot"), muted, 16);
            d->PopClipRect();
            return;
        }
        // Camera axes from M = transpose(view * projection): row0/p00 = right, row3 normalized = forward.
        const double rx0 = m[0] / p00, ry0 = m[1] / p00, rz0 = m[2] / p00;
        double fx = m[12], fy = m[13], fz = m[14];
        const double fl = std::sqrt(fx * fx + fy * fy + fz * fz);
        if (fl > 1e-6) { fx /= fl; fy /= fl; fz /= fl; } else { fx = fz = 0; fy = 1; }
        const float range = static_cast<float>(std::clamp(vis.radar_range, 5.0, 100.0));
        auto to_radar = [&](const baseline::Vec3 &wpos, ImVec2 &out, double &dist) {
            const double dx = wpos.x - eye.x, dy = wpos.y - eye.y, dz = wpos.z - eye.z;
            const double r = dx * rx0 + dy * ry0 + dz * rz0;   // right (+ = right on the radar)
            const double f = dx * fx + dy * fy + dz * fz;      // forward (+ = up on the radar)
            dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            out = ImVec2(mid + rad * static_cast<float>(r / range), cy - rad * static_cast<float>(f / range));
            return std::abs(r) <= range && std::abs(f) <= range;
        };
        for (int j = 1; j <= 4; ++j)
            d->AddCircle(pt(mid, cy), s * rad * j / 4, alpha(accent, j == 4 ? 175 : 55), 96);
        stroke(mid - rad, cy, mid + rad, cy, alpha(accent, 88));
        stroke(mid, cy - rad, mid, cy + rad, alpha(accent, 88));
        if (vis.radar_fov) {
            const double half = std::atan(1.0 / p00); // horizontal half FOV
            for (double sgn : {-1.0, 1.0}) {
                const float ex = mid + rad * static_cast<float>(sgn * std::sin(half));
                const float ey = cy - rad * static_cast<float>(std::cos(half));
                stroke(mid, cy, ex, ey, alpha(accent, 120), 1.5f);
            }
        }
        dot(mid, cy, 5, white);
        center(mid, cy - rad - 14, "FWD", muted, 12, bold);
        char rng[24];
        std::snprintf(rng, sizeof(rng), "%.0f m", range);
        center(mid, cy + rad + 18, rng, muted, 14);
        int drawn = 0;
        for (const auto &e : snap->entities) {
            ImVec2 p2;
            double dist = 0;
            if (!to_radar(e.feet, p2, dist)) continue;
            const Color c = e.kind == baseline::EntityKind::AI ? rose : (e.team ? rgb(97, 255, 140) : accent);
            dot(p2.x, p2.y, 10, alpha(c, 50));
            dot(p2.x, p2.y, 4.5f, c);
            if (vis.radar_labels) {
                char lbl[40];
                std::snprintf(lbl, sizeof(lbl), "%s %.0fm", e.kind == baseline::EntityKind::AI ? "AI" : "P", dist);
                text(p2.x + 10, p2.y - 12, lbl, white, 12, bold);
            }
            ++drawn;
        }
        if (!drawn)
            center(mid, cy, "No entity in radar range", muted, 15);
        d->PopClipRect();
        return;
    }
}
} // namespace goji
