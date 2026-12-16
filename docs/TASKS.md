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

- [x] Run Windows MSVC workflow and inspect run 49384549279: build and 5/5 tests passed.
- [ ] Test desktop at 2560x1440/120 Hz, resize/minimize, detached panels and mixed DPI.
- [ ] Validate installed MemProcFS runtime and actual DMA latency/failure behavior.
- [ ] Build/test a matching MAKCU SDK and physical device; contract tests are fake API.
- [ ] Implement an engine-specific adapter using a current dump and provenance.
- [ ] Add process-generation verification and automatic reattachment.
- [ ] Add independent discovery/position/detail scheduling based on hardware evidence.
- [ ] Define physical history/1 kHz scheduling requirements before further ABCurves work.

No task above establishes selected-bone aiming or complete UE5 actor enumeration.

## GitHub work queue

- [#1 Windows visual and display validation](https://github.com/ollie7671/DMA-Base/issues/1)
- [#2 DMA and MAKCU hardware validation](https://github.com/ollie7671/DMA-Base/issues/2)
- [#3 Game adapter and measured scheduler](https://github.com/ollie7671/DMA-Base/issues/3)

## 0.4 diagnostics work

- [x] Engine-independent typed inspection, bounded pointer chains and raw/error output.
- [x] Inspection-only connection without a complete game profile.
- [x] Named candidate notes/provenance/evidence with atomic persistence.
- [x] Selected-sample recording and bounded snapshot replay with seek/step/speed.
- [x] Replay isolation, original stale age, session-invalidated inspection requests.
- [ ] User visual/hardware verification of the new panels and inspection mode.

- [x] 0.4 Windows and Ubuntu CI build/tests passed in run 49390081416.
- [#4 Diagnostic workspace visual and hardware validation](https://github.com/ollie7671/DMA-Base/issues/4)

## 0.5 GojiWare / virtual aim

- [x] Pure selected-bone controller, calibration, filters, lock hysteresis and limits.
- [x] Synthetic virtual camera, local activation, reset guards, bounded stepping.
- [x] Separate validated aim presets and copyable virtual report.
- [x] GojiWare shell, Atomic Blue/Evolved Pink, corner/fill/thickness/health controls.
- [x] Portable behavioral tests and Windows x64 cross-build.
- [ ] User Windows visual/focus/resize testing of shell and virtual lab.
- [ ] Hardware integration remains separate from the virtual feature.

## Expanded user feature list

- [x] Independent Players/AI synthetic styles: boxes/types, names, distance,
  health, shield and explicit skeleton; Player shell placeholders/backpack rarity.
- [x] Synthetic loot rarity/type filter, mock server table and range-controlled radar.
- [x] Neck/shoulder/closest bone selection; separate X/Y speed and smoothing; guides.
- [x] Virtual input passthrough report relay and local-dot test.
- [ ] Real visibility source and input passthrough device route.
- [ ] Game-specific field adapters, shell assets, server source and radar orientation.
- [#5 GojiWare visual/virtual aim acceptance](https://github.com/ollie7671/DMA-Base/issues/5)

See FEATURES.md for the complete requested-feature mapping.

- [x] Expanded GojiWare Windows/Ubuntu CI build and 8/8 tests each: run 49396836146.

## 0.5.3 controlled target

User confirmed 0.5.2 initialized successfully and read 4/4 module-header bytes
4D 5A 90 00 at the reported module base. This validates that read only, not any
Marathon gameplay offsets. User agreed to move to an owned test application.
Added GojiTest.exe (main PC publisher), generated flat-records-v1 profile, local
keys for health/count/camera/motion and decoder contract tests. See
CONTROLLED-DMA-TEST.md. Keep acquisition view distinct from local feature fixtures.
Test target does not read other processes, use DMA or emit physical input itself.
Remaining: user two-PC hardware verification, true skeletal data and production
coherence. No user computer/browser was opened by the agent.


## 0.5.4 controlled skeleton and scaling checkpoint

User confirmed all 0.5.3 cross-PC controls looked correct and supplied a live report:
119.84 draw FPS, 0.6202 ms sampled snapshot age, 4,568 updates, one scatter handle,
zero failed ranges and full requested byte counts. This is physical validation of
the owned three-entity test, not game offsets or 512-entity performance.

New flat-records-v2 requires the explicit goji-humanoid14-world-f64-v1 contract.
GojiTest generates offsetof/sizeof-derived metadata, supports 0/1/3/32/128/512
entities and independent B arm animation/P motion. Bones are published as world
vectors and decoded into immutable snapshots in the existing contiguous batch.
Renderer draws the supplied bones; replay preserves them and caps serialized data.
Latest sample_ms, skeleton_entities, bone_points and rejected_skeletons join reports.
Old v1 profiles and bone-free recordings remain supported. Both PCs must upgrade
and the profile must be regenerated/copied. See CONTROLLED-DMA-TEST.md.

Remaining: user hardware timing at 32/128/512 and visual bone checks; atomic
cross-read coherence, game adapters and game skeletal transforms are not claimed.
No user computer/browser was opened. Aim lab/device output remains separate.


## 0.5.5 matrix inspection / camera investigation

Read MARATHON-CAMERA-NOTES.md for the source hash, static code anchors, A/B/C
position evidence, interpretation limits and exact next two-sample test.
Added generic mat4f32 (64-byte) inspection, memory-order display and persistence.
The user already confirmed the 0.5.4 controlled target tests, including scaling,
worked; do not ask for another successful report. The supplied three-entity
report is measured evidence; larger-load latency was not independently captured.
The current game candidate remains suspected; no Marathon adapter/entity/bone
source or live input route is implemented. User computer/browser was not opened.

## Camera variant investigation — 2026-12-14

Recorded corrected live matrix evidence and offline producer/copy paths in
MARATHON-CAMERA-NOTES.md. Found two projection variants and explicit margin
doubling consistent with the observed wider angles; final active-camera source
and variant selection remain unvalidated. Next check is source count, followed
by assessment of slot-zero source matrices. No game adapter or EXE changed.
Numerical matrix calculations and captured constants were checked locally;
no application build/test rerun was needed for this documentation-only change.

## 0.5.6 camera alignment

- [x] Contiguous view/projection diagnostic and pinned world marker controls.
- [x] Explicit convention validation, clipping, stale/error/session invalidation.
- [ ] User screen alignment report with stationary rotation before translation.
- [ ] Active camera/scene lifecycle and game entity discovery remain unvalidated.

## Guided capture 0.5.7

- [x] Synthetic timed protocol, reports, interruption notes and tests.
- [x] Dedicated Windows demo package without live acquisition.
- [ ] Windows visual acceptance of prompt banner and report save flow.
