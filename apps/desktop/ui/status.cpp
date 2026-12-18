#include "ui.hpp"

namespace goji {
namespace {
void row(UI &ui, float x, float y, float w, const char *name, const std::string &value, Color c = white) {
    ui.text(x, y, name, label, 15);
    ui.right(x + w, y, value.c_str(), c, 15, bold);
}

void tag(UI &ui, float x, float y, const char *text) {
    const float tw = ui.width(text, 12, bold);
    ui.dot(x - tw - 12, y, 3.5f, ui.accent);
    ui.right(x, y, text, muted, 12, bold);
}

float vceil(float v) {
    if (!std::isfinite(v) || v <= 0) return 1;
    v *= 1.15f;
    const float mag = std::pow(10.f, std::floor(std::log10(v)));
    return std::ceil(v / mag) * mag;
}

void graph(UI &ui, const std::vector<float> &series, float ceiling, float spanSeconds) {
    constexpr float left = 671, right = 1000, top = 305, base = 487;
    const auto a = ui.accent;
    const int count = static_cast<int>(series.size());
    if (count < 2) return;
    for (float v : series) ceiling = std::max(ceiling, v);
    ceiling = vceil(ceiling);
    const float step = (right - left) / (count - 1);
    char value[24];
    for (int j = 0; j <= 4; ++j) {
        const float y = top + (base - top) * j * .25f;
        std::snprintf(value, sizeof(value), "%.0f", ceiling * (4 - j) * .25f);
        ui.right(left - 12, y, value, muted, 13);
        ui.fill(left, y, right - left, 1, line);
    }
    for (int j = 0; j <= 4; ++j) {
        float x = left + (right - left) * j * .25f;
        std::snprintf(value, sizeof(value), "%.0f s", spanSeconds * j * .25f);
        ui.center(x, 506, value, muted, 13);
    }
    std::vector<ImVec2> points(count);
    for (int i = 0; i < count; ++i) {
        const float x = left + i * step, y = base - series[i] * (base - top) / ceiling;
        points[i] = ui.pt(x, std::clamp(y, top, base));
        if (i) {
            const auto previous = points[i - 1];
            ui.d->PrimReserve(6, 4);
            const auto idx = ui.d->_VtxCurrentIdx;
            const auto uv = ImGui::GetFontTexUvWhitePixel();
            for (unsigned k : {0u, 1u, 2u, 0u, 2u, 3u})
                ui.d->PrimWriteIdx(ImDrawIdx(idx + k));
            ui.d->PrimWriteVtx(previous, uv, alpha(a, 55));
            ui.d->PrimWriteVtx(points[i], uv, alpha(a, 55));
            ui.d->PrimWriteVtx(ui.pt(x, base), uv, alpha(a, 3));
            ui.d->PrimWriteVtx(ui.pt(x - step, base), uv, alpha(a, 3));
        }
    }
    ui.d->AddPolyline(points.data(), count, a, 2 * ui.s);
    const auto end = points[count - 1];
    ui.d->AddCircleFilled(end, 8 * ui.s, alpha(a, 45));
    ui.d->AddCircleFilled(end, 4 * ui.s, a);
}
} // namespace

void UI::connection() {
    auto &p = state.cfg();
    auto &rt = *state.runtime;
    const bool running = rt.acquisition.running();
    const bool replay = rt.diagnostics.replay.has_value();
    auto snap = rt.snapshot;
    if (tool("skel_debug", Icon::File, 514, 178, "Save snapshot/skeleton debug to %TEMP%\\goji-debug.txt")) {
        const char *tmp = std::getenv("TEMP");
        std::string path = std::string(tmp ? tmp : ".") + "\\goji-debug.txt";
        if (FILE *f = nullptr; fopen_s(&f, path.c_str(), "w") == 0 && f) {
            std::fprintf(f, "status: %s\nentities: %zu\n", snap ? snap->status.c_str() : "(no snapshot)", snap ? snap->entities.size() : 0);
            if (snap) {
                std::fprintf(f, "world_ready: %d connected: %d seq: %llu rejected: %u\n", int(snap->world_ready), int(snap->process_connected), (unsigned long long)snap->sequence, snap->rejected_skeletons);
                std::fprintf(f, "vp: %.4f %.4f %.4f %.4f | %.4f %.4f %.4f %.4f | %.4f %.4f %.4f %.4f | %.4f %.4f %.4f %.4f\n",
                    snap->view_projection.m[0], snap->view_projection.m[1], snap->view_projection.m[2], snap->view_projection.m[3],
                    snap->view_projection.m[4], snap->view_projection.m[5], snap->view_projection.m[6], snap->view_projection.m[7],
                    snap->view_projection.m[8], snap->view_projection.m[9], snap->view_projection.m[10], snap->view_projection.m[11],
                    snap->view_projection.m[12], snap->view_projection.m[13], snap->view_projection.m[14], snap->view_projection.m[15]);
                for (const auto &e : snap->entities) {
                    std::fprintf(f, "entity id=%llx label=%s health=%.1f bones=%zu feet=(%.2f,%.2f,%.2f) head=(%.2f,%.2f,%.2f)\n",
                        (unsigned long long)e.id, e.label.c_str(), e.health, e.bones.size(), e.feet.x, e.feet.y, e.feet.z, e.head.x, e.head.y, e.head.z);
                    for (std::size_t i = 0; i < e.bones.size(); ++i)
                        std::fprintf(f, "  bone %zu: %.3f %.3f %.3f\n", i, e.bones[i].x, e.bones[i].y, e.bones[i].z);
                }
            }
            std::fclose(f);
            rt.notice = "Debug written: " + path;
        } else rt.notice = "Cannot write " + path;
    }
    card(102, 151, 485, 258, "Session", Icon::Plug);
    if (tool("connect_toggle", Icon::Plug, 550, 178,
             running ? "Disconnect / stop acquisition" : "Connect / start acquisition", running)) {
        if (running)
            rt.stop_acquisition();
        else {
            try { rt.start_acquisition(); } catch (const std::exception &e) { rt.notice = e.what(); }
        }
    }
    int source = replay ? 1 : !running ? 3 : rt.demo ? 0 : 2;
    if (combo("Source", source, {"Synthetic demo", "Sample replay", "Live adapter", "Disconnected"}, 122, 236,
              445)) {
        if (source == 3)
            rt.stop_acquisition();
        else if (source == 0) {
            if (rt.demo) try { rt.start_acquisition(); } catch (const std::exception &e) { rt.notice = e.what(); }
            else rt.notice = "Start GojiWare in demo mode to use the synthetic scene.";
        } else if (source == 2) {
            if (!rt.demo) try { rt.start_acquisition(); } catch (const std::exception &e) { rt.notice = e.what(); }
            else rt.notice = "Restart with --live or --inspect to read a live process.";
        } else if (source == 1) rt.notice = "Load a recording from Diagnostics > Recording & replay.";
    }
    toggle("Show entities", rt.show_entities, 122, 282, 445);
    toggle("Show session details", p.show_details, 122, 328, 445);
    slider_num("Hide stale data", p.settings.stale_ms, 50, 5000, 50, "%.0f ms", 122, 374, 445);

    const bool offline = !running && !replay, shown = rt.show_entities && !offline;
    card(102, 427, 485, 213, "Source details", Icon::Layers);
    row(*this, 122, 486, 445, "Data", offline ? "None" : replay ? "Recorded sample" : rt.source_label());
    char count[64];
    if (offline) std::snprintf(count, sizeof(count), "None");
    else if (!rt.show_entities) std::snprintf(count, sizeof(count), "Hidden");
    else if (snap) std::snprintf(count, sizeof(count), "%zu shown", snap->entities.size());
    else std::snprintf(count, sizeof(count), "Waiting");
    row(*this, 122, 522, 445, "Entities shown", count);
#ifdef GOJI_HAVE_MAKCU
    {
        const bool connected = rt.abc_makcu.connected();
        text(122, 558, "MAKCU", label, 15);
        right(448, 558, rt.makcu_status.c_str(), connected ? accent : muted, 13, bold);
        if (tool("makcu_connect_btn", Icon::Plug, 540, 558, "Connect / disconnect MAKCU"))
            connected ? rt.makcu_disconnect() : rt.makcu_connect(rt.makcu_port);
        if (tool("makcu_test_btn", Icon::Aim, 505, 558, "Test move: +10,+10"))
            rt.makcu_test_move();
        text(122, 598, "COM port", label, 15);
        const std::string detected = rt.makcu_detected();
        ImGui::SetCursorScreenPos(this->snap(198, 598 - 12));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, sz(6, 4));
        ImGui::SetNextItemWidth(76 * s);
        ImGui::InputTextWithHint("##makcu_port", "auto", rt.makcu_port, sizeof rt.makcu_port);
        ImGui::PopStyleVar();
        const std::string hint = detected.empty() ? "empty = auto-detect, none found" : "found: " + detected;
        right(577, 598, hint.c_str(), detected.empty() ? muted : accent, 12, bold);
    }
#else
    row(*this, 122, 601, 445, "Device", rt.demo || rt.preview ? "Loopback demo" : "Offline", muted);
#endif

    // Live snapshot feed: every value is the current runtime state (no decorative artboard).
    card(605, 151, 429, 489, "Live snapshot", Icon::Scan);
    tag(*this, 1014, 178, rt.mode_label().c_str());
    float fy = 236;
    auto feed_row = [&](const char *name, const std::string &value, Color c = white, float size = 15) {
        text(625, fy, name, label, 14);
        right(1014, fy, value.c_str(), c, size, bold);
        fy += 40;
    };
    char fb[192];
    const bool ready = snap && snap->world_ready;
    feed_row("State", replay ? "Replay frame" : offline ? "Disconnected" : !running ? "Stopped" : ready ? "World ready" : "World not ready",
             ready && !replay ? accent : muted);
    if (snap) {
        std::size_t ai_count = 0;
        for (const auto &e : snap->entities)
            if (e.kind == baseline::EntityKind::AI) ++ai_count;
        std::snprintf(fb, sizeof fb, "%zu  (%zu players / %zu ai)", snap->entities.size(), snap->entities.size() - ai_count, ai_count);
        feed_row("Entities", fb);
        const double age = replay ? 0.0
                                  : std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - snap->captured).count();
        if (replay) std::snprintf(fb, sizeof fb, "seq %llu", (unsigned long long)snap->sequence);
        else std::snprintf(fb, sizeof fb, "%.0f ms ago | seq %llu", age, (unsigned long long)snap->sequence);
        feed_row("Snapshot age", fb, age > p.settings.stale_ms ? rose : white);
    } else {
        feed_row("Entities", "-", muted);
        feed_row("Snapshot age", "-", muted);
    }
    // Skeleton feed counters (cam= ents= players= ai= tracked= torn= hot= next= ...): the part of the
    // status before the per-tick counters.
    {
        std::string feed = "-";
        if (snap) {
            const std::string &st = snap->status;
            const auto at = st.find("skelfeed");
            if (at != std::string::npos) {
                const auto end = st.find(" calls=", at);
                const std::string raw = st.substr(at, end == std::string::npos ? end : end - at);
                // Keep the counters that fit the card width: cam ents players ai tracked torn next hot.
                std::string out;
                std::size_t p0 = 0;
                while (p0 < raw.size()) {
                    auto p1 = raw.find(' ', p0);
                    if (p1 == std::string::npos) p1 = raw.size();
                    const std::string tok = raw.substr(p0, p1 - p0);
                    static const char *keep[] = {"cam=", "ents=", "players=", "ai=", "tracked=", "torn=", "next=", "hot="};
                    bool wanted = false;
                    for (const char *k : keep) if (tok.rfind(k, 0) == 0) wanted = true;
                    if (wanted) { if (!out.empty()) out += ' '; out += tok; }
                    p0 = p1 + 1;
                }
                if (!out.empty()) feed = out;
            } else if (!st.empty()) {
                feed = st.substr(0, 36);
            }
        }
        text(625, fy, "Skeleton feed", label, 14);
        text(1014, fy, feed.c_str(), feed == "-" ? muted : white, 11, bold, 1);
        fy += 40;
    }
    // Latest adapter error / status line (truncated to the card width).
    {
        std::string err = snap ? snap->status : std::string("-");
        const auto bar = err.find(" | adapter: ");
        if (bar != std::string::npos) err = "adapter: " + err.substr(bar + 11);
        else { const auto cut = err.find(" tick_ms="); if (cut != std::string::npos) err.erase(cut); }
        if (err.size() > 44) err = err.substr(0, 41) + "...";
        feed_row("Status", err, snap && snap->world_ready ? muted : rose, 12);
    }
    fill(625, 496, 389, 1, line);
    feed_row("Sources", rt.source_label(), white);
    feed_row("Acquisition", running ? "Running" : "Stopped", running ? accent : muted);
    glyph(Icon::Info, 637, 594, 18, muted);
    text(656, 594, replay ? "Replay never connects to a device." : "Acquisition reads only completed snapshots.",
         muted, 15);
}

void UI::performance() {
    auto &p = state.cfg();
    auto &rt = *state.runtime;
    const auto &io = ImGui::GetIO();
    const auto &frames = rt.frame_ms;
    const auto &acq = rt.acquisition_ms;
    const float lastFrame = frames[(rt.frame_index + frames.size() - 1) % frames.size()];
    const float lastAcq = rt.snapshot ? static_cast<float>(rt.snapshot->sample_ms)
                                      : acq[(rt.acquisition_index + acq.size() - 1) % acq.size()];
    card(102, 151, 485, 258, "Chart settings", Icon::Sliders);
    if (tool("copy_report", Icon::Copy, 550, 178, "Copy performance report"))
        ImGui::OpenPopup("Copy report");
    if (tool("acq_totals", Icon::Clock, 514, 178, "Acquisition totals"))
        ImGui::OpenPopup("Acquisition totals");
    if (ImGui::BeginPopup("Copy report")) {
        ImGui::TextUnformatted("Copy the current report to the clipboard?");
        if (ImGui::Button("Copy report")) {
            auto data = rt.report_document(p);
            data["draw_fps"] = io.Framerate;
            ImGui::SetClipboardText(data.dump(2).c_str());
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopup("Acquisition totals")) {
        if (rt.snapshot) {
            constexpr const char *phase_names[] = {"Discovery", "Position", "Details", "Camera", "Diagnostics"};
            const auto &phases = rt.snapshot->telemetry.phases;
            for (unsigned i = 0; i < phases.size(); ++i) {
                const auto &c = phases[i];
                ImGui::Text("%s: %llu batches, %llu failed", phase_names[i],
                            static_cast<unsigned long long>(c.batches),
                            static_cast<unsigned long long>(c.failed));
                ImGui::Text("  execute %.2f ms | %llu bytes", c.execute_ms,
                            static_cast<unsigned long long>(c.received_bytes));
            }
        } else
            ImGui::TextDisabled("No snapshot available");
        ImGui::EndPopup();
    }
    combo("Metric", p.chart, {"Frame time", "Acquisition"}, 122, 236, 445);
    combo("Time range", p.period, {"20 seconds", "60 seconds"}, 122, 282, 445);
    toggle("Show graph", p.graph, 122, 328, 445);
    toggle("Show range summary", p.metrics, 122, 374, 445);
    card(102, 427, 485, 213, "Observed timings", Icon::Clock);
    char fps[32], frameText[32], acqText[32];
    std::snprintf(fps, sizeof(fps), "%.1f FPS", io.Framerate);
    std::snprintf(frameText, sizeof(frameText), "%.2f ms", lastFrame);
    std::snprintf(acqText, sizeof(acqText), "%.2f ms", lastAcq);
    row(*this, 122, 511, 445, "Frame rate", fps);
    row(*this, 122, 556, 445, "Frame time", frameText, p.chart == 0 ? accent : white);
    row(*this, 122, 601, 445, "Acquisition", acqText, p.chart == 1 ? accent : white);

    const int count = std::min<int>(p.period ? 180 : 60, static_cast<int>(frames.size()));
    const auto &source = p.chart ? acq : frames;
    const std::size_t index = p.chart ? rt.acquisition_index : rt.frame_index;
    std::vector<float> series(count);
    for (int i = 0; i < count; ++i)
        series[i] = source[(index + source.size() - count + i) % source.size()];
    card(605, 151, 429, 489, p.chart ? "Acquisition" : "Frame time", Icon::Pulse);
    tag(*this, 1014, 178, rt.mode_label().c_str());
    text(628, 251, p.chart ? acqText : frameText, white, 30, bold);
    right(1012, 254, p.period ? "Long window" : "Short window", muted);
    if (p.graph)
        graph(*this, series, p.chart ? 4.f : 24.f, p.period ? 60.f : 20.f);
    else {
        glyph(Icon::Hide, 820, 380, 26, muted);
        center(820, 414, "Graph hidden", muted, 16);
    }
    fill(625, 538, 389, 1, line);
    if (p.metrics) {
        auto bounds = std::minmax_element(series.begin(), series.end());
        float sum = 0;
        for (float v : series) sum += v;
        const float values[] = {*bounds.first, sum / std::max(1, count), *bounds.second};
        const char *labels[] = {"Minimum", "Average", "Maximum"};
        for (int i = 0; i < 3; ++i) {
            const float cx = 688 + i * 132.f;
            char value[24];
            std::snprintf(value, sizeof(value), "%.2f ms", values[i]);
            center(cx, 570, labels[i], muted, 14);
            center(cx, 599, value, i == 1 ? accent : white, 17, bold);
        }
    } else
        center(820, 588, "Range summary hidden", muted, 15);
}

void UI::diagnostics() {
    auto &p = state.cfg();
    auto &rt = *state.runtime;
    card(102, 151, 485, 489, "Diagnostic views", Icon::File);
    const char *names[] = {"Guided capture", "Camera alignment", "Memory inspection", "Recording & replay"};
    const char *hints[] = {"Timed demo capture prompts and reports", "Read-only camera pair and framing guides",
                           "Little-endian candidate sampling", "Capture snapshots and browse recorded frames"};
    const Icon icons[] = {Icon::Camera, Icon::Scan, Icon::Code, Icon::Layers};
    for (int i = 0; i < 4; ++i) {
        const float cy = 250 + i * 82.f;
        if (hit(names[i], 122, cy - 37, 445, 74)) {
            p.diag = i;
            switch (i) {
            case 0: rt.guided_panel.visible = true; break;
            case 1: rt.camera_check.visible = true; break;
            case 2: rt.diagnostics.visible = true; break;
            case 3: rt.diagnostics.replay_visible = true; break;
            }
        }
        bool active = p.diag == i;
        fill(122, cy - 37, 445, 74, active ? alpha(accent, 20) : ImGui::IsItemHovered() ? line : well, 10);
        border(122, cy - 37, 445, 74, active ? alpha(accent, 100) : line, 10);
        glyph(icons[i], 153, cy, 22, active ? accent : muted);
        text(182, cy - 11, names[i], active ? accent : white, 17, bold);
        text(182, cy + 12, hints[i], muted, 14);
        glyph(Icon::Arrow, 536, cy, 18, active ? accent : muted);
    }
    fill(122, 552, 445, 1, line);
    glyph(Icon::Info, 134, 594, 18, muted);
    text(153, 594,
         rt.diagnostics.capture_active ? "Recording in progress. Replay stays disconnected."
         : rt.diagnostics.replay   ? "Replay active. Acquisition is disconnected."
                                   : "Diagnostic panels only. No recording is active.",
         muted, 15);

    // Right card: real state of the selected diagnostic view + live snapshot (no sample artwork).
    const int diag = std::clamp(p.diag, 0, 3);
    card(605, 151, 429, 489, names[diag], icons[diag]);
    tag(*this, 1014, 178, rt.mode_label().c_str());
    if (hit("diag_open", 625, 214, 389, 34)) {
        switch (diag) {
        case 0: rt.guided_panel.visible = true; break;
        case 1: rt.camera_check.visible = true; break;
        case 2: rt.diagnostics.visible = true; break;
        case 3: rt.diagnostics.replay_visible = true; break;
        }
    }
    fill(625, 214, 389, 34, ImGui::IsItemHovered() ? edge : well, 7);
    border(625, 214, 389, 34, line, 7);
    center(819, 231, (std::string("Open ") + names[diag] + " panel").c_str(), white, 14, bold);
    float dy = 288;
    auto diag_row = [&](const char *name, const std::string &value, Color c = white) {
        row(*this, 625, dy, 389, name, value, c);
        dy += 34;
    };
    char db[160];
    if (diag == 0) {
        const auto s = rt.acquisition.guided.status();
        diag_row("Status", s.running ? "Running" : s.complete ? s.reason : std::string("Idle"), s.running ? accent : white);
        std::snprintf(db, sizeof db, "%d / %d", s.running || s.complete ? std::min(s.step + 1, s.step_count) : 0, s.step_count);
        diag_row("Step", db);
        diag_row("Report", s.complete ? "Saved to runtime folder" : "-");
    } else if (diag == 1) {
        auto snap = rt.snapshot;
        const bool ready = snap && snap->world_ready;
        baseline::Vec3 eye{};
        const bool eye_ok = ready && baseline::skeleton::camera_eye_from_vp(snap->view_projection, eye);
        diag_row("World", ready ? "View-projection ready" : "Not ready", ready ? accent : muted);
        if (eye_ok) std::snprintf(db, sizeof db, "%d | %.1f deg", 1, rt.live_fov_deg);
        else std::snprintf(db, sizeof db, "-");
        diag_row("Camera eye / FOV", db);
        if (eye_ok) std::snprintf(db, sizeof db, "%.1f, %.1f, %.1f", eye.x, eye.y, eye.z);
        else std::snprintf(db, sizeof db, "-");
        diag_row("Eye position", db);
    } else if (diag == 2) {
        auto latest = rt.acquisition.inspections.latest();
        diag_row("Channel", rt.acquisition.inspections.busy() ? "Sampling..." : "Idle", rt.acquisition.inspections.busy() ? accent : white);
        if (latest) {
            diag_row("Last sample", latest->error.empty() ? (latest->value_ok ? "value " + latest->value : std::string("read failed")) : std::string("error"),
                     latest->error.empty() ? accent : rose);
            std::snprintf(db, sizeof db, "%.2f ms | %llu / %llu bytes", latest->elapsed_ms,
                          (unsigned long long)latest->received, (unsigned long long)latest->requested);
            diag_row("Timing", db);
        } else
            diag_row("Last sample", "No request yet", muted);
    } else {
        auto &rep = rt.diagnostics.replay;
        diag_row("Replay", rep ? "Loaded" : "No replay loaded", rep ? accent : muted);
        if (rep) {
            std::snprintf(db, sizeof db, "%zu / %zu | %.2fx", rep->index() + 1, rep->recording().frames().size(),
                          static_cast<double>(rt.diagnostics.speed));
            diag_row("Frame", db);
        } else
            diag_row("Frame", "-", muted);
        diag_row("Recording", rt.diagnostics.capture_active ? "Active" : "Idle", rt.diagnostics.capture_active ? accent : white);
        diag_row("Devices", "Disconnected while replaying", muted);
    }
    fill(625, 470, 389, 1, line);
    dy = 506;
    auto snap = rt.snapshot;
    const bool ready = snap && snap->world_ready;
    diag_row("Snapshot", snap ? (ready ? "World ready" : "Not ready") : "No snapshot", ready ? accent : muted);
    if (snap) {
        std::size_t ai_count = 0;
        for (const auto &e : snap->entities)
            if (e.kind == baseline::EntityKind::AI) ++ai_count;
        std::snprintf(db, sizeof db, "%zu (%zu players / %zu ai)", snap->entities.size(), snap->entities.size() - ai_count, ai_count);
        diag_row("Entities", db);
    }
    if (!rt.notice.empty()) {
        std::string n = rt.notice;
        if (n.size() > 52) n = n.substr(0, 49) + "...";
        text(625, 616, n.c_str(), muted, 12);
    }
}
} // namespace goji
