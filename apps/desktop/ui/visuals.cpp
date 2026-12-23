#include "ui.hpp"
#include <unordered_map>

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

        // ---- Loot catalogue: every loot entry overall, de-duplicated into name groups; search
        // by name, filter by type / rarity, toggle specific entries, favourite entries (drawn
        // with their own colour / size / marker style). ----
        struct CatGroup { std::string name; std::uint8_t category, tier_min, tier_max; bool is_item; std::vector<std::uint64_t> keys; };
        static const std::vector<CatGroup> cat = [] {
            std::vector<CatGroup> v;
            v.reserve(baseline::loot::def_count + baseline::loot::item_count);
            std::unordered_map<std::string, std::size_t> idx;
            auto add = [&](const char *nm, std::uint8_t cat_, std::uint8_t tier, bool is_item, std::uint64_t key) {
                std::string lname;
                for (const char *c = nm; *c; ++c) lname.push_back((*c >= 'A' && *c <= 'Z') ? char(*c - 'A' + 'a') : *c);
                const std::string id = lname + (is_item ? "|i|" : "|c|") + std::to_string(int(cat_));
                const auto it = idx.find(id);
                if (it == idx.end()) {
                    idx.emplace(id, v.size());
                    CatGroup g;
                    g.name = nm;
                    g.category = cat_;
                    g.tier_min = g.tier_max = tier;
                    g.is_item = is_item;
                    g.keys.push_back(key);
                    v.push_back(std::move(g));
                } else {
                    auto &g = v[it->second];
                    g.tier_min = std::min(g.tier_min, tier);
                    g.tier_max = std::max(g.tier_max, tier);
                    g.keys.push_back(key);
                }
            };
            for (const auto &d : baseline::loot::loot_defs)
                add(d.name, std::min<std::uint8_t>(d.category, 5), d.tier, false, baseline::loot::def_key(d.def));
            for (const auto &it : baseline::loot::loot_items)
                if (it.id) add(it.name, std::min<std::uint8_t>(it.category, 5), it.tier, true, baseline::loot::item_key(it.id));
            for (const auto &ca : baseline::loot::container_archetypes)
                add(ca.en, 5, 0, false, baseline::loot::def_key(ca.def));
            for (const auto &id : baseline::loot::item_def_names)
                add(id.en, 5, 0, true, baseline::loot::def_key(id.def));
            return v;
        }();
        static char search[64] = {};
        static int type_filter = 0; // 0 all, 1 items, 2 containers, 3 favourites
        static int tier_filter = -1; // -1 any, 0..5
        static int page = 0;
        auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c; };
        char q[64]{};
        for (size_t i = 0; i < sizeof(search) - 1 && search[i]; ++i) q[i] = lower(search[i]);
        auto group_fav = [&](const CatGroup &e) { return ls.in_fav(e.keys[0]); };
        auto group_on = [&](const CatGroup &e) {
            const bool fallback = (e.is_item ? ls.items : ls.containers) &&
                                  (e.category >= 5 || ls.category_on[e.category]) && e.tier_max >= ls.min_tier;
            return ls.is_on(e.keys[0], fallback);
        };
        auto set_group_on = [&](const CatGroup &e, bool value) { for (const auto k : e.keys) ls.set_on(k, value); };
        auto match = [&](const CatGroup &e) {
            const bool fav = group_fav(e);
            if (type_filter == 1 && !e.is_item) return false;
            if (type_filter == 2 && e.is_item) return false;
            if (type_filter == 3 && !fav) return false;
            if (tier_filter >= 0 && (tier_filter < e.tier_min || tier_filter > e.tier_max)) return false;
            if (q[0]) {
                char hl[128]{};
                size_t j = 0;
                for (; e.name[j] && j < sizeof(hl) - 1; ++j) hl[j] = lower(e.name[j]);
                if (!std::strstr(hl, q)) return false;
            }
            return true;
        };
        std::vector<const CatGroup *> hits;
        hits.reserve(256);
        for (const auto &e : cat)
            if (match(e)) hits.push_back(&e);
        std::stable_sort(hits.begin(), hits.end(), [&](const CatGroup *a, const CatGroup *b) {
            const bool fa = group_fav(*a), fb = group_fav(*b);
            if (fa != fb) return fa;
            if (a->is_item != b->is_item) return !a->is_item;
            if (a->category != b->category) return a->category < b->category;
            return a->name < b->name;
        });
        constexpr int rows_per_page = 14;
        const int pages = std::max(1, int((hits.size() + rows_per_page - 1) / rows_per_page));
        page = std::clamp(page, 0, pages - 1);
        const float cx0 = 102, cy0 = 880, cw = 932, ch = 712;
        card(cx0, cy0, cw, ch, "Loot catalogue", Icon::Search);
        {
            char cnt[96];
            std::snprintf(cnt, sizeof(cnt), "%zu matching / %zu entries (repeats merged)", hits.size(), cat.size());
            right(cx0 + cw - 22, cy0 + 27, cnt, muted, 12);
        }
        ImGui::SetCursorScreenPos(pt(cx0 + 22, cy0 + 64));
        ImGui::SetNextItemWidth(330 * s);
        ImGui::InputTextWithHint("##loot_search", "Search by name...", search, sizeof(search));
        if (button("Clear", cx0 + 362, cy0 + 84, 70)) { search[0] = 0; page = 0; }
        auto chip = [&](const char *id, float bx, float by, float bw, const char *txt, bool active) {
            const bool pressed = hit(id, bx, by - 14, bw, 28);
            fill(bx, by - 14, bw, 28, active ? alpha(accent, 40) : well, 7);
            border(bx, by - 14, bw, 28, active ? accent : line, 7);
            center(bx + bw * .5f, by, txt, active ? accent : goji::label, 12.5f, active ? bold : normal);
            return pressed;
        };
        {
            const char *types[] = {"All", "Items", "Containers", "Favourites"};
            float tx = cx0 + 450;
            for (int i = 0; i < 4; ++i) {
                const float bw = i == 0 ? 48.f : (i == 1 ? 64.f : (i == 2 ? 92.f : 104.f));
                if (chip(types[i], tx, cy0 + 84, bw, types[i], type_filter == i)) { type_filter = i; page = 0; }
                tx += bw + 6;
            }
        }
        {
            const char *tiers[] = {"Any tier", "T0", "T1", "T2", "T3", "T4", "T5"};
            float tx = cx0 + 22;
            for (int i = 0; i < 7; ++i) {
                const float bw = i == 0 ? 72.f : 40.f;
                if (chip(tiers[i], tx, cy0 + 122, bw, tiers[i], tier_filter == i - 1)) { tier_filter = i - 1; page = 0; }
                tx += bw + 6;
            }
            text(tx + 10, cy0 + 122, "Star = favourite (custom colour, size, marker). Toggle = show/hide every variant of this entry.", muted, 12);
        }
        const float ry0 = cy0 + 152;
        text(cx0 + 30, ry0, "On", muted, 11, bold);
        text(cx0 + 78, ry0, "Fav", muted, 11, bold);
        text(cx0 + 128, ry0, "Name", muted, 11, bold);
        text(cx0 + 430, ry0, "Type", muted, 11, bold);
        text(cx0 + 540, ry0, "Category", muted, 11, bold);
        text(cx0 + 650, ry0, "Tier", muted, 11, bold);
        text(cx0 + 700, ry0, "ID (variants)", muted, 11, bold);
        auto draw_star = [&](float sx, float sy, float r, Color c, bool filled) {
            ImVec2 pts[10];
            for (int i = 0; i < 10; ++i) {
                const float ang = -1.5707963f + i * 0.62831853f;
                const float rr = (i & 1) ? r * 0.45f : r;
                pts[i] = pt(sx + std::cos(ang) * rr, sy + std::sin(ang) * rr);
            }
            if (filled)
                for (int i = 0; i < 10; ++i)
                    d->AddTriangleFilled(pt(sx, sy), pts[i], pts[(i + 1) % 10], c);
            else
                d->AddPolyline(pts, 10, c, ImDrawFlags_Closed, 1.3f * s);
        };
        const int first_row = page * rows_per_page;
        for (int r = 0; r < rows_per_page && first_row + r < int(hits.size()); ++r) {
            const CatGroup &e = *hits[first_row + r];
            const float ry = ry0 + 32 + r * 31;
            const bool fav = group_fav(e);
            const bool on = group_on(e);
            ImGui::PushID(int(e.keys[0]) ^ int(e.keys[0] >> 32) ^ int(e.keys.size()) * 977 ^ (page * 131 + r));
            if ((r & 1) == 0) fill(cx0 + 14, ry - 14, cw - 28, 30, alpha(well, 130), 6);
            const bool toggle_click = hit("on", cx0 + 20, ry - 13, 28, 26);
            fill(cx0 + 28, ry - 8, 16, 16, on ? accent : well, 4);
            border(cx0 + 28, ry - 8, 16, 16, on ? accent : edge, 4);
            if (on) glyph(Icon::Check, cx0 + 36, ry, 12, shell);
            if (toggle_click) set_group_on(e, !on);
            tip("Show / hide this entry (all of its variants; overrides the category and tier filters)");
            const auto &cc0 = e.category < 5 ? ls.category_colors[e.category] : ls.color;
            const auto *fav0 = fav ? ls.find_fav(e.keys[0]) : nullptr;
            const Color cc = fav0 ? rgb(int(fav0->color[0] * 255), int(fav0->color[1] * 255), int(fav0->color[2] * 255))
                                  : rgb(int(cc0[0] * 255), int(cc0[1] * 255), int(cc0[2] * 255));
            dot(cx0 + 62, ry, 5, cc);
            if (hit("fav", cx0 + 80, ry - 13, 28, 26)) {
                if (fav) {
                    for (auto it = ls.favs.begin(); it != ls.favs.end();)
                        if (std::find(e.keys.begin(), e.keys.end(), it->key) != e.keys.end()) it = ls.favs.erase(it); else ++it;
                } else {
                    for (const auto k : e.keys) {
                        bool have = false;
                        for (const auto &x : ls.favs) if (x.key == k) have = true;
                        if (have) continue;
                        baseline::visuals::LootStyle::FavStyle fs;
                        fs.key = k;
                        fs.color = cc0;
                        ls.favs.push_back(fs);
                    }
                }
            }
            draw_star(cx0 + 94, ry, 8.5f, fav ? rgb(255, 214, 92) : muted, fav);
            tip("Add / remove from favourites");
            const bool name_click = hit("name", cx0 + 124, ry - 13, 296, 26);
            char nmb[56];
            std::snprintf(nmb, sizeof(nmb), "%s", e.name.empty() ? "(unnamed)" : e.name.c_str());
            text(cx0 + 128, ry, nmb, fav ? rgb(255, 226, 140) : white, 13, fav ? bold : normal);
            if (name_click) set_group_on(e, !on);
            tip("Click to toggle this entry on / off");
            text(cx0 + 430, ry, e.is_item ? "Item" : "Container", e.is_item ? accent : label, 12);
            text(cx0 + 540, ry, e.category < 5 ? baseline::loot::category_names[e.category] : (e.is_item ? "Item" : "Container"), label, 12);
            char tb[16];
            if (e.tier_min == e.tier_max) std::snprintf(tb, sizeof(tb), "T%u", unsigned(e.tier_max));
            else std::snprintf(tb, sizeof(tb), "T%u-%u", unsigned(e.tier_min), unsigned(e.tier_max));
            text(cx0 + 650, ry, tb, label, 12);
            char idbuf[40];
            const unsigned extra = unsigned(e.keys.size() > 1 ? e.keys.size() - 1 : 0);
            if (e.is_item) {
                if (extra) std::snprintf(idbuf, sizeof(idbuf), "#%llu +%u", (unsigned long long)e.keys[0], extra);
                else std::snprintf(idbuf, sizeof(idbuf), "#%llu", (unsigned long long)e.keys[0]);
            } else {
                if (extra) std::snprintf(idbuf, sizeof(idbuf), "0x%08X +%u", std::uint32_t(e.keys[0]), extra);
                else std::snprintf(idbuf, sizeof(idbuf), "0x%08X", std::uint32_t(e.keys[0]));
            }
            text(cx0 + 700, ry, idbuf, muted, 12);
            if (fav0) {
                if (hit("fcol", cx0 + 798, ry - 12, 44, 24)) ImGui::OpenPopup("Favourite colour");
                fill(cx0 + 798, ry - 11, 44, 22, well, 5);
                border(cx0 + 798, ry - 11, 44, 22, edge, 5);
                fill(cx0 + 803, ry - 7, 34, 14, rgb(int(fav0->color[0] * 255), int(fav0->color[1] * 255), int(fav0->color[2] * 255)), 3);
                ImGui::SetNextWindowPos(pt(cx0 + 740, ry + 16));
                if (ImGui::BeginPopup("Favourite colour")) {
                    float col[4] = {fav0->color[0], fav0->color[1], fav0->color[2], fav0->color[3]};
                    if (ImGui::ColorPicker4("##favcol", col, ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_DisplayHex)) {
                        for (auto &x : ls.favs)
                            if (std::find(e.keys.begin(), e.keys.end(), x.key) != e.keys.end())
                                x.color = {col[0], col[1], col[2], col[3]};
                    }
                    ImGui::EndPopup();
                }
                char sb[16];
                std::snprintf(sb, sizeof(sb), "%.2gx", fav0->size);
                if (hit("fsize", cx0 + 846, ry - 12, 38, 24)) {
                    for (auto &x : ls.favs)
                        if (std::find(e.keys.begin(), e.keys.end(), x.key) != e.keys.end())
                            x.size = x.size >= 2.75f ? 0.75f : x.size + 0.25f;
                }
                fill(cx0 + 846, ry - 11, 38, 22, well, 5);
                center(cx0 + 865, ry, sb, white, 11.5f, bold);
                static const char *styles[] = {"Dot", "Cross", "Ring"};
                const int st = std::clamp(fav0->style, 0, 2);
                if (hit("fstyle", cx0 + 888, ry - 12, 42, 24)) {
                    for (auto &x : ls.favs)
                        if (std::find(e.keys.begin(), e.keys.end(), x.key) != e.keys.end())
                            x.style = (x.style + 1) % 3;
                }
                fill(cx0 + 888, ry - 11, 42, 22, well, 5);
                center(cx0 + 909, ry, styles[st], label, 11.5f, bold);
            }
            ImGui::PopID();
        }
        if (hits.empty())
            center(cx0 + cw * .5f, ry0 + 160, "No loot entries match the search / filters", muted, 15);
        if (button("< Prev", cx0 + 22, cy0 + 678, 82) && page > 0) --page;
        if (button("Next >", cx0 + 112, cy0 + 678, 82) && page + 1 < pages) ++page;
        {
            char pb[64];
            std::snprintf(pb, sizeof(pb), "Page %d / %d", page + 1, pages);
            center(cx0 + cw * .5f, cy0 + 678, pb, muted, 13, bold);
        }
        if (button("Reset on/off + favourites", cx0 + cw - 252, cy0 + 678, 230)) {
            ls.on.clear(); ls.off.clear(); ls.favs.clear();
        }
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
        auto is_mine = [&](std::uint32_t tid) { for (const auto &r : rows) if (r.e->team && r.e->team_id == tid) return true; return false; };
        std::vector<std::uint32_t> order;
        for (const auto &r : rows) if (std::find(order.begin(), order.end(), r.e->team_id) == order.end()) order.push_back(r.e->team_id);
        std::sort(order.begin(), order.end(), [&](std::uint32_t a, std::uint32_t b) {
            const bool la = is_mine(a), lb = is_mine(b);
            if (la != lb) return la;
            if ((a == 0) != (b == 0)) return b == 0;
            return a < b;
        });
        std::sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) { return a.dist < b.dist; });
        text(123, 214, have ? "Name / squad" : "", muted, 13, bold);
        text(560, 214, "Squad", muted, 13, bold);
        text(690, 214, "Health", muted, 13, bold);
        text(800, 214, "Distance", muted, 13, bold);
        if (!have) center(568, 390, snap ? "Waiting for snapshot data" : "No snapshot", muted, 16);
        else if (rows.empty()) center(568, 390, "No players in snapshot", muted, 16);
        int ri = 0;
        for (const std::uint32_t tid : order) {
            if (ri >= 10) break;
            const bool mine = is_mine(tid);
            const auto &st = mine ? vis.team : vis.players;
            const Color c = st.custom_color ? ImGui::ColorConvertFloat4ToU32(ImVec4(st.color[0], st.color[1], st.color[2], 1.f))
                                            : (mine ? rgb(97, 255, 140) : rose);
            int cnt = 0;
            for (const auto &r : rows) if (r.e->team_id == tid) ++cnt;
            char grow[72];
            if (mine) std::snprintf(grow, sizeof grow, "YOUR SQUAD%s (%d)", tid ? (" - team " + std::to_string(tid)).c_str() : "", cnt);
            else if (tid == 0) std::snprintf(grow, sizeof grow, "UNKNOWN SQUAD (%d)", cnt);
            else std::snprintf(grow, sizeof grow, "SQUAD / TEAM %u (%d)", tid, cnt);
            const float gy = 246 + ri * 30;
            text(123, gy, grow, c, 13, bold);
            fill(123, gy + 14, 890, 1, alpha(c, 70));
            ++ri;
            for (const auto &r : rows) {
                if (r.e->team_id != tid || ri >= 10) continue;
                const float yy = 246 + ri * 30;
                const auto &e = *r.e;
                dot(141, yy, 5, c);
                text(160, yy, e.name.empty() ? "player" : e.name.c_str(), white, 14, bold);
                text(560, yy, mine ? "Teammate" : "Enemy", c, 13, bold);
                char hb[32]; std::snprintf(hb, sizeof hb, "%.0f HP", e.health);
                text(690, yy, hb, label, 13);
                char db[32]; std::snprintf(db, sizeof db, "%.0f m", r.dist);
                text(800, yy, db, label, 13);
                ++ri;
            }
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
        // ref /search-style manual mark: opened/searched loot is hidden by Loot > Hide opened.
        card(102, 655, 485, 126, "Searched loot (hide opened)", Icon::Layers);
        if (button("Mark nearest loot searched", x, 700, w) && host.runtime) host.runtime->request_mark_searched(3.0f);
        if (host.runtime) text(x, 748, ("Marked so far: " + std::to_string(host.runtime->mark_search_hits())).c_str(), muted, 12);
        // ref radar settings parity (defaults from ref Marathon.ini): shape / rotation / grid / colours.
        card(102, 795, 485, 480, "Radar style (ref)", Icon::Map);
        int rshape = std::clamp(vis.radar_shape, 0, 2), rrot = std::clamp(vis.radar_rotation, 0, 1), rgrid = std::clamp(vis.radar_grid, 0, 2);
        combo("Shape", rshape, {"Circle", "Rounded", "Square"}, x, 842, w); vis.radar_shape = std::clamp(rshape, 0, 2);
        combo("Rotation", rrot, {"Camera forward", "World north"}, x, 890, w); vis.radar_rotation = std::clamp(rrot, 0, 1);
        combo("Grid", rgrid, {"Rings + cross", "Rings", "Off"}, x, 938, w); vis.radar_grid = std::clamp(rgrid, 0, 2);
        slider_num("Grid rings", vis.radar_grid_rings, 1, 6, 1, "%.0f", x, 986, w);
        slider_num("Max entities", vis.radar_max_entities, 1, 64, 1, "%.0f", x, 1026, w);
        toggle("Show AI", vis.radar_show_ai, x, 1068, w);
        toggle("Show team", vis.radar_show_team, x, 1104, w);
        toggle("Edge clamp", vis.radar_edge_clamp, x, 1140, w);
        if (button("Reset radar style", x, 1196, w)) { vis.radar_shape = 2; vis.radar_rotation = 0; vis.radar_grid = 0; vis.radar_grid_rings = 3; vis.radar_max_entities = 32; vis.radar_show_ai = false; vis.radar_show_team = true; vis.radar_edge_clamp = true; }
        // ref crosshair overlay settings (crosshair_* defaults from ref Marathon.ini).
        card(102, 1291, 485, 372, "Crosshair (ref)", Icon::Aim);
        toggle("Crosshair", vis.crosshair_enabled, x, 1338, w);
        int xstyle = std::clamp(vis.crosshair_style, 0, 2);
        combo("Style", xstyle, {"Cross", "Classic (+)", "Dot"}, x, 1384, w); vis.crosshair_style = std::clamp(xstyle, 0, 2);
        slider("Size", vis.crosshair_size, 2, 60, 0.5f, "%.1f px", x, 1430, w);
        slider("Gap", vis.crosshair_gap, 0, 40, 0.5f, "%.1f px", x, 1470, w);
        slider("Thickness", vis.crosshair_thickness, 0.5f, 10, 0.1f, "%.1f px", x, 1510, w);
        slider("Opacity", vis.crosshair_opacity, 0, 1, 0.05f, "%.2f", x, 1550, w);
        toggle("Center dot", vis.crosshair_center_dot, x, 1592, w * 0.5f);
        toggle("Outline", vis.crosshair_outline, x + w * 0.5f, 1592, w * 0.5f);
        slider("Outline width", vis.crosshair_outline_width, 0.5f, 5, 0.1f, "%.1f px", x, 1630, w);
        // ref combat hides: while the combat (aim) key is held, hide the chosen ESP layers.
        card(102, 1675, 485, 238, "Combat hides (ref)", Icon::Eye);
        toggle("Hide enemy players", vis.combat_hide_players, x, 1722, w);
        toggle("Hide team", vis.combat_hide_team, x, 1758, w);
        toggle("Hide AI", vis.combat_hide_ai, x, 1794, w);
        toggle("Hide loot", vis.combat_hide_loot, x, 1830, w);
        toggle("Hide radar", vis.combat_hide_radar, x, 1866, w);
        // ref ESP outline (esp_outline_enabled / esp_outline_px / esp_box_outline_px / esp_skel_outline_px).
        card(102, 1925, 485, 206, "ESP outline (ref)", Icon::Box);
        toggle("Outline", vis.esp_outline, x, 1970, w);
        slider("Outline px", vis.esp_outline_px, 0, 10, 0.1f, "%.1f px", x, 2010, w);
        slider("Box outline px", vis.esp_box_outline_px, 0, 10, 0.1f, "%.1f px", x, 2050, w);
        slider("Skeleton outline px", vis.esp_skel_outline_px, 0, 10, 0.1f, "%.1f px", x, 2090, w);
        // ref facing line (facing_enabled / facing_length).
        card(102, 2143, 485, 112, "Facing (ref)", Icon::Aim);
        toggle("Facing line", vis.facing_enabled, x, 2188, w);
        slider("Length", vis.facing_length, 0.2f, 5.f, 0.1f, "%.1f m", x, 2228, w);
        // ref world markers (world_* defaults), ai icons, ESP interpolation, hide_team_esp.
        card(102, 2271, 485, 440, "World markers & icons (ref)", Icon::Layers);
        toggle("Turrets", vis.world_turret.enabled, x, 2318, w * 0.5f);
        toggle("Mines", vis.world_mine.enabled, x + w * 0.5f, 2318, w * 0.5f);
        toggle("Birds", vis.world_bird.enabled, x, 2354, w * 0.5f);
        toggle("Exfil", vis.world_exfil.enabled, x + w * 0.5f, 2354, w * 0.5f);
        toggle("Throwables", vis.world_throwable.enabled, x, 2390, w * 0.5f);
        toggle("Hide team ESP", vis.hide_team_esp, x + w * 0.5f, 2390, w * 0.5f);
        toggle("Show AI icons", vis.ai_icons, x, 2426, w * 0.5f);
        slider("AI icon size", vis.ai_icon_size, 8, 48, 0.5f, "%.1f px", x, 2468, w);
        toggle("ESP interpolation", vis.esp_interp_enabled, x, 2510, w * 0.5f);
        slider("Smooth extra ms", vis.esp_smooth_extra_ms, 0, 200, 5, "%.0f ms", x, 2550, w);
        slider("Turret range", vis.world_turret.range, 0, 500, 1, "%.0f m", x, 2590, w);
        slider("Mine range", vis.world_mine.range, 0, 500, 1, "%.0f m", x, 2626, w);
        toggle("ESP behind UI", vis.esp_behind_ui, x, 2666, w * 0.5f);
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
            struct PRow { const baseline::Entity *e; double dist; };
            std::vector<PRow> rows;
            baseline::Vec3 peye{};
            const bool have_peye = baseline::skeleton::camera_eye_from_vp(snap->view_projection, peye);
            for (const auto &e : snap->entities) {
                if (e.kind != baseline::EntityKind::Player) continue;
                double dist = 0;
                if (have_peye) { const double dx = e.feet.x - peye.x, dy = e.feet.y - peye.y, dz = e.feet.z - peye.z; dist = std::sqrt(dx * dx + dy * dy + dz * dz); }
                rows.push_back({&e, dist});
            }
            auto is_mine_p = [&](std::uint32_t tid) { for (const auto &r : rows) if (r.e->team && r.e->team_id == tid) return true; return false; };
            std::vector<std::uint32_t> order;
            for (const auto &r : rows) if (std::find(order.begin(), order.end(), r.e->team_id) == order.end()) order.push_back(r.e->team_id);
            std::sort(order.begin(), order.end(), [&](std::uint32_t a, std::uint32_t b) {
                const bool la = is_mine_p(a), lb = is_mine_p(b);
                if (la != lb) return la;
                if ((a == 0) != (b == 0)) return b == 0;
                return a < b;
            });
            std::sort(rows.begin(), rows.end(), [](const PRow &a, const PRow &b) { return a.dist < b.dist; });
            const auto &vis0 = p.visuals;
            int ri = 0;
            for (const std::uint32_t tid : order) {
                if (ri >= 14) break;
                const bool mine = is_mine_p(tid);
                const auto &st = mine ? vis0.team : vis0.players;
                const Color c = st.custom_color ? ImGui::ColorConvertFloat4ToU32(ImVec4(st.color[0], st.color[1], st.color[2], 1.f))
                                                : (mine ? rgb(97, 255, 140) : rose);
                int cnt = 0;
                for (const auto &r : rows) if (r.e->team_id == tid) ++cnt;
                char grow[72];
                if (mine) std::snprintf(grow, sizeof grow, "YOUR SQUAD%s (%d)", tid ? (" - team " + std::to_string(tid)).c_str() : "", cnt);
                else if (tid == 0) std::snprintf(grow, sizeof grow, "UNKNOWN SQUAD (%d)", cnt);
                else std::snprintf(grow, sizeof grow, "SQUAD / TEAM %u (%d)", tid, cnt);
                const float gy = top + 24 + ri * 28;
                text(x + 26, gy, grow, c, 13, bold);
                fill(x + 26, gy + 13, w - 52, 1, alpha(c, 70));
                ++ri;
                for (const auto &r : rows) {
                    if (r.e->team_id != tid || ri >= 14) continue;
                    const auto &e = *r.e;
                    const float ry = top + 24 + ri * 28;
                    dot(x + 36, ry, 5, c);
                    text(x + 52, ry, e.name.empty() ? "player" : e.name.c_str(), white, 14, bold);
                    text(x + w - 210, ry, mine ? "Teammate" : "Enemy", c, 12.5f, bold);
                    char tb[40];
                    std::snprintf(tb, sizeof tb, "%.0f HP  %.1fm", e.health, r.dist);
                    right(x + w - 20, ry, tb, label, 12);
                    ++ri;
                }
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
        const bool north_up = vis.radar_rotation == 1;
        const int shape = std::clamp(vis.radar_shape, 0, 2); // 0 circle, 1 rounded, 2 square
        auto fcol = [](const std::array<float, 4> &c) {
            return ImGui::ColorConvertFloat4ToU32(ImVec4(c[0], c[1], c[2], c[3]));
        };
        const ImU32 bgc = fcol(vis.radar_bg);
        if (shape == 2) d->AddRectFilled(pt(mid - rad, cy - rad), pt(mid + rad, cy + rad), bgc);
        else if (shape == 1) d->AddRectFilled(pt(mid - rad, cy - rad), pt(mid + rad, cy + rad), bgc, s * rad * 0.18f);
        else d->AddCircleFilled(pt(mid, cy), s * rad, bgc, 96);
        auto to_radar = [&](const baseline::Vec3 &wpos, ImVec2 &out, double &dist) {
            const double dx = wpos.x - eye.x, dy = wpos.y - eye.y, dz = wpos.z - eye.z;
            double r, f;
            if (north_up) { r = dx; f = dy; } // world north = +Y up, +X right
            else { r = dx * rx0 + dy * ry0 + dz * rz0; f = dx * fx + dy * fy + dz * fz; }
            dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            double nr = r / range, nf = f / range;
            const bool in_box = std::abs(nr) <= 1.0 && std::abs(nf) <= 1.0;
            const bool inside = in_box && (shape != 0 || nr * nr + nf * nf <= 1.0);
            if (!inside) {
                if (!vis.radar_edge_clamp) return false;
                if (shape == 0) {
                    if (in_box) { const double rr = std::sqrt(nr * nr + nf * nf); if (rr > 1e-9) { nr /= rr; nf /= rr; } }
                    else { const double mm = std::max(std::abs(nr), std::abs(nf)); if (mm > 1e-9) { nr /= mm; nf /= mm; } }
                } else {
                    const double mm = std::max(std::abs(nr), std::abs(nf));
                    if (mm > 1.0) { nr /= mm; nf /= mm; }
                }
            }
            out = ImVec2(mid + rad * static_cast<float>(nr), cy - rad * static_cast<float>(nf));
            return true;
        };
        const ImU32 grid_col = fcol(vis.radar_grid_color);
        if (vis.radar_grid != 2) {
            const int rings = std::clamp(vis.radar_grid_rings, 1, 6);
            for (int j = 1; j <= rings; ++j) {
                if (shape == 0) d->AddCircle(pt(mid, cy), s * rad * j / rings, grid_col, 96);
                else {
                    const float k = rad * j / rings;
                    d->AddRect(pt(mid - k, cy - k), pt(mid + k, cy + k), grid_col);
                }
            }
            if (vis.radar_grid == 0) {
                stroke(mid - rad, cy, mid + rad, cy, grid_col);
                stroke(mid, cy - rad, mid, cy + rad, grid_col);
            }
        }
        if (vis.radar_fov && !north_up) {
            const double half = std::atan(1.0 / p00); // horizontal half FOV
            for (double sgn : {-1.0, 1.0}) {
                const float ex = mid + rad * static_cast<float>(sgn * std::sin(half));
                const float ey = cy - rad * static_cast<float>(std::cos(half));
                stroke(mid, cy, ex, ey, alpha(accent, 120), 1.5f);
            }
        }
        dot(mid, cy, 5, white);
        center(mid, cy - rad - 14, north_up ? "N" : "FWD", muted, 12, bold);
        char rng[24];
        std::snprintf(rng, sizeof(rng), "%.0f m", range);
        center(mid, cy + rad + 18, rng, muted, 14);
        int drawn = 0;
        const int max_ent = std::clamp(vis.radar_max_entities, 1, 64);
        for (const auto &e : snap->entities) {
            if (drawn >= max_ent) break;
            const bool is_ai = e.kind == baseline::EntityKind::AI;
            if (is_ai ? !vis.radar_show_ai : (e.team ? !vis.radar_show_team : false)) continue;
            ImVec2 p2;
            double dist = 0;
            if (!to_radar(e.feet, p2, dist)) continue;
            const Color c = fcol(is_ai ? vis.radar_ai_color : (e.team ? vis.radar_team_color : vis.radar_enemy_color));
            dot(p2.x, p2.y, 10, alpha(c, 50));
            dot(p2.x, p2.y, 4.5f, c);
            if (vis.radar_labels) {
                char lbl[40];
                std::snprintf(lbl, sizeof(lbl), "%s %.0fm", is_ai ? "AI" : "P", dist);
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
