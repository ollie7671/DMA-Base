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

    card(605, 151, 429, 489, "Session preview", Icon::Scan);
    tag(*this, 1014, 178, rt.mode_label().c_str());
    const Icon symbols[] = {Icon::Layers, Icon::Camera, Icon::Monitor};
    const char *steps[] = {"Source", "Snapshot", "Display"};
    const std::string sourceText = rt.source_label();
    const std::string seqText =
        snap ? "Sequence " + std::to_string(snap->sequence) : std::string("Waiting for snapshot");
    const char *captions[] = {offline ? "No source selected" : replay ? "Sample replay" : sourceText.c_str(),
                              offline ? "No sample" : replay ? "Replay frame" : seqText.c_str(),
                              offline ? "Waiting for a source" : shown ? "Entities visible" : "Entities hidden"};
    const std::string entityText =
        snap ? std::to_string(snap->entities.size()) + " entities" : std::string("0 entities");
    const std::string modeText = rt.mode_label();
    const char *details[] = {modeText.c_str(), replay ? "Replay 01" : entityText.c_str(), shown ? "On" : "Off"};
    for (int i = 0; i < 3; ++i) {
        const float cy = 266 + i * 113.f;
        const bool on = !offline && (i != 2 || shown);
        if (i < 2)
            fill(667, cy + 24, 2, 65, on ? alpha(accent, 75) : line);
        fill(645, cy - 23, 46, 46, on ? alpha(accent, 24) : well, 12);
        glyph(symbols[i], 668, cy, 23, on ? accent : muted);
        text(710, cy - 10, steps[i], white, 17, bold);
        text(710, cy + 13, captions[i], muted, 15);
        if (p.show_details)
            right(1002, cy, details[i], on ? accent : muted, 14, bold);
    }
    fill(625, 552, 389, 1, line);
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

    card(605, 151, 429, 489, names[p.diag], icons[p.diag]);
    tag(*this, 1014, 178, rt.mode_label().c_str());
    static const char *steps[] = {"Start", "Pan left", "Center", "Pan right", "Finish"};
    static const char *framing[] = {"Wide", "Left", "Centered", "Right", "Wide"};
    static const char *times[] = {"00:00", "00:01", "00:02", "00:03", "00:04"};
    static const float shift[] = {0, -40, 0, 40, 0};
    static const float crop[] = {1, .75f, .75f, .75f, 1};
    for (int i = 0; i < 5; ++i) {
        ImGui::PushID(i);
        const float bx = 626 + i * 79.f;
        if (hit("step", bx, 573, 71, 42))
            p.demo_frame = i;
        const bool on = p.demo_frame == i;
        fill(bx, 573, 71, 42, on ? alpha(accent, 28) : ImGui::IsItemHovered() ? line : well, 7);
        center(bx + 35.5f, 594, p.diag == 3 ? times[i] : steps[i], on ? accent : label, 14, bold);
        ImGui::PopID();
    }
    const int i = std::clamp(p.demo_frame, 0, 4);
    const auto tex = state.pink ? host.pinkArt : host.art;
    if (tex) {
        const float iw = crop[i], ih = iw * (234.f / 389.f) * host.artAspect;
        const float u = .5f - shift[i] * .002f;
        const float v = i == 3 ? .40f : .26f;
        d->AddImageRounded(tex, pt(625, 225), pt(1014, 459), {u - iw * .5f, v - ih * .5f},
                           {u + iw * .5f, v + ih * .5f}, IM_COL32_WHITE, 8 * s);
    }
    if (p.diag == 1) {
        for (int k = 1; k < 3; ++k) {
            fill(625 + 389 * k / 3.f, 225, 1, 234, alpha(white, 115));
            fill(625, 225 + 78.f * k, 389, 1, alpha(white, 115));
        }
        border(657, 245, 325, 194, accent, 4);
    }
    char frame[20];
    std::snprintf(frame, sizeof(frame), "%02d / 05", i + 1);
    std::string firstLabel = "Capture step", firstValue = steps[i];
    if (p.diag == 0) {
        const auto s = rt.acquisition.guided.status();
        firstLabel = "Capture step";
        firstValue = s.running
                         ? "Step " + std::to_string(std::min(s.step + 1, s.step_count)) + " / " +
                               std::to_string(s.step_count)
                     : s.complete ? s.reason : "Idle";
    } else if (p.diag == 1) {
        firstLabel = "Framing";
        firstValue = framing[i];
    } else if (p.diag == 2) {
        firstLabel = "Inspection";
        firstValue = rt.diagnostics.visible ? "Window open" : "Read-only candidate";
    } else {
        firstLabel = "Replay time";
        firstValue = rt.diagnostics.replay
                         ? "Frame " + std::to_string(rt.diagnostics.replay->index() + 1)
                         : std::string("No replay loaded");
    }
    row(*this, 625, 489, 389, firstLabel.c_str(), firstValue.c_str(), accent);
    row(*this, 625, 533, 389, "Sample frame", frame);
}
} // namespace goji
