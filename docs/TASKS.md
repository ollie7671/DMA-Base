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

## 0.5.14 integrated GojiWare UI

- [x] Adopt supplied GojiWare-UI design as desktop shell (unchanged layout).
- [x] Wire all pages/widgets to real runtime state; expose extra settings via
  header popups; add ActorStyle fill/custom color/label size, loot distance,
  custom box/text colors to model with compatible serialization.
- [x] Bundle assets with OFL notices; update CMake/package script to 0.5.14.
- [ ] User Windows DX11 visual/DPI/focus verification of new shell.
- [ ] Live DMA/MemProcFS and Marathon offset validation (separate checklist).

## Offset Scout 0.5.14 (discovery workflow helpers)

- [x] `verify <profile>`, `watch`, `strings`, session `prompt`.
- [x] `discover --timed`, `--confirm`, `--write-profile` draft profile.
- [x] `chain` aligned with `chained-records-v1` adapter pointer semantics.
- [x] `find_strings` helper + portable tests.
- [ ] Live verification of all new commands on the DMA PC.

## Offset Scout 0.5.12 (discover wizard)

- [x] Guided `discover` command (camera -> entity source -> position) with JSON report.
- [x] Portable vec3 candidate and camera-matrix helpers + `offset_discover` test.
- [ ] Live verification of `discover` on the DMA PC; tune candidate rules from real output.

## Offset Scout 0.5.11 (session + chain helpers)

- [x] `session`/`batch` script mode with single MemProcFS initialization.
- [x] `regions`, `findptr`, `heaps`/`private` ranges, cached scans, `f64` dump annotations.
- [ ] Live verification of `regions`/`findptr`/`heaps` and `VMMDLL_Map_GetVadU` on the user's runtime.

## Offset Scout 0.5.10

- [x] Read-only `offset_scout.exe` CLI (`info`, `chain`, `dump`, `scan`, `ptrscan`, `diff`).
- [x] Portable `scout` helpers and tests; documented walkthrough in `docs/OFFSET-SCOUT.md`.
- [ ] Live verification on the user's MemProcFS runtime (camera chain, entity source, position).
- [ ] Fill and validate `profiles/marathon.template.json` from evidence.

## Refined Godzilla GUI 0.5.9

- [x] Reference-style palette, rounded cards, pill toggles, accent sliders and vector icons.
- [x] Icon-rail shell, top bar with search/preset/mode pill and theme popover.
- [x] `--preview [profile.json]` showcase mode and `RUN-PREVIEW.cmd`.
- [ ] Windows visual acceptance of the refreshed menu and layout at user DPI.

## Generic chained adapter 0.5.8

- [x] Reusable `chained-records-v1` profile parsing and adapter with camera/world chains.
- [x] Separate view/projection convention validation and Snapshot matrix conversion.
- [x] Actor pointer array or inline records, optional component pointer, optional health.
- [x] Bounded scan/entity limits, per-actor failure skipping and portable tests.
- [x] Marathon 249529 template with suspected camera chain; entity fields unset.
- [ ] Validate Marathon camera alignment screen mapping on hardware.
- [ ] Discover and validate Marathon entity source, actor stride/layout, position, health and names.
- [ ] Add live entity/bone/name consumers and an input route only after evidence.

## Guided capture 0.5.7

- [x] Synthetic timed protocol, reports, interruption notes and tests.
- [x] Dedicated Windows demo package without live acquisition.
- [ ] Windows visual acceptance of prompt banner and report save flow.

## 2026-12-17 skeleton ESP fix + Aim page + live aim + ABCurves history

- [x] Fix parse_instance f32 world_pos -> double (was the bone ESP draw blocker); skeleton_scan test.
- [x] skeleton_feed.hpp shared feed, captured refresh after scan, skeletons default ON, esp_window live feed + bones.
- [x] Aim page with all aim options + live scene status; scrollable pages; tick_aim every frame.
- [x] LabConfig.live_aim + live_scene.hpp (snapshot 14-joint skeleton -> controller), output via MakcuMouse/DryRun; live_scene test.
- [x] ABCurves 256-report history from real controller reports; model copied next to exe.
- [x] MAKCU COM port field + detected ports hint + status/test-move error text.
- [ ] User live verification: skeleton on fuser display, MAKCU connect/test move, live aim on bones, ABCurves engagement.

## 2026-12-18 multi-skeleton sweep + camera retry

- [x] Feed publishes every 1.66 m humanoid rig (81/96/103 bones) from the 71 MiB actor heap window, deduped, sliced 8 chunks/tick.
- [x] Camera point read retried with projection signature check; adapter sample retried; camfail counter in status.
- [ ] Live check: fuser display shows skeletons/boxes on other players; goji-debug.txt ents/sweep/next/camfail.
- [ ] Map the 85/88-bone (~2.2 m) rigs to the 14 joints (currently skipped).

## Next session queue (2026-12-18 night) - see docs/NEXT-SESSION.md

- [x] Skeleton coverage: per-rig-kind 14-joint tables (85-bone +2, 96-bone +4; 81/88/103 base) and
      collapsed/2.2 m rigs accepted (2.27 m box height) - commit 81721d0. Live re-check pending.
- [x] Players vs AI: Entity::kind / rig_bones (81-bone humanoid = Player, 85/88/96/103 = AI),
      player/ai labels, players=/ai= status; Visuals > Players / AI are live per-category ESP
      styles + filters with live snapshot previews - commit 1116957. Confirm the rule in-game.
- [x] Less jitter: smoothed published root (0.6) + same-chunk pose continuity + one cold-chunk
      attempt per tick (hot retries before the cold limit) - commit 08f343d. Live tick stats pending.
- [x] MAKCU live aim: one batched move per frame, auto-connect on enable, Output card status /
      move counters, global-key activation (works with the game focused), custom VK key capture
      for aim key and hotkeys - commit 1116957. Live aim on a real target pending user check.
- [x] UI audit: World = live snapshot radar, Diagnostics real state card, Misc = MAKCU mouse test
      + aim output monitor, Connection = live snapshot card, ABCurves Jitter applied - commit
      1738323.
- [ ] User live verification of all five items (see HANDOFF latest checkpoint).
- [x] Smoothness (from the shared Marathon_ESP_src.zip hint): player array 0x34F047C8 fast path
      with encrypted coords (XOR key from Unicorn-evaluated stub at module+*(u32*)(slot+0x124),
      cached per RVA) - exact positions every tick, rigs merged onto them, synthetic aim bones
      for array-only players - commit 62f9cf6. unicorn.dll sits in GojiWare-LATEST.
- [ ] User live check: busy lobby `arr=` in goji-debug.txt > 0, boxes smooth, `tick_ms` lower.
- [x] Aim activation on main-PC mouse (Mouse 1 default, VK 1..6 edges, capture accepts mouse
      buttons) - commit 603b84b.
- [x] Tiger / D2 architecture probe: `tiger_layout.hpp` (inline component / D2 component with
      bone pointer / 0x50 pose descriptor), pointer-field probe (`skelptr=`), health-candidate
      scan (`hpc=`), direct component bone reads - commits 4e675f0, cc0ff60.
- [x] Full findings report `docs/FINDINGS-2026-12-18.md`.
- [ ] In-world check of `skelptr=` / `hpc=`; if `skelptr=-` go the handle-pool route
      (`0x3659B6B0`, index = handle & 0x1fff) or pointer-reference scan for the pose block.
