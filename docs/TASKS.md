# Task tracker

The GitHub Issues are the continuing work queue; this file is an offline map.

## Completed for 0.3

- [x] Separate core/platform/devices/motion/games/ui/app folders.
- [x] Pin upstream ImGui docking sources and preserve provenance/licenses.
- [x] DirectX 11 desktop, docking, detachable panels, explicit VSync/frame cap.
- [x] Color/font-size controls, local hotkeys, named validated JSON presets.
- [x] Monitor selection, fullscreen view, per-monitor DPI, stale-data hiding.
- [x] Performance panel and copyable acquisition report.
- [x] Native portable tests and Windows x64 cross-compilation with live backend.
- [x] Scoped source review, handoff, workflow, package script and local commits.

## Next

- [ ] Run Windows MSVC workflow and inspect the actual run/artifact outcome.
- [ ] Test desktop at 2560x1440/120 Hz, resize/minimize, detached panels and mixed DPI.
- [ ] Validate installed MemProcFS runtime and actual DMA latency/failure behavior.
- [ ] Build/test a matching MAKCU SDK and physical device; contract tests are fake API.
- [ ] Implement an engine-specific adapter using a current dump and provenance.
- [ ] Add process-generation verification and automatic reattachment.
- [ ] Add independent discovery/position/detail scheduling based on hardware evidence.
- [ ] Define physical history/1 kHz scheduling requirements before further ABCurves work.

No task above establishes selected-bone aiming or complete UE5 actor enumeration.
