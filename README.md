# GojiWare

Reusable C++17 acquisition, device input, and Windows visualization baseline.
The desktop uses DirectX 11 and Dear ImGui; its renderer consumes completed
snapshots without issuing memory or mouse-device calls.

**Windows test package: run `GojiWare.exe`.** It opens a synthetic three-entity
scene without DMA hardware. The 0.5 package contains a cross-compiled x64 EXE;
Windows graphics and physical hardware still need runtime testing.

## New in 0.5.14

**Integrated GojiWare desktop UI.** The desktop shell now uses the supplied
`GojiWare-UI` design (1060×666 rounded window, icon rail, header, Inter/Exo2
fonts, vector icons, kaiju artwork with optional pink re-hue) while wiring every
control to real acquisition/settings/visuals/aim/diagnostics state. Pages:
Visuals (Players/AI/World/Snapshot), Virtual aim lab, Connection, Settings,
Performance, Diagnostics and Misc; extra existing settings live in header
popups. Bundled fonts/art keep their OFL notices in `assets/`
(`Inter-OFL.txt`, `Exo2-OFL.txt`). The menu is centered inside the display and
can be toggled with Insert; F11 toggles fullscreen overlay (ESP drawn behind the
menu); F8 toggles entity drawing. `GojiWare.exe --capture out.png [page] [pink]
[tab]` renders the menu to PNG for visual checks without hardware. Still
read-only: renderer consumes snapshots only and never issues memory or input
calls.

## New in 0.5.13

**Discovery workflow helpers.** `offset_scout.exe` gains `verify <profile>`
(resolve a chained profile's camera/world chains and test-read fields),
`watch` (poll a chain's typed value at an interval), `strings` (extract ASCII
and UTF-16 strings from a range), session `prompt <text>` for paced scripts,
`discover --timed SEC` (automatic countdown captures), `--confirm` stage
pauses, and `--write-profile file` (emit a `ready:false` profile draft from
wizard results). The `chain` command now follows the adapter's pointer-chain
semantics exactly. All read-only. See [OFFSET-SCOUT.md](docs/OFFSET-SCOUT.md).

## New in 0.5.12

**Automated discovery wizard.** `offset_scout.exe discover <runtime> <process>
<module> [--profile profiles\marathon.template.json]` runs the camera, entity
source and position stages in one process with sequenced Enter prompts,
aggregates f32/f64 position candidates across actors, and writes
`scout-out/discover-report.json`. Reinforces the read-only contract. See
[OFFSET-SCOUT.md](docs/OFFSET-SCOUT.md).

## New in 0.5.11

**Faster Offset Scout sessions.** `offset_scout.exe session <runtime> <process>
<module> [script-file]` opens MemProcFS once and runs commands from a script
file or stdin, avoiding a full re-initialization per probe. New commands:
`regions` (target VAD map: heaps, private memory, images, stacks), `findptr`
(pointer search around a target ± delta for walking chains toward a static
root), and `heaps`/`private` scan ranges. Scans use the MemProcFS read cache;
`chain`/`dump` still force fresh reads. `dump` now also annotates `f64`
candidates. See [OFFSET-SCOUT.md](docs/OFFSET-SCOUT.md).

## New in 0.5.10

**Offset Scout (read-only MemProcFS discovery CLI).** `offset_scout.exe` is a
Windows x64 command-line tool for finding game offsets without writing to the
target. Commands: `info` (PID, module base, size, PE sections), `chain`
(resolve pointer chains and read typed values/matrices), `dump` (annotated hex
with optional raw save), `scan` (integer/float value search in a range),
`ptrscan` (find static pointers into a range) and `diff` (compare two saved
dumps after moving). It uses only `VMMDLL_MemReadEx` reads, is built when
`BASELINE_WITH_MEMPROCFS=ON`, and ships in the Windows package. See
[OFFSET-SCOUT.md](docs/OFFSET-SCOUT.md) for the walkthrough. No Marathon entity
offset is validated yet; the camera chain remains suspected.

## New in 0.5.9

**Refined Godzilla GUI and preview showcase.** The desktop shell now follows the
reference dark blue-gray menu layout: centred rounded window, 65px icon rail,
top bar with section search, quick preset selector and mode pill, rounded cards,
animated pill toggles, accent-filled sliders and a theme popover. Atomic blue and
Evolved pink signatures are preserved.

**Open the look without a game:** run `GojiWare.exe --preview` (or
`RUN-PREVIEW.cmd`). It loads `profiles/demo.json` fixtures, marks the session
`PREVIEW` and disables Connect; no live process, DMA hardware or input is used.
Scroll wheel works in the content area; drag the title block to move the window.

## New in 0.5.8

**Generic `chained-records-v1` adapter.** Profile-driven pointer chains for the
camera and entity source, separate validated view/projection matrices with
row-vector to snapshot conversion, actor pointer arrays or inline records,
optional root-component indirection and optional health. See
[PORTING.md](docs/PORTING.md). The new `profiles/marathon.template.json` records
the suspected Marathon 249529 camera chain; its entity layout is unconfigured and
`ready` stays `false`. No Marathon entity offset is claimed as validated.

## New in 0.5.7

**Diagnostics > Guided capture** provides a synthetic-only timed prompt and
reporting demo. See [GUIDED-CAPTURE.md](docs/GUIDED-CAPTURE.md). The dedicated
Windows demo package has no live MemProcFS backend or MAKCU automation.

## New in 0.5.6

**Diagnostics > Camera alignment** captures the candidate view/projection in one
128-byte range and displays a pinned diagnostic world point. Follow
[CAMERA-ALIGNMENT.md](docs/CAMERA-ALIGNMENT.md) for the rotation test, report and
limits. This is camera validation tooling, not a Marathon entity adapter.

## New in 0.5.5

Diagnostics now supports `mat4f32`: capture a full 64-byte matrix in one sample.
See [camera investigation and next test](docs/MARATHON-CAMERA-NOTES.md) for the
suspected Marathon candidates and evidence. This release adds inspection tooling;
it does not implement a Marathon ESP adapter.

## Controlled hardware test in 0.5.4

Run `GojiTest.exe` on the main PC, copy its generated `goji-test-profile.json` to
the second PC, and use GojiWare live mode with that profile. See
[CONTROLLED-DMA-TEST.md](docs/CONTROLLED-DMA-TEST.md) for exact commands and checks.
Use Visuals > Adapter snapshot to view the real DMA result. Keep games closed.
0.5.4 adds 14 read bone points per entity, separate arm animation, and 32/128/512
entity presets. Replace both EXEs and regenerate/copy the profile when upgrading.

## New in 0.5

GojiWare adds the reference-inspired sidebar/card layout, Atomic Blue and Evolved
Pink palettes, corner/filled boxes, thickness and health styling, plus a separate
synthetic **Virtual aim lab**. Select a bone, calibrate DPI/cm360 and ADS, adjust
FOV, smoothing and limits, then test camera motion inside the preview.
See [VIRTUAL-AIM.md](docs/VIRTUAL-AIM.md). No physical mouse output is connected.

The requested Players, AI and World features also have a synthetic test workspace,
including shields, shell placeholders, skeletons, rarity filters, radar and mock
server rows. Misc contains a virtual passthrough test. See the exact scope and
live dependencies in [FEATURES.md](docs/FEATURES.md).

## Included

- DirectX 11 host, dockable/detachable ImGui panels and black fullscreen fuser view.
- Box/text colors, font size, three configurable local hotkeys and explicit VSync.
- Named JSON presets, strict validation and replacement through a temporary file.
- Display selection, per-monitor DPI support, frame timing and Copy Report.
- MemProcFS backend: persistent scatter handles, batched reads, per-range validity
  and per-phase telemetry. Live support is compiled into the delivered EXE.
- MAKCU C API wrapper and contract tests; a real device test target is available
  when built against a matching makcu-cpp SDK. No physical device was tested.
- Pinned ABCurves native renderer/model, dry-run demo and transport adapter.
- Synthetic adapter, blank game profile, historical ASA reference information,
  build workflows, task list, review notes and agent handoff.

## Diagnostics added in 0.4

Open **Diagnostics**, then **Memory inspection** or **Recording / replay**. Inspect
supplied addresses as numeric values/vectors/pointers; save named candidate notes
and evidence; record bounded snapshots and inspection samples; replay them with
pause, stepping and scrubbing while disconnected from hardware.

Inspection-only live mode works before a game adapter exists:

```bat
GojiWare.exe --inspect PROCESS.exe MODULE.exe C:\MemProcFS
```

See [DIAGNOSTICS.md](docs/DIAGNOSTICS.md) for the synthetic test, pointer-chain
convention, recording limits and file locations. This is not an offset finder or
a Marathon entity reader. The inspector adds no automatic physical input.

## Run the Windows test

Extract the entire package, then double-click `GojiWare.exe` or `RUN-DEMO.cmd`.
Keep `profiles/demo.json` next to the EXE in its supplied folder.

1. Try Visuals > Players, AI and World; Adapter snapshot shows acquisition data.
2. Change the theme, colors, boxes and font size; save/reload a preset in Settings.
3. Choose a display. F11 toggles fullscreen; Insert hides/shows the menu;
   F8 toggles entity drawing. Hotkeys apply while this application is focused.
4. Test VSync on/off and the frame cap. Use **Copy report** on the Performance page.
5. Send the report and describe any resize, DPI, or display-selection problem.

Settings live at `%LOCALAPPDATA%\DMA-Base\presets`. Save a preset named `default`
to restore it at launch. Panel layout lives separately in `layout.ini`.
Closing the application does not silently overwrite your named presets.

This is an ordinary opaque application/fuser window, not a transparent overlay
injected into another process. A 120 FPS setting is a target, not a measurement
or promise. The GDI example remains available separately as `esp_window.exe`.

## Build

On Windows with Visual Studio C++ tools and CMake:

```bat
BUILD-WINDOWS.cmd -DBASELINE_WITH_ABCURVES=ON
build\Release\GojiWare.exe
```

See [build instructions](docs/BUILD.md) for SDK options and live commands.
The downloadable build includes `dma_probe.exe`, `baseline_demo.exe`, and
`abcurves_demo.exe`; the latter is a dry-run motion-report demonstration.
No device firmware or vendor runtime DLLs are bundled.

## What still needs a game adapter

Offsets alone work only when the target's layout and decoding rules match an
existing adapter. `flat-records-v1` is a documented example, not an Unreal reader.
UE5 entity discovery, name pools, skeletal transforms, camera conventions and
current validated offsets need an adapter. Historical ASA references remain
non-runnable. No new DumpSpace/SDK match is claimed by this release.

The desktop selects synthetic targets/bones and moves a virtual camera in the
aim lab only. MAKCU and ABCurves remain independent components. Live target
selection, physical history capture and a verified 1 kHz output scheduler are not
implemented. Live mode needs a validated profile and compatible MemProcFS DLLs.
Disconnect/reconnect in the desktop performs a fresh process lookup; automatic
reattachment after a process restart is not implemented.

## Source layout and continuation

| Folder | Responsibility |
|---|---|
| `include/baseline/core` | Batched reads, immutable snapshots, telemetry |
| `include/baseline/platform` | MemProcFS Windows backend |
| `include/baseline/devices` | Abstract mouse and MAKCU integration |
| `include/baseline/motion` | ABCurves wrapper |
| `include/baseline/aim` | Pure controller, synthetic simulation and aim presets |
| `include/baseline/games` | Profiles and synthetic adapter |
| `include/baseline/diagnostics` | Typed inspection, candidate files and bounded replay |
| `include/baseline/ui` | Settings/presets and DirectX host |
| `apps` | Desktop, probes and demos |
| `tests`, `scripts`, `.github/workflows` | Verification and packaging |
| `docs` | Handoff, work log, tasks, source review and build notes |
| `reference` | Historical offsets and recorded synthetic reports |
| `vendor` | Pinned sources, models and original dependency licenses |

Start future work with [HANDOFF.md](docs/HANDOFF.md), [TASKS.md](docs/TASKS.md)
and [VALIDATION.md](docs/VALIDATION.md). The GitHub repository is
https://github.com/ollie7671/DMA-Base.
