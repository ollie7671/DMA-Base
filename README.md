# DMA Base

Reusable C++17 acquisition, device input, and Windows visualization baseline.
The desktop uses DirectX 11 and Dear ImGui; its renderer consumes completed
snapshots without issuing memory or mouse-device calls.

**Windows test package: run `dma_base.exe`.** It opens a synthetic three-entity
scene without DMA hardware. The 0.4 package contains a cross-compiled x64 EXE;
Windows graphics and physical hardware still need runtime testing.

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

Open **Memory inspection** or **Recording / replay** from the top menu. Inspect
supplied addresses as numeric values/vectors/pointers; save named candidate notes
and evidence; record bounded snapshots and inspection samples; replay them with
pause, stepping and scrubbing while disconnected from hardware.

Inspection-only live mode works before a game adapter exists:

```bat
dma_base.exe --inspect PROCESS.exe MODULE.exe C:\MemProcFS
```

See [DIAGNOSTICS.md](docs/DIAGNOSTICS.md) for the synthetic test, pointer-chain
convention, recording limits and file locations. This is not an offset finder or
a Marathon entity reader. The inspector adds no automatic physical input.

## Run the Windows test

Extract the entire package, then double-click `dma_base.exe` or `RUN-DEMO.cmd`.
Keep `profiles/demo.json` next to the EXE in its supplied folder.

1. Confirm three moving entities appear in Entity preview.
2. Change colors/font size, dock or detach a panel, save and reload a preset.
3. Choose a display. F11 toggles fullscreen; Insert hides/shows the menu;
   F8 toggles entity drawing. Hotkeys apply while this application is focused.
4. Test VSync on/off and the frame cap. Use **Copy report** in Performance.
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
build\Release\dma_base.exe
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

The desktop does not select targets or automatically move the mouse. MAKCU and
ABCurves are independent integration components; bone selection, an aim
controller, physical history capture and a verified 1 kHz scheduler are not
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
