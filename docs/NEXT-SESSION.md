# Handoff for the next session (GojiWare / Marathon 249798)

> **Full session report: `docs/FINDINGS-2026-12-18.md`** (verified memory map, key stubs and
> keys, joint tables, pose descriptors, D2/Tiger architecture reference, every commit, debug
> line reference, open items). The five 2026-12-18 open items are implemented; later commits in
> the same session added the player-array fast path (62f9cf6), Mouse 1 aim activation (603b84b)
> and the Tiger/D2-style skeleton-component probe + layouts (4e675f0, cc0ff60).
>
> **2026-12-18 night update** (commits 81721d0, 1116957, 08f343d, 1738323): the five open items
> below are implemented; see the top four checkpoints in docs/HANDOFF.md for what changed.
> Key deltas vs the text below:
> - Joint tables are per rig kind: 85-bone rigs shift indices >= 26 by +2, 96-bone rigs by +4;
>   81 / 88 / 103 use the base table. "2.2 m" rigs are collapsed/downed poses (torso on ground,
>   head bone raised, bone 3 at ~2.27) and are now accepted with a 2.27 m box height.
> - Entities carry `EntityKind kind` (Player = 81-bone humanoid, AI = 85/88/96/103) and
>   `rig_bones`; labels are `player`/`ai`; feed status adds `players=` and `ai=`.
> - Visuals > Players / AI are real per-category ESP styles + filters (live previews, no artboard);
>   `draw_entities` takes `const visuals::Settings*`. Snapshot tab changes propagate to both.
> - Tracker publishes on a smoothed root (0.6) with same-chunk pose continuity; feed reads at
>   most 1 cold chunk attempt per tick; hot retries are queued before the cold limit.
> - Aim key + hotkeys are captured VK codes (`key_bind` widget, `Runtime::poll_key_capture`);
>   live aim activation reads the global key poll; raw aim output is one MAKCU move per frame;
>   MAKCU auto-connects when live aim + aimbot are enabled (Aim page Output card shows state).
> - Visuals > World = live snapshot radar; Diagnostics right card = real state; Misc = MAKCU
>   mouse test + aim output monitor; Connection = live snapshot card; ABCurves Jitter is applied.
> - Still mock/unused in code: visuals::Settings loot/servers/min_rarity/loot_type fields
>   (kept only for preset compatibility), `UI::lab` fixture simulation (real simulation, synthetic
>   scene), diagnostics replay fixtures.

State at commit `431202a` (2026-12-18 01:40 local). Everything below was verified
live on the user's PC (FPGA DMA, MemProcFS, game build `249798.26.12.10.2300.gol_retail.rc`,
PID 21520, module base `0x7FF72D360000`) or by portable tests (CTest 18/18,
MSVC Release build OK). Build: `cmake --build build --config Release --target dma_base`
-> `build\Release\GojiWare.exe`, copy to `..\GojiWare-LATEST\` (that folder also
holds `models\renderer_global_h80.bin`, `profiles\marathon-camera-test.json`,
`RUN-LIVE.cmd`). Live: `GojiWare.exe --live profiles\marathon-camera-test.json
"C:\Users\ollie\Downloads\MemProcFS_files_and_binaries-win_x64-latest"`.

## Verified live facts (do not re-derive)

- Camera chain: RVA `0x36AE5358` -> `+0x10` -> `+0x8` = camera object; view 16f at
  `+0x10`, projection 16f at `+0x50`, position 3f at `+0xBE0`. The root slot is
  transient with fresh reads (retry; `read_camera_point` retries 24x4 ms and
  checks the projection signature). Camera eye can be recovered from
  `Snapshot::view_projection` (`skeleton::camera_eye_from_vp`) - live mode uses
  that for the local-player filter, no camera-chain read per tick.
- `profiles/marathon-camera-test.json`: world chain = camera object,
  `array_count` must be `"0x4"` (dword +0x0 is 1, +0x4 is 0). Otherwise the
  adapter throws "Entity array unavailable" and `world_ready` stays false.
- Skeleton instance: struct @ `pos_addr - 0x40`: count int64 @+0x18, bone array
  ptr @+0x28, world quat (x,y,z,w) @+0x30, world pos (x,y,z,1.0) @+0x40;
  bones = count x 32 B `[quat(4f), pos(x,y,z,1)]`; world bone = wp + qrot(wq, local).
- Live heap window: instances live in 1 MiB chunks of `0x1BAD3800000..0x1BAD7F00000`.
  The active chunks rotate tick to tick (copies appear/disappear in different
  chunks; a few chunks always hold full copies). Working chunk reads ~6 ms
  uncached; uncommitted chunks 0, 61..67, 70 time out 0.2-0.5 s (park with
  exponential backoff 100..12800 ticks, at most one timeout per tick).
- Rig kinds seen: 81-bone 1.66 m (validated 14-joint mapping
  `joint_bone_index = {6,12,17,1,18,21,2,14,20,74,8,29,7,28}` in
  `include/baseline/games/skeleton_scan.hpp`, docs/marathon-joints-14.txt);
  96- and 103-bone 1.66 m rigs (same heuristic is only approximate there:
  e.g. the 96-rig head joint lands at 1.46 m and "feet" joints at 0.96-1.0 m);
  85/88-bone rigs ~2.2 m (skipped, different joint heights); 10..59-bone
  instances are props. Model-space copies sit at the origin (~0,0,-1.66) and are
  skipped. The local player's rig root is exactly the camera ground point
  (cam.x, cam.y, cam.z-1.5) and is excluded from ESP.
- Pose copies: the game rewrites bone arrays every frame; copies in different
  chunks can differ (r_hand bone 74 local z 1.22 vs 0.48/0.0), and a read taken
  mid-update is torn (zeroed/swapped joints, e.g. pelvis 0 or 1.5, head 0).
  `humanoid_rig` (local z range 0..1.66) + `humanoid_pose_ok` (pelvis 0.40..1.15,
  chest 0.65..1.45, neck 0.85..1.60, head 0.95..1.85, knees 0.08..1.00, feet
  -0.25..0.75 for <=88-bone rigs) filter them; rejected reads keep the last pose.
- Debug: `%TEMP%\goji-debug.txt` every 30 ticks: status (`skelfeed cam= ents=
  tracked= local= model= torn= sweep= next= hot= calls= ok= fail= hits= camfail=
  tick_ms=`), `world_ready`, `entities`, `sample_ms`, `tick_max_ms`, entity list
  with bones. Debug button on the Connection page writes the same on demand.
- Live ticks now: `tick_ms` 14-33 typical (one 129 ms), 9-15 tracked actors in a
  busy lobby, ids stable; hot chunks 1-4, cold rotation 1 chunk/tick, budget
  max(8, hot+2) chunk reads + ONE batched scatter for all bone arrays of the tick.
- `Get-Process Marathon` in the opencode shell sometimes did not list the game
  while the python DMA probe (`%TEMP%\opencode\live_scan.py: connect()`) still
  connected to PID 21520. Trust the probe, not the process list.

## Pipeline / files

- `include/baseline/games/skeleton_feed.hpp`: feed state (`FeedState`),
  `read_camera_point`, `camera_eye_from_vp`, `humanoid_count/rig/pose_ok`,
  `is_model_space`, `is_local_rig`, `make_entity` (feet = rig root, head =
  root + 1.66 m), tracker (`tracked`, greedy nearest match 3.0 m, copy dedupe
  1.0 m, `expire_ticks` 12, ids `0x534B4500 + slot`), `feed_step`, `feed_status`.
- `apps/desktop/runtime.hpp`: Acquisition worker loop (adapter sample with 14x6 ms
  retry + last-good-VP reuse <=250 ms, `skeleton::feed_step`, auto debug file),
  `Runtime` (aim, ABCurves, MAKCU, live aim `tick_live_aim`, `live_scene_from_snapshot`,
  `draw_entities` painter, settings/presets), `UiProfile`.
- `include/baseline/aim/live_scene.hpp`: `scene_from_snapshot` (snapshot VP + 14
  joints -> controller camera frame, 6 aim bones = joints 3,1,0,2,7,4).
- `apps/desktop/ui/*.cpp`: `visuals.cpp` (Visuals tabs + previews), `pages.cpp`
  (Virtual aim lab, **Aim page**, Connection, Settings, Performance, Diagnostics,
  Misc, Fuser), `status.cpp` (connection/performance/diagnostics), `menu.cpp`
  (rail, header, scrollable content, search), `widgets.cpp`, `ui.hpp`.
- `tests/skeleton_scan_test.cpp`, `tests/live_scene_test.cpp` (new),
  `tests/chained_adapter_test.cpp` (template RVA now 0x36AE5358).

## What is still fake / mock in the UI (user wants this cleaned up)

Real and wired to live data: Visuals > **Snapshot** tab (box, style, thickness,
fill, color, labels, health bar, Read skeleton, corner box, label size/color ->
`draw_entities`); Aim page (all aim options, live scene status, ABCurves, MAKCU
connect/test); Connection (session, source, entities count, MAKCU, COM port);
Settings (monitors, vsync, frame cap, stale, fullscreen, font, theme, presets,
hotkeys, tooltips/reduce motion); Performance (real frame/acquisition graphs,
report); Fuser (display settings); Diagnostics sub-panels (guided capture,
camera alignment, memory inspection, recording & replay are real ImGui panels).

Mostly for show today:
- Visuals > **Players / AI** tabs: static kaiju artboard + sample bone
  overlay; their toggles (box/name/distance/health/shield/skeleton/shell/backpack)
  only restyle that picture. `p.visuals.players/ai` do not affect the live ESP.
- Visuals > **World** tab: loot/rarity/radar/server list are a mock picture.
- Virtual aim lab right card: synthetic fixture reticle (real simulation, but
  not live data); its popup holds the same config as the Aim page.
- Diagnostics right card: sample kaiju crop frames ("Capture step 01/05 ...").
- Misc: "Input passthrough" / pointer preview is a virtual relay (arrow keys
  move a drawn dot); About text.
- Connection right card "Session preview" is decorative (chips mirror real state).
- Aim page "Jitter" slider is stored but not used by the controller.

## Open work for the next session (user priorities)

1. **Skeleton coverage / mapping**: not every skeleton loads for players and
   some are mixed up. Derive the correct 14-joint mapping per rig kind (81, 96,
   103 and the 2.2 m 85/88-bone rigs - maybe from bone hierarchy/local positions
   or by inspecting several live rigs), stop dropping the 85/88 rigs once mapped.
2. **Separate Players vs AI** in the tracker/snapshot (rig kind / count / other
   live evidence) and make the Players / AI tabs real category filters (or
   replace them) for the live ESP.
3. **Less jitter**: remaining sources are tick time (5-13 chunk reads + bone
   batch), pose-buffer switching between copies of different ages (entity jumps
   to whichever copy was read first), occasional 200-800 ms cold-chunk timeouts.
   Ideas: per-entity smoothing/prediction, prefer freshest copy, fewer chunk
   reads per tick (hot set could be narrowed once actor chunks are stable).
4. **MAKCU live aim**: make "Enable aimbot + Aim at live skeleton" drive the
   MAKCU mouse (on the main PC) reliably - verify with a real target, tune
   default speeds/counts, and custom keybinds instead of the fixed
   Space/Shift/Alt/V + the 16-key hotkey list (capture real key presses, store VK
   codes; keep validation).
5. **UI audit**: every control must do something real or be removed/disabled
   (artboards, mock world/radar/loot, sample frames, jitter slider...). Populate
   missing fields, make sliders/buttons functional.
6. Keep updating HANDOFF/WORKLOG/TASKS and giving the user test steps after each
   change; use the live probe pattern (`%TEMP%\opencode\live_scan.py`) and the
   debug file for diagnosis.
