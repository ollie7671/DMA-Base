> **Next session: read `docs/NEXT-SESSION.md` first** — consolidated live-verified
> facts, file map, what is still mock in the UI, and the open work list.
> **Complete 2026-12-18 session report: `docs/FINDINGS-2026-12-18.md`.**
> **2026-12-19 pivot: `docs/REF-PAYLOAD-ANCHORS.md` + `docs/LOCAL-PROBE.md`** -
> ref payload DLL found in `ref\~*.tmp`; its three anchor signatures
> (PlayerArray / master table / handle pool) verified on snap9; local no-DMA
> probe `scripts/local_probe.py` added (anchors, pose heap sweep, region/read/
> sig/image).  User wants local direct probing once Marathon is installed on
> this PC.  **Skeleton pointer found live (evening):** ref state
> `DAT_180bcf980+0xe8` (payload RVA `0xbcf980`) holds 0x180-stride records
> with `+0x110` -> SKEL `{type_id, N=81, vertex_count, ptr@+0x10, end@+0x18
> == ptr+N*0x30}` (3x4 f32 bone matrices); verified on all 6 live hub
> records with `scripts/ref_skel_finder.py`.  Game-side DMA source for a
> standalone (no-ref) ESP still open.  See REF-PAYLOAD-ANCHORS.md.

## Checkpoint - 2026-12-19 evening: live skeleton pointer confirmed (ref side)

- Enabled ref chams (`Marathon.ini` chams flags; backup in
  `%TEMP%\opencode\bones\Marathon.ini.bak`), restarted ref (PID 2620,
  payload `~80483765.tmp` base `0x7FFBBB4A0000`, game PID 31080). Log showed
  `no_pose=0`, `implausible_bones>0` (pose lookup running).
- Decompiled `FUN_1800252a0` (render loop) / `FUN_180035f10` /
  `FUN_1800397e0`: state `DAT_180bcf980` (`+0xd0` = 0x7a0 entity vector,
  `+0xe8` = **0x180-byte animated-skeleton record vector**).  Chams
  (`FUN_1801a5830` -> `FUN_18017c0f0`) reads `rec+0x110` = SKEL from the
  0x180 records (gate +0x161 set / +0x15a clear).
- Live: 6 records (handles 0x2CF87219, 0x18F89F84, 0x7FF89F1F, 0x6AF89F8A,
  0x07F89EBF, 0x27F89FB7) -> SKEL type `0x80AA0D7A`, N=81, vertex_count 26,
  ptr/end diff `0xf30 = N*0x30`, 3x4 float matrices (e.g. bone[1]
  translation ~`(0.18, 0, 1.66)`).  SKELs are in ref's own heap (cached
  copies, re-allocated per tick).
- New script `scripts/ref_skel_finder.py` (direct ReadProcessMemory of the ref
  process, no ref HTTP API, no DMA).  Docs: REF-PAYLOAD-ANCHORS.md "Live
  confirmation" section; notes repo docs/21 updated.
- Open: game-memory (DMA) source pointer for the SKEL (needed for
  GojiWare standalone ESP); full `/dump` scans of game heap
  0x1B9D0000000..0x1C500000000 saw no exact SKEL shape yet.
- (night) User in social hub: game-side handle graph mapped:
  PlayerArray slot +0x90 = pose_handle -> handle-pool desc 972 (stride 0x150,
  base 0x1bae4a6ee80, id 0x80872) -> pose entity (== shell_pose_entity);
  pose entity +0x4c = skeleton handle (== /skeletons handle, verified all 11
  players) -> desc 964/963 (stride 0x20) -> 0x20-byte record with handle
  back-references (pose_handle @+0x10), no bone pointer yet.  ref process
  has 193 SKEL-shaped objects (rigs 0x80AA0D7A/81, 0x80AA154A/103,
  0x80AA1425/96, 0x80AA1278/105) = per-tick copies.  Pose-descriptor 0x50
  heap scan over 0x1B900000000..0x1C500000000: 137 candidates in transient
  regions (0x1b9d0.. / 0x1b9db.. / 0x1b9dc.. / 0x1b9dd.. / 0x1bb35..).
- (night, cont.) ref's SKEL builder located: data-state `DAT_180bcd6e0`
  (RVA 0xbcd6e0) +0x3f0 = 0x158 skeleton records (17 live, /skeletons list);
  rec+0xC8 = SKEL (shared_ptr<chams_skin::Pose>), all 17 valid.  Builder
  `FUN_1801790f0` (rig remap+bind * quat pose -> 3x4 matrices, N*0x30).
  Bone records (0x20-byte quat+xyz+1.0) are copied by `FUN_180160220` from
  buffer at data-state+0x1090; count @+0x3c / offset @+0x18 of the 0x50
  hull descriptor.  This is the same 0x20-byte bone-record format as doc 03
  pose descriptors - so the standalone ESP can rebuild the full 81+ bone
  matrices itself with the same math (needs rig remap/bind tables, e.g. from
  ref's marathon_chams_hd.bin or own parse).
- (ref closed) Own FPGA access via MemProcFS python works: `memprocfs.Vmm
  (["-device","fpga"])`, Marathon.exe PID 31080.  Standalone anchor + handle
  graph reads verified (PlayerArray 0x1bae3daa600/0x370/32; pool
  0x1b9d0d3f000; 7 players pose_handle->desc972->+0x4c skeleton handle).
  ref DMA read plan for bone records = data-state+0x1020 (20 entries:
  handle tag, game src ptr, count<<5, dst offset), filling +0x1090 buffer.
- **Self-contained GojiWare (2026-12-19 late):** `docs/MARATHON-OFFSETS.md`
  documents every offset/pointer (RVAs, live values, validation, .text
  signatures to re-find them, handle bit layout, player slot layout, 0x50 pose
  descriptor, session-dependent skeleton heap window, update checklist) and
  `scripts/marathon_offsets.py` validates / re-derives them ref-free
  (`check` = PASS, `sig` -> 0x34F047C0 & 0x3659B6B0, `edges` -> pose_handle ->
  desc 972 -> +0x4C skeleton handle, `scan-window` prints new window).
  Skeleton heap window moved this session -> `skeleton_feed.hpp`
  actor_range_start = `0x1B9DB400000` (size `0x4700000`); rebuilt GojiWare.exe
  (ctest 18/18, live ref-closed run: tracked=17..29, rig=81 real bones,
  hits=1705..2573); copied to GojiWare-LATEST/GojiWare.exe (old .exe.bak).
  Auto skeleton-window hunt added: dry sweep + array actors -> scan
  0x1B9C0000000..0x1BB40000000 (6 MiB/tick) for a humanoid 0x50 descriptor and
  relocate `window_start` (status `win= autowin= hunt=`); unit test added
  (ctest 18/18); old exe keeps `.exe.bak`.

## Latest checkpoint — 2026-12-18 player-array record carries more encoded body points (torso/head/top)

- Snap9 analysis of the 0x370 record: besides the encoded position at `+0x100` (key stub pair at
  `+0x120`/`+0x124`) there are more 16-byte encoded float4 blocks at `+0x140` (torso, root z
  ~+1.15), `+0x170` (head, ~+1.47..1.50; `+0x1E0` repeats it), `+0x1A0` (top, ~+1.50..1.53) and
  `+0x220`/`+0x250`/`+0x280` (decode to (0,0,0,1) when unused). Every block at `+B` has two
  copies of the key stub RVA at `+B+0x20` and `+B+0x24`; both stubs return the same key.
- `player_array::read_slots` decodes torso/head/top for every occupied slot (keys cached per
  RVA like the position key; a few extra Unicorn evals per new slot, then cached). `Slot` gains
  torso/head/top + has_* flags.
- `skeleton_feed` synthetic 14-joint mannequin (array-only players without bones yet) now uses
  the decoded head point for the head joint and torso point for the chest/neck - live aim at the
  real head/chest with zero extra reads of pose descriptors. Merged rigs keep real bones.
- Tests: body-point block decode (torso/head, block+0x24 stub). CTest 18/18; exe copied.

## Checkpoint — 2026-12-18 component probe: nested parent objects, inner offset

- Answer to Astra's "Scenario A (stable descriptor, changing bone buffer) or B (descriptor moves
  too)": live data is **B with several simultaneous copies** - the same rig position is held by
  1-6 identical pose descriptors at different addresses in different 1 MiB heap chunks, the
  chunk set rotates tick to tick (chunk 14 held rigs on 9 ticks then went empty; 15 empty for
  8 ticks then held them; 22 full on all 12; local rig had 5 copies + 5 model-space copies), and
  each descriptor points at its own bone-array buffer (pointer address differs per copy/frame).
  So the 0x50 block is a transient pose descriptor; ownership (a persistent component/parent)
  is still unknown - that is what the skelptr probe looks for.
- `probe_components`: if the pointer target is not itself a skeleton block, the 0x1000 target
  window is scanned 8-byte aligned for a nested skeleton block at an inner offset (Tiger parent
  component holding a pose descriptor); `skel_ptr_off` + `inner_off` recorded and the component
  is read at ptr + inner_off. Status `skelptr=0x158+0x40:0(1)` (field [+inner]:layout).
- skeleton_scan test adds the nested-parent case. CTest 18/18; exe copied.

## Checkpoint — 2026-12-18 tiger_layout: third skeleton layout (D2 component with bone pointer)

- Astra answered a layout-history question: the published D2 skeleton constants (+0xB0 quat,
  +0xC0 pos, +0x140 count, +0x180 bones, stride 0x20) do not say whether the bone array is
  inline or pointed at by the +0x180 field; our 0x50 block (count +0x18, ptr +0x28, quat +0x30,
  pos +0x40; field order count -> pointer -> quat -> pos) is a separate pointer-backed pose
  descriptor, not a shifted copy of the D2 inline component.
- `tiger_layout.hpp` `detect` now recognises three shapes: 1 = inline component, 2 = D2-style
  component whose +0x180 field is a pointer to count x 32-byte records (layout 2, bone_ptr set),
  0 = instance / pose descriptor block. `read_components` already reads layout 2's bone pointer
  body. skeleton_scan test covers layout 2 joints. CTest 18/18; exe copied.
- `skelptr=` in the status shows the layout number of whatever the probe finds (0/1/2).

## Checkpoint — 2026-12-18 Tiger / Destiny-2 style skeleton component probe

Research: unknowncheats "Destiny 2 Reversal, Structs and Offsets" (June/July 2026) shows the
Destiny 2 (same Tiger engine) architecture: `PLAYERS` -> `+0x08` container array -> 32 slots
(stride 0x4C50 / 0x4F20), each slot holding u32 handles (`SKEL_HANDLE +0x4688`, `HEALTH_HANDLE`
+0x4620, `SOBJECT_HANDLE +0x84`, `TEAM_ID +0x0A24`, `NAME_CIPHER +0x09D4`) resolved through a
global `HANDLE_POOL` (resolve / walk_linear_chain); the skeleton component is an inline layout
(`root quat +0xB0`, `root pos +0xC0`, `u32 BONE_COUNT +0x140` valid 10..128, `BONES +0x180`
stride 0x20), HP component `SHIELD +0xB08`, `HEALTH +0xBA8`. Marathon's 32-slot array at
`0x34F047C8` is a smaller (0x370) position-cache record; its bone block found by the heap sweep
is layout 0 (int64 count +0x18, bone-array ptr +0x28, quat +0x30, pos +0x40).

Implemented (commit after 603b84b), all read-only, portable-tested:
- `include/baseline/games/tiger_layout.hpp`: recognises both skeleton layouts (`detect`: 1 =
  D2-style inline component, 0 = instance block), world bones / 14-joint helper for either.
- `player_array::State::raw` keeps a copy of the last 32 x 0x370 slot table.
- `skeleton_feed.hpp` component probe: on the first ticks (then every 60 ticks until found) follows
  pointer-like qwords in the occupied non-local array entries (skipping the known pos/key/eye
  fields), reads 0x1000 bytes at each target (batched, max 32) and accepts a skeleton block only
  when its root position is within 3 m of that entry's player position. Result in status:
  `skelptr=0x<field offset>:<layout>(<confirm>)`, `hpc=0x<offset>:<value>`.
  Also records a plaintext health/shield candidate: a half-integral float in 2..150 that all
  occupied non-local entries agree on at the same offset (`hpc=`).
- Once `skelptr` is found: every tick the component is read for all array players (header batch
  0x200 + body batch: inline `0x180+count*32` bytes or instance bone array `count*32`),
  validated with humanoid_rig/humanoid_pose_ok, joints shifted to the exact array root and used
  for the ESP entity (rig_bones = component count, bones from the component; heap-swept rigs no
  longer needed for those players). No pointer found -> behaviour unchanged (skeleton feed +
  synthetic array skeletons).
- The chunk sweep also recognises the D2-style inline layout directly (world pos float4 +0xC0)
  in case the components live in the actor heap window.
- Tests: skeleton_scan adds layout recognition (both), inline component in the heap sweep, and
  array-entry pointer field 0x150 -> inline component (probe, skelptr=0x150:1, bones from
  component, no duplicate with a nearby heap rig). CTest 18/18; exe copied.
- Live check pending: needs the user in a loaded world (social space); status `skelptr=`/`hpc=`
  will show whether a pointer field / health candidate exists in Marathon.

## Checkpoint — 2026-12-18 aim activation on the main-PC mouse (Mouse 1 default)

- User: aimbot should use the main-PC mouse for input - clicking Mouse 1 should fire the aimbot.
  `Keys::poll` now also exposes the physical press edges of all 256 VK codes (keys + mouse buttons
  VK 1..6, any focus) independently of the menu-hotkey gate; `tick_aim` uses down + edges, so
  Hold/Toggle/Always work with the game focused. Key capture (`poll_key_capture(edges)`) accepts
  mouse buttons for the aim key (VK_LBUTTON 0x01 shows as "Mouse 1"); settings hotkeys still take
  keyboard VK 0x08..0xFE only.
- Default aim activation key is Mouse 1 (VK_LBUTTON) with Hold (left-click = aim/fire). Aim presets
  now write `key_vk: true`; presets without the flag keep the old 0..3 mapping
  (Space/LShift/LAlt/V) - `LabConfig.key` default = 1, aim_test covers legacy + mouse codes.
- CTest 18/18; GojiWare.exe copied to GojiWare-LATEST. Live check pending: bind Local key to
  Mouse 1, hold left click over a target in game with MAKCU connected.

## Checkpoint — 2026-12-18 player-array fast path (positions without skeleton sweep)

User reported lag / not smooth and shared `Marathon_ESP_src.zip` ("matrix and player array need
update, no bone no hp no team, only decrypt coor for all player"). Verified live (PID 21520,
base 0x7FF72D360000) with `%TEMP%\opencode\uc_emu.py` and probes:
- `module+0x34F047C8` -> pointer to 32 slots x 0x370 B. Slot +0x310 float4 plain = the local
  player's slot only. Slot +0x100 float4 = position XOR-encrypted with a per-slot 64-bit key:
  both qwords XOR key -> x,y,z,w (w = 1.0). Key = stub at `module + *(u32*)(slot+0x124)`; the
  stub is obfuscated (short jumps over junk, trampolines into further stubs) - Unicorn evaluates
  it (RAX at ret); keys are static per RVA. Empty/stale slots decrypt to (0,0,0,1) (qword0 == key).
  Slot +0x120 = team/actor id (duplicated across stale copies). `module+0x369A9560` float4 local
  position. Slot +0x2D0 carries a plain "eye" copy for all slots (not used).
- New `include/baseline/games/player_array.hpp`: `read_slots()` reads local pos + the 32-slot
  block in ONE batched read (list pointer cached; re-resolved on failure), decrypts valid slots
  (origin/duplicate/local entries skipped), evaluates unknown key stubs via `KeyEval` (unicorn.dll
  loaded dynamically with LoadLibraryA, x86-64, read-only memory hook through the acquisition
  Backend, cached per RVA). `unicorn.dll` (from the zip, bin/x64/Release) is copied next to
  GojiWare.exe in GojiWare-LATEST and build\Release - it is a runtime DLL, not in Git. Without it
  the array path degrades gracefully (keys 0/N, skeleton feed unchanged).
- `skeleton_feed.hpp` `feed_step`: every tick (when the camera is ok) `player_array::read_slots`
  runs before the chunk sweep. Tracked skeleton rigs refreshed this tick that match an array
  player within 1.5 m take the EXACT array position (no pose-buffer smoothing/lag; joints shifted
  so bones stay glued to the box, label/kind Player). Array actors without a rig yet are
  published as Player entities (id 0x504C0000+slot) with a synthetic 14-joint mannequin (box +
  aim bones); a published tracked entity within 1 m of the array position suppresses the
  synthetic duplicate. Status adds `arr= keys= feedms= arrms=`.
- Live self-run: `feedms=7 arrms=0 tick_ms=18`, `keys=13/13` (all stubs evaluated, array read in
  <1 ms); at the time the lobby had no valid array players (all slots at origin) so `arr=0`
  (matches the python probe) - array>0 merge confirmed by the portable feed test.
- Tests: skeleton_scan adds player-array decrypt + feed merge (array-only synthetic entity,
  merged exact position, no duplicate after the rig chunk disappears). CTest 18/18.

## Checkpoint — 2026-12-18 UI audit: every control real (World radar, Diagnostics, Misc, Connection, Jitter)

- Visuals > **World** is now a live radar of the snapshot entities (camera eye + right/forward
  axes from the view-projection; Players accent, AI rose; range rings, FOV wedge, labels with
  metres; category counts). Loot / rarity / loot type / server list / marker legend mock removed;
  `radar_labels` / `radar_fov` added to `visuals::Settings` (defaults true, old presets decode).
- Diagnostics right card: no more kaiju sample frames; shows real state of the selected view
  (guided capture status/step, camera eye + FOV from the snapshot VP, last inspection result,
  replay frame/recording state), an "Open ... panel" button, live snapshot state/entities.
- Misc: "Input passthrough / virtual pointer" replaced by "MAKCU mouse test" (connect /
  disconnect, test +10+10, X/Y -20/+20 nudges, COM port, move/fail counters -
  `Runtime::makcu_nudge`) and "Aim output monitor" (source, controller status, this frame counts,
  target/bone/error, MAKCU moves/sent, per-frame |dx|+|dy| bar history of the last 60 frames).
- Connection right card "Session preview" replaced by "Live snapshot": state, entities (players /
  AI), snapshot age + sequence, skeleton feed counters (cam/ents/players/ai/tracked/torn/next/hot),
  status/adapter error, sources, acquisition state.
- ABCurves "Jitter" slider now works: additive deterministic pseudo-noise (+-2.5 counts at
  jitter = 1) on the shaped intent per 1 ms report in `aim_dispatch`.
- Menu search entries updated to the new controls. UI captures checked (world/players/ai/diag/
  misc/conn/aim) for overflow. Live self-run of the new exe (30 s, lobby with 3 players):
  `cam=1 ents=3 players=3 ai=0 tracked=3 torn=0 hot=1 tick_ms=8 tick_max_ms=133`.
  CTest 18/18; GojiWare.exe copied to GojiWare-LATEST.

## Checkpoint — 2026-12-18 jitter: same-chunk pose continuity, root smoothing, 1 cold attempt/tick

- `skeleton_feed.hpp` tracker: `Found` keeps the chunk the last accepted pose came from and a
  smoothed display root (`disp`). Published entity joints/box are shifted to `disp`, which moves
  `track_pos_smoothing` 0.6 of the way to each freshly matched copy root (copies are 0.3-1 m
  apart -> no 1 m box jumps when the read copy changes). If a track was refreshed this tick from
  another chunk's copy and the copy from its previous chunk also arrives, the previous chunk's
  pose is kept instead (no hopping between pose buffers of different age); the bone read of the
  other copy is skipped when the track's chunk copy is queued first.
- Feed tick: at most `cold_attempts_per_tick` = 1 cold-chunk read attempt per tick after the
  discovery tick (unread cold chunks carry over); hot-chunk cheap-failure retries are inserted
  right after the hot prefix so they still run before the cold attempt limit stops the tick.
  Ticks are now hot chunks (1-4 x ~6 ms) + one cold attempt instead of up to 8 chunk reads.
- `skeleton_scan` test adds the copy A/B case (dedupe, move to B with 0.6 smoothing, stay on B
  when A returns). CTest 18/18. Live tick_ms/tick_max_ms confirmation pending (user).

## Checkpoint — 2026-12-18 Players/AI categories + MAKCU live aim + custom key capture

- Snapshot `Entity` now carries `EntityKind kind` (Player / AI) and `rig_bones`. Feed rule
  (`skeleton_feed.hpp` `is_player_rig` / `rig_kind`): the 81-bone humanoid (the local player's
  own rig is 81 bones) = Player, the other rig kinds (85 / 85 / 96 / 103 - different extra-bone
  layout) = AI. Labels are `player` / `ai`; status adds `players= ai=`; the tracker only matches
  a candidate to a track of the same category. Rule lives in one helper - flip it if in-game
  observation disagrees.
- `draw_entities(..., const visuals::Settings* vis, ...)` now uses the Visuals > Players / AI
  category style per entity: enabled (category filter), box / corner / fill / thickness / custom
  color / name / distance (metres from camera eye recovered from VP) / health bar / skeleton /
  skeleton thickness / label size. Visuals > Players & AI tabs edit those styles and their right
  card is a live snapshot preview filtered to that category (no more artboard); the Snapshot tab
  stays the master look (changes there are copied into both categories); overlay + previews call
  the same painter. Removed the show-only shell icon / shell name / backpack / shield controls.
- MAKCU live aim: `tick_aim` sums the 1 ms controller ticks of a frame into ONE move (was up to
  50 serial moves/frame); MAKCU auto-connects as soon as live aim + aimbot are enabled (status on
  the Aim page Output card: connected / moves / failed, Connect / Disconnect / Test move buttons;
  rose warning when dry-run). Activation key is read from the global key poll, so live aim works
  while the game (not GojiWare) is focused; counts are clamped to the SDK range. Move counters
  `makcu_moves` / `makcu_move_fail`.
- Custom key capture: `LabConfig.key` and Settings hotkeys are Windows VK codes captured by
  clicking the key box and pressing any key (Esc cancels; settings hotkeys stay distinct;
  legacy 0..3 lab keys decode to Space / LShift / LAlt / V); full VK name table in
  `presets.hpp` (`vk_name`); `Runtime::poll_key_capture` feeds from `Keys::poll`.
- CTest 18/18, GojiWare.exe copied to GojiWare-LATEST. Live aim verification pending (user).

## Checkpoint — 2026-12-18 per-rig-kind joint tables + collapsed rigs accepted

User: not every skeleton loads and some are mixed up. Snap9 + live probes
(`rigs_snap9.pkl` 81/85/88/96/103 rigs, `rigs_live.pkl` 81/88/103):
- Rig formats differ by how many extra bones are inserted before index 26:
  85-bone rigs +2 (r_hand 76, l_foot 31, r_foot 30), 96-bone rigs +4 (r_hand 78,
  l_foot 33, r_foot 32); 81 / 88 / 103 keep the base table. Under the old base
  table 96-rig feet landed at 1.26-1.29 m (the "mixed up" skeletons). New
  `joint_bone_index_for(count)` in `skeleton_scan.hpp`, used by
  `compose_14_joints` and `humanoid_pose_ok`; docs/marathon-joints-14.txt
  rewritten with the tables and evidence.
- "2.2 m" rigs are collapsed/downed poses: torso joints on the ground
  (pelvis 0.13-0.21, chest 0.17-0.31, neck 0.13-0.54) with the head bone
  raised (1.48-1.67) and bone 3 at 2.23-2.30. `humanoid_rig` now accepts zmax
  1.4..2.45 and `humanoid_pose_ok` has a collapsed branch (also note ~6 of 16
  81-bone snap9 rigs were lying rigs that the old 0.40..1.15 pelvis bound
  rejected as torn -> "not every skeleton loads"). Box height 2.27 m for
  zmax > 1.9 (`entity_height`), 1.66 m otherwise.
- Tests: skeleton_scan covers the 85/96/103 tables, collapsed 85/88 2.2 m rigs
  in the feed, torn-pose rejection on the 96 layout. CTest 18/18, exe copied.
- Live confirmation pending (user): restart GojiWare from GojiWare-LATEST.

## Checkpoint — 2026-12-18 trails fixed: nearest-track matching

User: boxes "all over the place", lag, and ESP trails behind running players.
Debug: `ents=8 tracked=8 ... torn=685 sweep=510 ... tick_ms=61`, one sample
`world_ready: 0 | adapter: Null/invalid root pointer`, entity ids up to
0x534b45c4 (~196 tracks created in 19 s) and pairs like (-126.89,-10.36) and
(-126.18,-10.60) both tracked. Cause of the trails: the tracker matched a
candidate to a track only within 0.35 m; a running player (or the pose-buffer
copies up to ~1 m apart) moved past that key every tick, so a new track was
created each step while the old one lingered for expire_ticks (12) -> a trail
of stale boxes.
- `skeleton_feed.hpp`: greedy nearest-track assignment: all valid poses of a
  tick are paired with unclaimed tracks within `track_match_radius` 3.0 m by
  smallest distance (track keeps its id and moves to the new position); any
  leftover candidate within `track_copy_radius` 1.0 m of a track refreshed this
  tick is a pose-buffer copy and is dropped; anything else is a new track.
  Cold rotation 1 chunk per tick.
- `runtime.hpp`: when the adapter sample still misses the transient root after
  the 14 retries, the last good view-projection is reused for up to 250 ms so a
  single missed read no longer hides the ESP for that tick.
- Live self-run: ids 0x534b4502..06 stay stable across samples, only 15 tracks
  in 24 s, `tick_ms` 14-33 typical (one 129 ms), `tick_max_ms` 79-129 after
  startup. Test adds a running-actor / copy / far-rig case. CTest 18/18,
  exe in GojiWare-LATEST.
- Note on the user's research list: the pipeline already is a dedicated
  acquisition thread -> immutable Snapshot -> atomic mailbox swap -> render
  thread; the feed now issues one batched scatter for all bone arrays per tick
  and takes the camera eye from the same snapshot's view-projection. Unicorn is
  still not involved.

## Checkpoint — 2026-12-18 box anchored to rig root, batched bone reads

Video `2026-12-18 01-23-14.mp4` (214 f, 60 fps) with OpenCV: three boxes flip
between state A (605..667 = 62x52, 936..1080 = 144x253, 1577..1658 = 81x78) and
state B (590..659 = 69x56, 936..1087 = 150x264, 1608..1690 = 82x82) in blocks of
2-30 frames. Live probe of the copies: all 14 joints identical except r_hand
(bone 74): local z 1.22 in one copy vs 0.48 (or 0.0) in the other -> the hand
joint wobbles between the game's pose buffers and the 14-joint bbox grew/shrank
with it. Debug at the time: `ents=6 tracked=6 ... torn=1 tick_ms=53 tick_max_ms=217`.
- `make_entity` now sets feet = rig root (instance world pos) and head =
  root + 1.66 m; `draw_entities` boxes from head/feet again (no 14-joint bbox),
  so the box is stable; only the bone lines follow the animation.
- `feed_step`: bone-array reads of a tick are collected and issued in ONE
  batched `read_many`; the camera eye for the local-player filter is recovered
  from `snapshot.view_projection` (`camera_eye_from_vp`, verified in
  live_scene_test) so live mode no longer reads the camera chain per tick;
  cold rotation 2 chunks/tick; timeout backoff up to 12800 cycles (~5 min);
  pose bounds loosened for running knees/feet.
- Live self-run: `ents=4 tracked=4 tick_ms=29-63 tick_max_ms=61-80` (one 247 ms
  at startup), and with a full lobby (19 actors) tick_ms stayed 24-54.
CTest 18/18, GojiWare.exe in GojiWare-LATEST.

## Checkpoint — 2026-12-18 video analysis: torn bone arrays collapse the box

User video `2026-12-18 01-11-17.mp4` (251 frames, 60 fps, 1920x1080) analysed with
OpenCV: three ESP boxes at x 137..201 (h 56 px), 746..815 (h 22), 921..991 (h 88).
The left box alternates between an upright skeleton at x 137..201, y 367..423
and a tilted/shifted pose at x 174..239, y 377..429 (blocks of 3-15 frames:
A 0-2, B 3-6, A 7-12, B 13-27, A 28-36, B 37-45, ...); the other boxes shift
~7 px the same way. So the tracked entity really swaps between two different
poses (the copes in different heap chunks are not in sync and are rewritten
every frame). Live probes: copy A of a rig can be read mid-update: joints 6, 1,
2, 8, 7 (pelvis/head/hand/knees) zero -> world joints collapse to the rig root;
another torn read had pelvis z 1.5, head z 0; model-space copies of the local
rig (root ~ (0,0,-1.66)) were tracked as a far entity at the world origin.
- `skeleton_feed.hpp`: `humanoid_pose_ok` requires pelvis 0.45..1.15, chest
  0.70..1.45, neck 0.90..1.60, head 1.00..1.85 (and knees 0.10..0.90, feet
  -0.2..0.35 for <=88-bone rigs); torn arrays are rejected (`torn=` counter) and
  the entity keeps its last good pose. `is_model_space` skips roots near the
  origin (`model=` counter). Live self-run: `ents=2 tracked=2 local=150
  model=152 torn=0`, tick_ms 24-37 with a few 300-780 ms spikes from cold-chunk
  timeouts (below the 1500 ms stale window). CTest 18/18; exe in GojiWare-LATEST.
- Note: `Get-Process Marathon` sometimes did not list the game while the DMA
  probe still connected to PID 21520; the game was running all along.

## Checkpoint — 2026-12-18 entity tracker + local-player exclusion

Live probe with the game running (PID 21520, python NOCACHE reads): the game's
skeleton instances rotate through heap pool slots. In 12 ticks at 25 ms, chunk
14 held rigs on 9 ticks then went empty, chunk 15 was empty for 8 ticks then
held them, chunk 22 held a full copy on all 12, chunk 29 was empty on 8 of 12.
The earlier feed published "what the hot chunks held this tick", so when the
active copy rotated away ents fell to 0 for several seconds (live GojiWare run
observed ents 3 -> 0 -> 3 -> 0 with tick_max_ms 330-720 from cold chunks
timing out, world_ready 0 once with `adapter: Null/invalid root pointer`).
Changes in `skeleton_feed.hpp`:
- **Position tracker**: accepted rigs are stored in `tracked` (world root
  position + entity + last_seen tick). A rig found in any scanned chunk
  refreshes its entity and keeps its id (`0x534B4500 + slot`, stable for the
  aim lock); a tracked entity not seen for `expire_ticks` (12 ticks) is dropped.
  Every tick the snapshot gets all tracked entities still within the window, so
  entities persist when a chunk is momentarily empty or unreadable.
- **Local player excluded**: the camera point is read every tick again; a rig
  whose root is at the camera ground point (cam XY, z-1.5, within 0.5/0.6 m) is
  skipped (`local=` in the status, `is_local_rig`). The user's own skeleton is
  no longer drawn or aimed at.
- Status adds `tracked=` and `local=`. `skeleton_scan` test covers tracked id
  stability across a missing chunk, expiry, is_local_rig and the local skip.
CTest 18/18, exe copied to GojiWare-LATEST. Live confirmation pending (game was
closed at commit time). unicorn.dll is not used by GojiWare (only vmm.dll /
leechcore.dll); it belongs to the user's separate ref Universal tool.

## Checkpoint — 2026-12-18 choppiness: timeout backoff, stale window, stable box

User debug after the cycle change: `ents=3 sweep=420 next=0/5 hot=2 calls=420
ok=1917 fail=63 tick_ms=29 ... world_ready 1` — average tick healthy, 1 publish
per tick. Remaining chop: every parked bad chunk (skip was 48 cycles ~1.5 s)
is retried and times out for 0.2-0.5 s; two timeouts in one tick push the tick
over the default 500 ms "Hide stale after", so the ESP hides briefly (repeats
every 1-2 s). Changes:
- Cold-chunk timeouts back off exponentially (100..1600 cycles, reset on a
  successful read); at most one slow timeout per tick (remaining cold chunks
  carry over). Hot chunks unchanged (stay hot, retried next cycle).
- Default `stale_ms` 500 -> 1500 (Settings/reset_profile) so one slow read no
  longer hides the ESP.
- `draw_entities`: box is the bounding box of the projected 14 joints (left-foot
  joint no longer drives the box -> no jumping); a looser projection (|ndc|<=3,
  w>1e-4) lets bones near the screen edge clip at the clip rect instead of
  vanishing; head/feet fallback kept for non-skeleton entities.
- goji-debug.txt prints `tick_max_ms` (max tick in the 30-tick window).
Build OK, CTest 18/18, GojiWare.exe copied to GojiWare-LATEST. Live timing
confirmation pending (game was closed at commit time).

## Checkpoint — 2026-12-18 hot-chunk feed cycle: stable ~20-30 ticks/s live

User: ESP still choppy after the adaptive sweep. Live NOCACHE probe: working 1 MiB
chunk reads are ~6 ms, but the uncommitted chunks (0, 61..67, 70) time out for
0.18-0.48 s each. Debug before: `ents=3 sweep=310 next=4/8 hot=2 calls=660 ...`
(the cold rotation kept hitting the timing-out chunks -> ticks stalled; a slow
failed read on a hot chunk also parked it -> ents dropped to 0 for a couple of s).
Changes in `skeleton_feed.hpp`:
- Cycle = hot prefix + 2-3 cold chunks; publish as soon as every hot chunk of
  the cycle has been read (normally one tick -> entities refresh every tick).
  `cold_chunks_per_queue` 3, budget `max(chunks_per_tick=8, hot_end+2)`.
- Slow failed read (> 40 ms) on a cold chunk parks it for 48 cycles
  (`skip`); hot chunks are never parked on the first failure: they keep their
  score (unread hot chunks do not decay) and are retried later in the cycle
  (max 2, cheap misses only) or next cycle; only 3+ consecutive slow / 6+ fast
  failures park them.
- Camera chain checked every 4 ticks (or after a miss) instead of every tick.
- Adapter sample retried 14 x 6 ms on a transient root miss (was 6 x 8 ms);
  the adapter error stays in the status (`| adapter: ...`) and the debug file
  prints `world_ready`, `entities`, `sample_ms`, status `tick_ms=`.
- `skeleton_scan` test updated to the cycle model (publish on hot completion,
  carry-over cold chunks, failed hot chunk keeps score, skip/camera checks).
Live run (PID 21520, game up, 35 s, same exe as GojiWare-LATEST): ents=4 steady,
`hot` 1..3, `sweep == calls` (one publish per tick), tick_ms 23-50 (one 214 ms
spike from a slow failed cold read), fail ~2/s. CTest 18/18. `GojiWare.exe`
copied to `GojiWare-LATEST`.

## Checkpoint — 2026-12-18 adaptive skeleton sweep (fixes blinking / slow acquisition)

Bones drew live (screenshot: two player rigs + boxes), but sporadically, and the
acquisition graph looked frozen. Live debug: `ents=5 sweep=66 ... calls=600
ok=4139 fail=595 hits=713 .. camfail=0`. Full-window sweep (71 chunks x 1 MiB,
8 chunks/tick) took ~9 ticks (~2-3 s) and replaced the entity list with
whatever survived: 12.5% of chunk reads fail (uncommitted chunks: 0, 61..67, 70
in the live probe), so a failed chunk dropped its players for a whole sweep;
a live cached probe reads 1 MiB in ~6 ms and the rigs currently sit in only 8
chunks (3, 10, 17, 24, 25, 32, 39, 44).

`skeleton_feed.hpp` now:
- sweep 0 visits all 71 chunks; after that every sweep visits the chunks that
  recently produced rigs (`score` 3, decays by 1 per empty sweep -> still hot
  3 sweeps) plus `cold_chunks_per_sweep` (6) cold chunks round-robin, so a
  relocated rig is still picked up within a couple of sweeps;
- budget `chunks_per_tick` = 4 (successful reads); a failed hot-chunk read is
  retried twice later in the same sweep instead of dropping its players;
- status adds `hot=` and `next=` is `queue_pos/queue_size`; live status appends
  `tick_ms=` (whole tick) for checking acquisition timing in goji-debug.txt.
- `skeleton_scan` test extended (adaptive queue, hot/cold, retry, decay).
Build OK, CTest 18/18; `GojiWare.exe` copied to `GojiWare-LATEST`. Live timing
confirmation pending (user).

## Checkpoint — 2026-12-18 world_ready fix (profile array_count) + actor sweep works live

Live run with the new feed: `skelfeed cam=1 ents=35 sweep=76 next=48/71 calls=690
ok=4759 fail=685 hits=2165 camfail=0` — the actor sweep publishes ~35 skeletons —
but the Aim page read "World not ready (camera not read)" and nothing was drawn.
Live probe (PID 21520): the camera object `b` starts with qword `1`
(dwords +0x0 = 1, +0x4 = 0), and `profiles/marathon-camera-test.json` read
`world.array_count` from +0x0 = 1 with `array_data` +0x0 = 1 -> not a valid
span -> `ChainedRecordAdapter::sample` threw "Entity array unavailable" and
`world_ready` stayed false on every frame, so `draw_entities` returned early.
Profile fixed: `"array_count": "0x4"` (the zero upper dword) -> count 0,
view_projection published, world_ready true. The debug file now also prints
`world_ready:` and appends `| adapter: <error>` to the status when the adapter
sample fails. `GojiWare.exe` + profile copied to `GojiWare-LATEST`.
Clarify: the live ESP on the fuser/overlay is drawn from the **Visuals >
Snapshot** tab settings (Read skeleton, Box, Labels, Health bar); the
Players/AI tabs are the static artboard preview. The old `0.5.13` note about
the world chain "zeroed first dword" was stale for this build.
Live confirmation of the drawing itself pending (user).

## Checkpoint — 2026-12-18 multi-skeleton actor sweep + camera retry

Live run (MAKCU connected OK) `%TEMP%\goji-debug.txt`:
`skelfeed cam=0 g=(0,0,-1.5) found=0 ents=0 calls=891 ok=1496 fail=72 hits=891`.
Two independent causes of "no bones/boxes anywhere":
1. The feed only published the instance at the camera ground point, i.e. the
   local player's first-person rig. In snap9 that rig's 14 joints sit beside /
   under the camera (pelvis w=-0.04, head ndc y 1.33, knees w<0), so
   `project()`'s |ndc|<=1 clip rejects nearly every line: the local skeleton is
   invisible in first person. The other players' rigs are the other instances
   (snap9: 140 instances, 97 with 80+ bones in 0x1BAD38..-0x1BAD7E..).
2. `read_camera_point` was single-shot. The root slot is transient with
   NOCACHE reads (python probe retries up to 120x): cam=0 at the debug moment
   even though 891 earlier calls resolved and hit. Now retried 24 x 4 ms and the
   hop is accepted only when the view/projection block matches the known
   perspective signature (projection[0] 0.4..1.0, [5] 1.0..1.8, [10] ~ -1).
   The acquisition loop also re-samples a failed adapter frame 6 x 8 ms.
   Status adds `camfail=`.

`include/baseline/games/skeleton_feed.hpp` now sweeps the actor heap window
`0x1BAD3800000..0x1BAD7F00000` (71 x 1 MiB chunks) 8 chunks per acquisition
tick (`skeleton::FeedState`, `feed_step`). In each chunk every instance with
75..160 bones whose bone array has the validated 1.66 m rig signature (local z
0..1.66) is read immediately (struct + bone array), mapped to the 14 joints,
deduped by root position (0.35 m) and published when the sweep closes (about
9 ticks) as entities `0x534B4500 + slot` (unique ids for the live aim
controller). 85/88-bone rigs (~2.2 m, other joint heights) are skipped until
their mapping is derived; 10..59-bone instances (props) are ignored. The
snapshot carries the last completed sweep every tick and keeps it when the
camera read misses. Offline snap9 simulation: 20 distinct skeletons published,
~12 in view. Live aim (`live_scene.hpp`) now sees every one of them as a
target. `esp_window` uses the same `feed_step`.
Tests: `tests/skeleton_scan_test.cpp` rewritten for the sliced sweep, rig /
count filters, dedupe and camera skip; full MSVC Release build OK; CTest 18/18.
`GojiWare.exe` copied to `GojiWare-LATEST`. Live confirmation pending (user).

## Checkpoint — 2026-12-17 skeleton ESP fix, live aim, ABCurves history, Aim page

- Root cause of "skeleton entity present but nothing on the fuser display":
  `include/baseline/games/skeleton_scan.hpp` `parse_instance()` memcpy'd the
  three f32 world-position words (12 bytes at +0x40) straight into the double
  `Vec3`, so `world_pos.x` was garbage (~-4.6e10) and every joint projected
  off-screen. Now converted f32 -> double. New `tests/skeleton_scan_test.cpp`
  checks parse, world-quat rotation (81->14) and the feed scan through a fake
  `Backend`; registered as CTest `skeleton_scan`.
- Skeleton feed moved to `include/baseline/games/skeleton_feed.hpp`
  (`read_camera_point`, `publish_entity`, `scan_publish`, `feed`, `live_regions`,
  `camera_root_rva 0x36AE5358`; same `skelfeed cam=.. g=.. found=.. ents=..
  calls/ok/fail/hits` status text). `scan_publish` tries the chunk that held the
  instance last tick first (instances relocate inside the same pools). The
  acquisition loop sets `snapshot.captured = now` right after the scan so the ESP
  is not treated as stale by the default 500 ms window. `reset_profile` now
  defaults `settings.skeletons = true` (Snapshot tab "Read skeleton") and
  `draw_entities` already drew bones via `bone_parents`. `esp_window`
  (`apps/esp_gdi`) also runs the live skeleton feed and draws the 14-joint bones.
- New **Aim page** (page 2, rail icon between Virtual aim lab and Connection)
  exposing every controller option: enable aimbot, aim at live skeleton,
  activation, local key, target bone, cones, max distance, lock / visible /
  skip friendly / invert, half-lives, strength, speed X/Y, accel limit,
  counts/tick, stale ms, DPI, hip/ADS cm/360, vertical ratio, hip FOV, ABCurves
  sliders and a live status card (scene state, snapshot entities + derived FOV,
  live tick report, target, angular error) plus MAKCU status/test move. Pages
  now scroll with the mouse wheel (content clipped below the title, thin
  scrollbar, `page_scroll_max()` in pages.cpp). `tick_aim` runs once per frame
  in `main.cpp` for every page; the Virtual aim lab keeps the reticle preview.
- **Live aim** (`include/baseline/aim/live_scene.hpp`): `LabConfig.live_aim`
  (JSON `"live_aim"`, default false), Aim page "Aim at live skeleton" (also in
  the lab popup). `Runtime::tick_live_aim` steps the same pure
  `aim::Controller` on the snapshot's 14-joint skeleton entity at 1 ms logical
  ticks (max 50/frame) and dispatches the per-tick counts to MAKCU when
  connected (else `DryRunMouse`). `scene_from_snapshot` recovers camera-space
  coordinates from `snapshot.view_projection` (row0/row1 norms give p00/p11,
  hfov = 2 atan(1/p00), forward = row3.p) and maps Head/Chest/Pelvis/Neck/
  RightShoulder/LeftShoulder to joints 3/1/0/2/7/4. `tests/live_scene_test.cpp`
  checks project()/measure() agreement, bone mapping and tracking; CTest
  `live_scene`. Not yet verified against a live game process or MAKCU hardware.
- **ABCurves history**: the zero-filled 256-report history is gone. The active
  controller's raw per-tick reports (including zero ticks) fill a 256-entry
  ring (`aim::Simulation::recent/report_total/drain_reports`,
  `Runtime::abc_observe/abc_history`); `prepare()` is called only on a full
  window of 256 fresh real reports while no stream is active, raw counts pass
  through until then. Model lookup now checks `models\renderer_global_h80.bin`
  next to the executable (CMake copies it post-build; GojiWare-LATEST/models
  included), cwd `vendor/abcurves/...` and LocalAppData. `abc_dry` is connected
  lazily so `step_and_send` also works without MAKCU.
- **MAKCU**: Connection > Source details card has a COM port field
  (`Runtime::makcu_port`, empty = SDK auto-detect, placeholder lists ports from
  `makcu_find_devices`), a status line ("connected COMx" or the SDK error) and
  the plug/test-move tools. Test move reports "move sent (+10,+10) on COMx" or
  the move error. `MakcuMouse::port()` added. The first aim dispatch tries the
  auto-connect once (or the typed COM port) and then follows
  `abc_makcu.connected()`.
- Validation: full MSVC Release build OK (GojiWare.exe, esp_window, all test
  targets); CTest 18/18 (new skeleton_scan, live_scene; chained_adapter template
  RVA assertion updated to 0x36AE5358 for 249798). `--capture` PNGs checked for
  pages 1, 2, 3 and 8. Live DMA/Marathon/MAKCU hardware confirmation pending.

### User test steps (social space, live)
1. Use `GojiWare-LATEST` (now also contains `models\renderer_global_h80.bin`):
   `GojiWare.exe --live profiles\marathon-camera-test.json "<MemProcFS folder>"`.
2. Visuals > Snapshot tab: "Read skeleton" must be ON (fresh profiles default
   ON; a previously saved default settings preset can override it). With the
   menu hidden (Insert) or fullscreen (F11) the local 81->14 skeleton should be
   drawn on the fuser display around the crosshair. `%TEMP%\goji-debug.txt`
   bones should now sit near the camera ground point instead of -4.6e10.
3. Connection: MAKCU row shows status and `found: COMx` in the COM port field.
   Press the plug icon (uses the typed COM port or auto-detect); status must
   read "connected COMx". Press the crosshair (test move): the mouse should
   jump +10,+10; status shows "move sent (+10,+10) on COMx" or the move error.
4. Aim page: Enable aimbot ON, Aim at live skeleton ON, Activation Hold, Local
   key Space. Keep GojiWare focused and hold Space: "Live state" should read
   "tracking (virtual)", live tick report non-zero, and MAKCU output should
   move the mouse toward the selected bone. Only the instance at the camera
   ground point is published today (local player rig, first-person).
5. ABCurves: Aim page "ABCurves shaping" ON; "real reports seen: n / 256 window"
   fills from 1 ms ticks; shaped output engages after 256 fresh reports arrived
   while not aiming. Report the status text / goji-debug.txt if anything fails.

## Checkpoint — 2026-12-17 bone/skeleton hunt (249798, read-only live)

See `MARATHON-249798-NOTES.md` "Bone/skeleton hunt — 2026-12-17". Live camera
chain re-verified at the same PID/base (position `(-154.913, -68.933, 13.725)`,
lobby). The 249798 image has only `hkaSkeleton`/`hkaBone` Havok reflection
schemas (`0x330C06C0` / `0x330C38B0`); no plaintext bone names exist in the
image or snapshots (Tiger FNV-1 hashed names). A full live scan (14.9 GB
private writable, 11 GB readable) found no hkQsTransform (48-byte) arrays and
no plain lobby positions outside render pools. It did find six 89-record
64-byte affine 4x4 transform arrays in the 64 MB render pools: `0x1BD43EAC440`,
`0x1BD43FB2A40`, `0x1BD47EEA940`, `0x1BD47FCCC40`, `0x1BD4806D640`,
`0x1BD48149840` (four byte-identical, two different; stable for ~10 s; no
incoming pointers; absent in snap4). Follow-up walk test: camera moved ~11 m
with a jump yet the six arrays stayed byte-identical for 60 s, so they are
static transforms (reference/bind pose or props), not the live animated
player pose. Pool watch found no other 89-record array. `cam+0xDD8` points to
the string `first-person environment view` (RVA 0x39937310). Profile stays
`ready:false`; no bone offset is claimed. Handle pool: 104 descriptors
enumerated live (see notes for large-stride candidates). Ammo count anchor
verified (user HUD 229 -> 228 -> 220): dwords `0x1BBE321C028` /
`0x1BBE321C038` in a 213 MB region that also holds the player ground/camera
point copies. Added `profiles/marathon-camera-test.json` (camera-only live
test profile: chained adapter, zero-entity placeholder world, reads verified
camera matrices) and `scripts/marathon-249798-session.txt` (offset_scout
camera chain + ammo watch anchors, read-only, session-specific heap
addresses). Skeleton/bones still unfound. Final live pass: the 213 MB region
`0x1BBE0588000` is a rotating pool - the ammo block relocated repeatedly
(`0x1BBE321C028/38` -> `0x1BBE312B1E8/1F8` -> `0x1BBE313C1C4` area ->
`0x1BBE31A71E8/1F8`), same layout each time; a signature scan for ammo 219
(3,359 int hits, filtered by the 126.0/40.0 block fingerprint) left exactly
those 2 dwords. Camera-point copies also relocate in the region; the
`cam XY, z-1.5` ground rule was only valid for one spot. Anchor by value /
signature each pass, not by address. GojiWare live test profile run verified
(LIVE, PID 21520, snapshot sequence increasing, 0 entities). Next: entirely
offline (decode hkaSkeleton/hkaBone schema blobs, mine ammo-block hash words,
static xrefs) until offsets are found. A follow-up 26-sample
walk-diff of the four render pools (camera traversed the map over 56 s) found
no 4x4 affine array with changed records: the live animated pose is not plain
4x4 matrices in those pools. A full snapshot pair during movement (snap5/6,
user moved ~18 m on the z=6.9 floor) again showed only the six static 64-byte
affine arrays across readable memory. Caveat: the 4 MB bulk-read snapshots are
mostly zeros (snap5 ~321 MB non-zero of 10.9 GB; snap3 ~262 MB of 7.7 GB), so
page-granular salvaged snapshots (or live page-level scans) are required for
negative claims. Within readable data, changed pages are dominated by render
pools; a 48-byte quat-at-+16 particle pool `0x1bddb870000` is transient
(vanishes when idle). Next: page-granular salvaged snapshot pair during
movement, or follow `cam+0xE08/0xE50/0xE58` tables to the local player entity.

## 249798 anchors, dead ends and lessons

Read `MARATHON-249798-NOTES.md` first for the full session record. Key points:
camera chain root `0x36AE5358` (hops `0x10,0x8`, view `+0x10`, proj `+0x50`,
pos `+0xBE0`); `HANDLE_POOL` global `0x3659B6B0` and the `vpxor` decrypt stub at
`0x2FF3F630` (encrypted block `[0x34600F28]+rcx+0x110`, key id at `+0x24`;
second variant `+0xB00` at `0x31B6D04D`) are the current-build anchors. Plain
`vec3` positions/names exist only in render pools / Steam tables; ref values and
March 2026 offsets are stale. MemProcFS large reads fail on partial pages —
use 4 KB page reads. Next: enumerate the handle pool / identify `0x34600F28`.

## Latest checkpoint — live 249798 build change and camera RVA re-derivation

- On the user's DMA PC the running game is build `249798.26.12.10.2300.gol_retail.rc`
  (Dec 10), not 249529: live `.text` differs from the captured PE and the old
  camera global `0x36AE5348` reads zero. The 249529 PE is stale.
- Added read-only `offset_scout dumpmodule <out-file>` (flat module image,
  RVA == file offset) and rebuilt `offset_scout.exe` 0.5.14 locally (MSVC 19.44
  needed `/O1` for `offset_scout` due to an `/O2` compiler ICE in `scout.hpp`).
- Live dump analysis: format string at `0x32F02540`, camera diagnostic block at
  `0x3057653d`, matrix copy at `0x2F775ACE` (offsets `+0x10/+0x50/+0x90/+0xBE0`
  unchanged), new owner global `0x36AE5358` (load at `0x3057612d`).
- Python MemProcFS chain `0x36AE5358 -> +0x10 -> +0x8 -> +0x10/+0x50/+0xBE0`
  returned a valid view/projection pair and position in the social space.
  The root slot is transient (NOCACHE reads alternate zero/heap pointers);
  retry when null.
- `profiles/marathon.template.json` now records 249798 / `0x36AE5358`, still
  `ready:false`. Entity source, position offset, health, names and bones remain
  undiscovered.
- Started entity discovery with 12 players present in the social space
  (python scans for count+pointer arrays in `.data` and camera-position float
  triples in private memory); no actor collection confirmed yet. The
  `discover --skip-camera --skip-position` CLI path crashed with 0xC0000005 and
  has not been diagnosed.
- Next: find the world/actor collection root in 249798, confirm actor layout
  and position offset, then verify camera screen alignment and fill the profile.
- Entity discovery attempts so far (all read-only, none conclusive): social-space
  player count tracked 12 -> 11 -> 8 (including the user); `.data` scans for
  count+pointer arrays and heap pointer arrays only produced generic pool objects;
  the user's display name appears only in Steamworks persona tables; two memory
  snapshots around a walk (7.6 GB) show camera-position copies in the 64 MB
  render scratch pool (0x1bd42f40000) and nearby-position records, but no
  persistent actor object with a plain f32/f64 position was identified. The
  camera owner slot 0x36AE5358 sometimes reads zero/transient with NOCACHE reads;
  cached reads give valid cameras.
- Further entity probes (2026-12-16): stationary-camera snapshot diff while other
  lobby players moved showed only render-pool copies (particle/instance records
  at stride 0x30 in 0x1bddd47... and transform copies in 0x1bd42f40000). Note
  MemProcFS fails whole large reads if one page is invalid; 4 KB page-level
  batched reads salvage more memory (3.5 GB vs 2.9 GB per pass) and revealed
  small 4 MB heap regions (e.g. 0x964f600000) holding spatial/record pools with
  actor-like position groups but no pointer to a persistent entity yet.
  `.rdata` has useful string names (LocalUser: entity: %s, player_object,
  player_identifier, anchor-entity-index, entity_slots_allocated) but hot code is
  VMProtect-virtualized so direct xrefs are hard. Player names resolve via Steam
  only for PC players.

## Latest checkpoint — GojiWare 0.5.14 integrated GojiWare-UI shell

- Replaced the desktop front end with the supplied GojiWare-UI design, compiled
  against the already-pinned `vendor/imgui` (byte-identical). UI sources live in
  `apps/desktop/ui/{menu,widgets,visuals,pages,status}.cpp` with
  `host.hpp`/`ui.hpp`/`icons.hpp`; `apps/desktop/runtime.hpp` owns acquisition
  worker, presets, diagnostics workspace, camera/guided panels and ESP painter.
- Every page is wired to the existing state: Visuals tabs (Players/AI/World/
  Snapshot), Virtual aim lab (controller, simulation, calibration, report,
  presets), Connection, Settings (monitors, presets, feature/aim presets,
  hotkeys), Performance (real frame/acquisition/present/DX draw graphs),
  Diagnostics (inspection, recording/replay, guided/camera panels) and Misc
  (virtual passthrough report/pointer preview). Unchanged 1060×666 layout;
  extra settings exposed through header tool popups.
- Assets copied to `assets/` (Inter/Exo2 fonts, kaiju, goji.ico) with OFL
  notices; CMake links `windowscodecs` and copies `assets/` post-build;
  packaging includes `assets/` plus Inter/Exo2 license texts. Version 0.5.14.
- CLI: `--preview [profile.json]`, `--demo [profile.json]`, `--live profile
  runtime-folder`, `--inspect PROCESS MODULE runtime-folder`, `--capture out.png
  [page] [pink] [tab]`. Insert/F11/F8 hotkeys; fullscreen overlay draws ESP on
  the background layer behind the centered menu.
- Validation: desktop UI sources + `main.cpp` compile with Zig clang
  `-Wall -Wextra -Wpedantic`, link to `GojiWare.exe`, and `--capture` produces
  PNGs for pages 0–6 plus Snapshot tab and pink theme. Portable tests 14/14.
  Windows DX11 runtime, DPI and live MemProcFS/Marathon remain unverified here.

## Checkpoint — GojiWare 0.5.13 discovery workflow helpers

Tier 1 discovery helpers requested before the first DMA session:

- `offset_scout.exe verify <runtime> <process> <module> <profile>` resolves a
  chained profile's camera and world chains with adapter semantics, checks
  view matrix rigidity, entity count/array plausibility, first actor position
  and optional health, and exits non-zero on failure.
- `chain` fixed to follow `chained-records-v1` adapter semantics (root pointer
  read, then pointer read at `object + hop` per hop, field added once). `chain`
  with `-` stays direct (no dereference).
- New `watch <addr> <hops|-> [field] [type] [count] [interval_ms]` and
  `strings <addr> <size> [min_len]` commands; `find_strings` portable helper
  with tests.
- Session scripts gain `prompt <text>` (prints text and waits Enter).
- `discover` gains `--timed SEC` automatic countdown captures, `--confirm`
  stage pauses, and `--write-profile file` which emits a `ready:false` draft
  profile merging camera/entity/position findings (root-object candidates only).
- Version 0.5.13. Portable tests pass (13/13 plus extended scout tests);
  `offset_scout` compiles cleanly with Zig clang against pinned headers. No
  live MemProcFS runtime here; `verify`/`watch`/`strings`/timed capture and the
  chain-semantics change still need first live confirmation.

## Checkpoint — GojiWare 0.5.12 discovered wizard automation

Added an automated, prompt-driven discovery wizard so a live session needs far
fewer manual commands:

- `offset_scout.exe discover <runtime> <process> <module> [--profile file]`
  runs camera (optional `--camera-rva/--hops/--view/--proj`), entity source and
  position stages in one MemProcFS session.
- Camera stage prompts for a still sample and an in-place rotation sample and
  reports view/projection deltas, view-matrix validity and origin shift.
- Entity stage asks for a visible-actor count (or `--count N`), scans `.data`
  for that count near heap pointer slots, validates pointer arrays (stride 8
  then 16, >=75% valid heap/private pointers) and reports static/root-object
  candidates in a JSON report.
- Position stage prompts for still A, still B (~2 s), walk and strafe captures,
  scans the top 4 actors for f32/f64 vec3 fields that are stable while idle and
  change when moving/strafing, and ranks offsets by cross-actor agreement.
- Report: `scout-out/discover-report.json`; `--save-bins` keeps raw captures
  for offline `diff`; `--skip-camera|--skip-entities|--skip-position` and
  `--actor-size`, `--root-limit`, `--out` tune it.
- Pure helpers live in `include/baseline/diagnostics/discover.hpp` with portable
  tests in `tests/discover_test.cpp` (`offset_discover` CTest). Still strictly
  read-only. Version bumped to 0.5.12. No live MemProcFS runtime here.

## Checkpoint — GojiWare 0.5.11 Offset Scout sessions and chain helpers

Extended the read-only discovery CLI for faster live work:

- `offset_scout.exe session <runtime> <process> <module> [script-file]` opens
  MemProcFS once and executes commands line by line (stdin or script); errors
  do not abort the rest of the script.
- New `regions [all|heap|private|image|stack]` command uses
  `VMMDLL_Map_GetVadU` through `MemProcDriver::regions()`.
- New `findptr <range> <target> [max_delta] [max_hits]` searches for pointers in
  `target ± delta` and prints slot, value and delta; `heaps` and `private` are
  now valid ranges for `scan`/`ptrscan`/`findptr` (merged VAD spans).
- Scan/pointer commands use the MemProcFS read cache; `chain`/`dump` keep
  `VMMDLL_FLAG_NOCACHE` fresh reads. `dump` also annotates `f64` candidates.
- Still read-only; no target writes, injection or input. Portable tests pass,
  `offset_scout` compiles with Zig clang against pinned headers; no live
  MemProcFS runtime exists in this workspace.

## Checkpoint — GojiWare 0.5.10 Offset Scout

Added a read-only offset discovery CLI, `offset_scout.exe`, built with the
Windows MemProcFS target:

- `include/baseline/diagnostics/scout.hpp`: portable helpers for value and
  pointer scanning, change detection, PE section parsing and number parsing.
- `include/baseline/platform/memprocfs.hpp`: `MemProcDriver` now also lazily
  exposes `read_memory()` over `VMMDLL_MemReadEx` (read-only, NOCACHE); the
  existing scatter pipeline is unchanged.
- `apps/offset_scout/main.cpp`: commands `info`, `chain`, `dump` (with `--save`),
  `scan`, `ptrscan` and offline `diff`.
- `docs/OFFSET-SCOUT.md`: full stage-by-stage offset discovery walkthrough
  (camera verification, entity source, per-actor position, profile fill/test).
- `tests/scout_test.cpp`: portable behavioural tests for parsing, scans, change
  detection and PE parsing; added to CTest as `offset_scout`.
- Packaging includes `offset_scout.exe`; version bumped to 0.5.10. Marathon
  entity offsets remain unvalidated; the camera chain stays suspected.

Next session / setup notes: the user communicates from a PC separate from the
DMA/MemProcFS host and re-uploads this checkout to GitHub to continue from
another device. No MemProcFS runtime, DMA device or game process exists in this
workspace, so `offset_scout` live commands are still unexercised. On the next
device: confirm the user's MemProcFS runtime folder and DMA/game connectivity,
get `offset_scout.exe` (Windows CI package or `-DBASELINE_WITH_MEMPROCFS=ON`
build), then follow `docs/OFFSET-SCOUT.md` starting with `info`, camera `chain`
checks and the Camera alignment diagnostic. Do not record any offset until the
corresponding live evidence exists, and keep `profiles/marathon.template.json`
at `ready:false` until then.

## Checkpoint — GojiWare 0.5.9 refined Godzilla GUI

Refined the desktop shell to follow the reference `ImguiMenu` layout while
keeping GojiWare's Godzilla signatures (Atomic blue / Evolved pink):

- New palette and widgets in `include/baseline/ui/goji_theme.hpp`: dark blue-gray
  surfaces (window 25,25,32; bar 17,17,22; card 20,20,27; border 28,29,38),
  16px window / 8px card rounding, pill toggles with animated accent tint,
  accent-filled sliders with value readouts, rounded cards and accent headings.
- `apps/desktop/main.cpp` shell: centered, draggable 985x620 rounded window with
  65px vector-icon section rail, top bar (brand, section search, quick preset
  selector, mode pill) and a bottom-left theme popover (Evolved pink, VSync,
  interface font, hide/close). Icons are drawn with ImDrawList primitives, so no
  third-party icon font or image asset was copied from the reference.
- New `--preview` launcher (and `RUN-PREVIEW.cmd`) opens the menu on the
  synthetic fixture profile marked `PREVIEW`; `--preview` also accepts an
  optional profile path. No live game reads, offsets or input were added.
- Validation: `apps/desktop/main.cpp` compiles cleanly with Zig clang
  (`-Wall -Wextra -Wpedantic`); portable behavioural tests were rerun after the
  change. Windows MSVC/CMake, DX11 rendering and hardware remain unverified here.
  See VALIDATION.md and WORKLOG.md.

## Latest checkpoint — GojiWare 0.5.6 camera alignment

User source count=3 and source A/B/output matrices matched at separate times;
see MARATHON-CAMERA-NOTES.md and issue #3. Do not repeat those manual samples.
New CAMERA-ALIGNMENT.md is the exact next Windows test. The new panel owns a
separate InspectionChannel serviced on the acquisition worker, re-resolves the
candidate chain and reads view/projection in one 128-byte final range. This is
not atomic. It draws only pinned diagnostic points, with explicit row-vector,
-Z perspective convention and 250 ms stale suppression. Read errors clear pins.
No live entities, physical input or game writes were added. No user computer or
browser was opened. Source defaults remain suspected; do not declare active
camera or screen alignment validated until the user test supplies evidence.

## Latest checkpoint — camera variants, 2026-12-14

Publication authorization: automatic approval review initially blocked the new
dump-derived notes because DMA-Base is public. The user then explicitly approved:
"Publish the technical notes to the public repository". Publication of this
technical update is authorized; the supplied binary itself is not included.

Read MARATHON-CAMERA-NOTES.md first. Fresh view samples support a view transform;
projection requests 10/11 repeatably respond to applied 95/105 settings. Request 8
was still 105 (Apply was missed); initial view B duplicated A. Do not repeat those
mistakes or ask for the same FoV tests again.

Offline code now shows two projection variants, explicit per-axis angle margin
doubling, and a source-record collection at owner+0x499D10/count+0x499D18. The
expanded-to-output selection remains unresolved. The next manual step is the
single source-count read in the camera note, then assess before sampling matrices.
No executable/game adapter changed. Existing 0.5.5 is sufficient. Repository was
observed public through GitHub metadata; do not rely on old private labels.
No user computer/browser was opened. Binary retained outside Git.

# Current checkpoint — GojiWare 0.5

User requested virtual aiming, a screenshot-inspired sidebar/card UI, GojiWare
branding and MonsterVerse-inspired colors. Do not open/control their computer.
Windows executable is now GojiWare.exe (CMake target remains dma_base). Existing
LocalAppData/DMA-Base profiles remain compatible. Repository name is unchanged.

New aim/controller.hpp, simulation.hpp and presets.hpp supply only virtual
targeting; ui/aim_panel.hpp renders synthetic scene, controls and reports.
ui/goji_theme.hpp supplies palette and widgets. Main desktop uses six sidebar
pages. Real mouse/MAKCU and live snapshot integration are intentionally absent.
ABCurves remains separate. Read VIRTUAL-AIM.md before extending this module.

The first 0.5 code commit passed Windows/Ubuntu CI run 49395100332.
The expanded feature commit 12ab4a530c01e5f91484e66f4d0407c24dcc5418 passed
Windows/Ubuntu run 49396836146: 8/8 tests each (9/9 local with fake MAKCU contract).
See issue #5 for user visual acceptance; FEATURES.md maps every requested feature.
Read FEATURES.md: normalized synthetic Players/AI/World models and controls,
mock server list/radar/loot, six bones + closest, X/Y speed/smoothing, and virtual
relay were added after the first 0.5 commit. New feature scenes are separate from
acquisition/replay. Real visibility/device passthrough remains unavailable.
No Windows visual or hardware test has occurred in this cloud workspace.

Prior checkpoint follows for provenance.

# Agent handoff — DMA Base 0.4

Repository: https://github.com/ollie7671/DMA-Base .
User wanted a clean reusable baseline, MAKCU/ESP and ABCurves components,
CyNickal-inspired UI/config improvements, Windows binaries and GitHub tracking.
Preserve the older DMA-Baseline and historical ASA project separately.

## Current implementation

Read README for module layout. `apps/desktop/main.cpp` is the new DX11/ImGui
entry point. Its acquisition worker uses `Backend`, `FlatRecordAdapter`, and
`Mailbox`; the render thread only reads completed snapshots. Demo defaults to
three synthetic entities. Live mode is optional at build time and needs a valid
profile/runtime. Connect/disconnect creates/destroys the acquisition backend.

The desktop owns named settings via `ui/settings.hpp`, validated before applying.
The config directory is LocalAppData/DMA-Base. `ui/dx11_host.hpp` owns checked
DX11 resources and Win32 monitor placement. Controls include font size, colors,
three local hotkeys, main-window VSync and an unsynchronized frame cap.
ImGui docking/viewports are enabled. `Copy report` exports acquisition totals
plus observed frame/snapshot timing; counters are cumulative per backend.

Existing MAKCU wrapper and pinned ABCurves integration were retained. They do
not supply target selection, bone transforms, physical history or an aim loop.
`docs/reviews/CYNICKAL.md` records exactly what was reviewed and why.

## Verification and limits

See VALIDATION.md. Six native Linux tests passed, and x64 Windows targets
cross-compiled with LLVM MinGW, including the live MemProcFS adapter. Windows MSVC compilation and five native CI tests also passed in run 49384549279.
Desktop graphics, DLL compatibility, actual DMA and MAKCU are untested.
Do not turn a successful compile or synthetic timing into a hardware claim.
No current ASA/dumpspace offset comparison was performed in this baseline turn.
The historical values remain reference data, not a runnable UE5 adapter.

## Continue

1. Inspect repository HEAD and GitHub issues #1 (Windows visual), #2 (hardware),
   #3 (game adapter/scheduling); preserve user changes.
2. Run/inspect Windows workflow if available. Fix actual compiler failures before
   treating CI as passed; don't rerun tests just to fill time.
3. Ask for user Copy Report plus display/DPI observations from the Windows demo.
4. For live work, obtain exact installed SDK/runtime versions and current dump.
   Match the target's layout before writing an adapter.
5. Record changes, commands, result limits and remaining work in WORKLOG and the
   matching GitHub issue. Update this handoff after each substantive change.

The source import commit is 5f6cb9190f28ff5328f43af9d80d7532fba51a40. It records
the original local snapshot ID; the uploaded Git tree was verified identical.
Local main was synchronized to the exact GitHub commit objects, with older
local history preserved on local-checkpoint-0.3. A fresh agent should use GitHub
main and the handoff/issues, not rely on temporary workspace paths.

## 0.4 continuation checkpoint

New implementation: diagnostics/inspection.hpp (typed read/chain + session
channel), files.hpp (bounded atomic JSON/candidate journal), recording.hpp
(bounded snapshots + deterministic replay), ui/diagnostics_panel.hpp (controls).
Desktop supports --inspect process module runtime-folder without a game adapter.
It requests diagnostic reads on the acquisition worker and labels replay data.

Start next work with docs/DIAGNOSTICS.md. No Marathon addresses or adapter were
introduced. Automatic reattachment, a full memory replay backend and independent
production camera/detail scheduling remain future work. Candidate validation
status is user-entered evidence, never inferred from one successful read.

0.4 Windows/Ubuntu CI run 49390081416 passed (six tests each); local testing also
included the seventh MAKCU fake-API contract test. See issue #4 for new diagnostic
visual/hardware acceptance checks. The corrected source commit is
829de9cbca66345c958b10e7f270a48e5507eb44. No graphic/device test is implied by CI.

## 0.5.1 initialization diagnostics

User confirmed standalone MemProcFS can enumerate Marathon but GojiWare fails
before PID lookup, even when launched from the runtime directory. Added
-memmap auto to match the successful standalone command and enabled SDK
console/file logging. Each attempt writes unique startup-*.txt and memprocfs-*.log
under %TEMP%/GojiWare. Wrapper logs requested/loaded DLL paths and startup stage.
This is a diagnostic fix, not a confirmed hardware resolution. No offsets changed.

## 0.5.2 API argument correction

The user's console showed only an ImGui default-font heuristic warning. Inspection
of upstream VmmDllCore_InitializeConfig shows parsing starts at argv[0] and unknown
arguments return FALSE. Our wrapper prepended baseline/GojiWare, causing rejection
before -printf/device options. Removed this executable-name argument and put
-printf/-v first. Retained memmap auto and per-attempt logs. Explicitly selected
ImGui's bundled vector font to remove the separate initialization warning.
Source: https://github.com/ufrisk/MemProcFS/blob/master/vmm/vmmdll_core.c
Hardware confirmation is still required; the font issue is separate from DMA.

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

## Latest checkpoint — GojiWare 0.5.8 generic chained adapter

Added `chained-records-v1` profile parsing and `ChainedRecordAdapter` (new
`games/chained.hpp`), a shared convention-checked camera module
(`core/camera.hpp`), adapter factory (`games/adapter.hpp`) and a
`profiles/marathon.template.json` carrying only the suspected 249529 camera
chain. Chained profiles support camera/world pointer chains, separate
view/projection matrices with row-vector to snapshot conversion, pointer-array
or inline entity storage, optional component-pointer indirection for position and
health, and bounded scan/publish limits. Desktop, demo, probe and GDI apps use the
factory.

Live Marathon entity discovery is still unvalidated: entity fields are null,
`ready` is false, and no health/name/bone/aim integration is claimed. Next is to
validate the camera alignment flow and use Memory inspection to identify a
world/level/actor source and per-actor offsets, then fill the template.

Portable tests were run on this Windows host with a temporary Zig/clang
toolchain (no MSVC/CMake installed): all 12 native test executables (including
new `chained_adapter`, plus the three ABCurves targets), `baseline_demo` and
`abcurves_demo` passed. Desktop/esp sources compiled as objects. Windows
MSVC/CI, DX11 visuals and hardware remain unverified here. See VALIDATION.md and
WORKLOG.md.

## 0.5.7 guided capture — 2026-12-16

Added synthetic-only guided capture with editable 37-second protocol, actual
sample timing, prompt presentation events, explicit unobserved-action labels,
per-step summaries, interruption notes and bounded JSON reports. UI exposes only
fixed fixture position/health probes. Acquisition services it only with its
owned FixtureDriver; live/replay sessions cannot start it. No MAKCU output,
keylogging, game offset discovery or updated game offsets were added.

Read GUIDED-CAPTURE.md. New diagnostics/guided_capture.hpp owns the bounded report
and thread-safe scheduler; ui/guided_panel.hpp owns prompts and autosave. Memory
reads stay on the acquisition worker. Reports survive graceful stop/disconnect/
minimize/exit; forced termination is not crash recovery. An unsaved report blocks
starting another run. Prompt events record UI drawing, not observed actions.

Native CTest: 12/12 passed, including new boundaries, mismatch validation,
read-failure summaries, caps, stop/restart and JSON roundtrip tests. Windows x64
cross-build checked; desktop runtime has not been exercised here. Dedicated
package is built with BASELINE_WITH_MEMPROCFS=OFF and --guided-demo packaging.
The user's recent game update invalidates assumptions about historical offsets;
no new build or offset validation is claimed. No user computer/browser opened.

Next: user acceptance of the demo banner, resize behavior, report save path and
post-run note. Keep further capture work on owned fixtures or application telemetry.

## 2026-12-20 direct skeleton chain (colleague readbone.md chain, pending live lobby check)

- Implemented the direct per-player chain (no heap sweep while healthy):
  `PlayerArray slot +0x90 handle -> SObject (self @+0x0C, skeleton handle @+0x4C,
  quat @+0xC0) -> skeleton descriptor 964/963 raw +0x08 backPtr -> component
  (counts +0x220 / +0x250, 26/30/40 x 0x20 local bone records at +0x260) ->
  qrot(SObject quat, local) + array root -> 14 joints`. New file
  `include/baseline/games/direct_skeleton.hpp`, wired into
  `skeleton_feed.hpp::feed_step` (skips sweep/hunt when it yields entities;
  reuses last-good skeleton per slot+SObject handle on a failed tick; descriptor
  cache 1 s batched). Offsets/tables: docs/MARATHON-OFFSETS.md section 4b.
- Verified live 2026-12-20 morning (PID 7128) with scripts: slot 8 40-bone
  component 0x280d062b7f0, world head = root.z + 1.66, 30-bone via desc 963,
  26-bone = local player's slot 30. Joint tables derived from standing idle
  samples for 26/30/40 local rigs.
- Build + ctest 18/18 (new test_direct_chain) pass; GojiWare.exe copied to
  GojiWare-LATEST.
- NOT yet observed live in the C++ feed with actors: after the build the lobby
  actors were stale (non-local slots decrypt to (0,0,0,1), pose handles
  0xFFFFFFFF) and then Marathon exited. Next: launch GojiWare in a populated
  lobby and check `%TEMP%\goji-debug.txt` status for `dir=ok/fail dirents=N`
  and `entities` with `rig=26/30/40`; verify the skeleton drawing visually.
- Also in the tree: memprocfs.hpp `GOJI_CACHE` (MemProcFS read cache on, no
  NOCACHE; GOJI_CACHE_TICKS / GOJI_CACHE_TICK_MS).

## 2026-12-20 (later) ESP motion smoothness fix (pending live check)

- Direct chain live-verified in the GojiWare feed: `arr=11 dir=11/0 dirents=11
  drej=0`, entities rig=26/30/40 14 joints, cam=1 world_ready=1.
- Freeze while moving the mouse was the whole-VP debounce: it required 8
  *identical* candidate VPs, which never happens while the camera turns, so the
  old view stayed until the mouse stopped. New `baseline/core/vp_stabilize.hpp`
  (VpStabilizer) adopts the projection-normalised view rows every tick and only
  debounces the focal scale (two alternating camera objects).
- Retry sleep_for(6ms) -> yield() (Windows sleeps ~15.6 ms for 6 ms) and
  acquisition pacing 16 ms -> 3 ms yield target; probe_components/sweep skipped
  while direct chain healthy. Expected tick ~3-4 ms (~200-300 Hz feed).
- ctest 18/18 (VpStabilizer test added to chained_adapter_test.cpp); exe copied
  to GojiWare-LATEST. Verify live: tick_ms in goji-debug should be ~3-5 and
  boxes/bones must follow the camera during mouse motion.
- Health/shield/name offsets from the colleague (+0x7688/+0x77C0 handles,
  +0x1058/+0xF78/+0xDC8, name +0x253A) documented in docs/MARATHON-OFFSETS.md 4d
  and probeable with `python scripts/marathon_offsets.py direct` - not yet wired
  into the overlay. Items/containers/NPCs still to probe.

## 2026-12-20 (trace follow-up) dynamic FOV fixed in VpStabilizer

- Trace finding: while the player moves the game animates FOV (fx 0.79117 ->
  0.60600 -> 0.79117 over ~1 s) on the world camera; the alternating secondary
  camera tracks it at +4.5%/5.7% focal. The old stabilizer only adopted an
  identical focal repeated 8 ticks, so the held focal froze at 0.79117 during
  the whole animation (ESP scale off the models, jump back when FOV settled).
- VpStabilizer now follows focal drift within 2.5% every tick (fast FOV
  animation) and still ignores the secondary camera unless its focal persists
  8 ticks. Offline trace replay confirms the output focal tracks the world
  camera; ctest 18/18; exe copied to GojiWare-LATEST.
- Also in the tree since last checkpoint: MAKCU hardware buttons merged into
  aim activation (mouse-button keys now fire from the MAKCU mouse);
  GOJI_TRACE auto-on via %TEMP%\\goji-trace.on (currently present for
  verification; delete it to stop tracing).
