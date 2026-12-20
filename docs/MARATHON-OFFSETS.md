# Marathon 249798 - self-contained offsets, pointers and update recovery

Verified live on build `249798.26.12.10.2300.gol_retail.rc`, game PID 31080,
module image base `0x7FF704430000` (image size `0x3ACEF000`), **with ref closed**,
read through our own MemProcFS (FPGA) python. Every RVA below is module-relative
(ASLR moves the base per launch); every value is a live value from that session.
GojiWare needs no ref process, no ref payload and no ref HTTP API - the offsets in
this file are the whole live input.

Tool: `scripts/marathon_offsets.py` (read-only, MemProcFS python, ref-free):

```
python scripts/marathon_offsets.py check        # validate every anchor below
python scripts/marathon_offsets.py edges        # pose_handle -> pose entity -> skeleton handle
python scripts/marathon_offsets.py sig           # re-derive anchor RVAs from game .text signatures
python scripts/marathon_offsets.py scan-window [LO HI]   # locate the pose-descriptor heap window
python scripts/marathon_offsets.py direct        # verify the direct chain (+ health/shield/name leads)
python scripts/marathon_offsets.py recover       # game-update recovery: re-derive every direct-chain
                                                 # constant from a live pose handle by pattern and print
                                                 # the C++ lines to paste (desc rows/ids/strides, self/
                                                 # skeleton/quat offsets, count/bone offsets, anchor RVAs)
```

After a game update: `sig` (anchor RVAs) -> paste into the constants -> `recover` (everything else;
it locates shifted fields by pattern: pose handle equality in the SObject, descriptor-type +
back-pointer validation for the skeleton handle, longest 0x20-byte unit-quat bone-record run in
the component) -> paste the printed `direct_skeleton.hpp` lines -> `direct` to confirm.

## 1. Anchor table (module globals, re-derive after a game update)

| name | RVA | live value (session 2026-12-19) | validation | re-find (game .text signature / code) |
|---|---|---|---|---|
| PlayerArray header | `0x34F047C0` | ptr `0x1bae3daa600`, stride `0x370`, count `0x20`, in-use `0x0d` | u64 ptr@+8 heap ptr; u32 stride@+0x10 == `0x370`; u32 count@+0x14 == `0x20`; u32 in-use@+0x18 <= count | `48 83 EC 40 48 8B 05 ?? ?? ?? ?? 48 8D 3D ?? ?? ?? ?? 48 8B 48 08 48 8B 59 10 48 8B CF E9` - global RVA = RIP after `48 8B 05` + rel32. `sig` finds 5 hits all -> `0x34F047C0` |
| Master table header | `0x34600F20` | ptr `0x1bae4a6ee80`, stride `0x150`, count `0x2000` | ptr@+8 heap; u32 stride@+0x10; u32 count@+0x14 | same `48 8B 48 08 48 8B 59 10 48 8B CF` code shape (`sig` lists it among the candidates; the `0x150 / 0x2000` header is the one whose base equals descriptor 972's base) |
| Handle pool global (= "poolB") | `0x3659B6B0` | pool `0x1b9d0d3f000` -> descriptor table `0x1b9d0d3f080` (= pool+0) | pool ptr heap; table qwords valid | `41 81 E0 FF 1F 00 00 C1 F8 0D 8B D0 0F B7 C0 81 CA 00 00 FC 0F C1 EA 12 23 D0 48 8B 05 ?? ?? ?? ?? C1 E2 06` - global RVA = RIP after `48 8B 05` + rel32. `sig` finds 6 hits all -> `0x3659B6B0` |
| Camera root | `0x36AE5358` | root slot transient (0 / heap ptr) | chain `root -> +0x10 -> +0x8` -> object; view 16f @+0x10, projection 16f @+0x50, position 3f @+0xBE0; projection signature m[16] in 0.4..1.0, m[21] 1.0..1.8, |m[26]+1| < 0.05; eye coords within +-2000 | code anchors (docs/MARATHON-CAMERA-NOTES.md): `Camera xyz: (%0.3f, %0.3f, %0.3f)` string RVA `0x32F02540`; diagnostic block `0x3057653d..0x3057658d` reads `[rdi+0x10]`, `[rax+8]`, floats at `+0xBE0/+0xBE4/+0xBE8`; owner load `mov rdi,[rip+...]` at `0x3057612d` -> `0x36AE5358`; 64-byte matrix copy routine at `0x2F775ACE` (view +0x10, proj +0x50, 16 bytes +0x90, pos +0xBE0) |
| Local position | `0x369A9560` | float4 camera/local pos | finite, matches camera eye | `player_array::rva_local_pos` (used only as a fallback; camera eye is derived from the view-projection matrix) |

Notes:
- The PlayerArray header's first qword (`+0x0`) is `0x1bae3db1420` (some other
  pointer) - the slot array pointer is at **+0x8** (`player_array.hpp` uses
  `rva_player_list = 0x34F047C8` = header+8).
- `Master table` base == descriptor 972 base (`0x1bae4a6ee80`) and stride
  (`0x150`): the "master table" is the 0x150-stride pool of 0x2000 (8192) slots
  that also backs handle descriptor 972 (pose entities). Count `0x2000` == 1<<13
  == the 13-bit handle index space.

## 2. Handle pool + descriptor table

```
pool_obj   = *(u64*)(module_base + 0x3659B6B0)           // 0x1b9d0d3f000
desc_table = *(u64*)(pool_obj)                           // 0x1b9d0d3f080  (pool_obj + 0)
descriptor (0x40 bytes) at desc_table + desc*0x40:
   +0x08 u64 base   +0x30 u32 stride   +0x34 u32 val   +0x38 u32 id
handle h:  idx = h & 0x1FFF ;  desc = (h >> 13) & 0x3FF ;  object = base + idx*stride
0xFFFFFFFF = null handle; top 9 bits are an odd generation tag.
```

Descriptors verified in session 2026-12-19:

| desc | dec | base | stride | id | what |
|---|---|---|---|---|---|
| 972 | 0x3CC | `0x1bae4a6ee80` | `0x150` | `0x80872` | pose entities (`shell_pose_entity`); object `+0x4C` u32 = **skeleton handle** |
| 964 | 0x3C4 | `0x1bae4f11b00` | `0x20` | `0x209087a` | skeleton-handle records (0x20 bytes; contains handle back-references) |
| 963 | 0x3C3 | `0x1bae4f51f80` | `0x20` | `0x209087b` | sibling 0x20-stride skeleton-handle pool |
| 90 | 0x5A | `0x1b9fdb93b00` | `0x80098` | `0x4000160` | big entity-object pool (hull entities etc.) |

Live graph (verified with `marathon_offsets.py edges`, 5-11 players per tick):
`PlayerArray slot +0x90 pose_handle -> desc 972 object -> +0x4C skeleton handle (u32) -> desc 964/963 0x20-byte record`.
The 0x20-byte record (e.g. at desc 964 object) = `{dword, dword, dword, 0xffffffff, handle, handle, handle, 0}` where one of the
handles equals the player's pose_handle (back-reference). No bone pointer in it.

## 3. Player slot record (`PlayerArray` ptr, stride `0x370`, 32 slots)

| offset | type | content |
|---|---|---|
| `+0x90` | u32 | pose_handle -> desc 972 object (`shell_pose_entity`) -> `+0x4C` skeleton handle |
| `+0x100` | 16 bytes | encrypted position float4 (x,y,z,w=1.0): both qwords XOR 64-bit key |
| `+0x120` | u32 | actor/team id |
| `+0x124` | u32 | module RVA of the key stub (tiny obfuscated code; RAX at ret = 64-bit XOR key) |
| `+0x140` | 16 bytes | encrypted body point (torso ~root+1.15), key stub RVA at block+0x24 |
| `+0x170` | 16 bytes | encrypted body point (head ~root+1.5), key stub at +0x194 |
| `+0x1A0` | 16 bytes | encrypted body point (top ~root+1.53), key stub at +0x1C4 |
| `+0x310` | float4 | plain (x,y,z,1.0) position, only the local-player slot |
| `+0x120`.. | | `+0x120`+`+0x124` double as `(actor id, key stub RVA)`; block at +B has its key-stub RVA at +B+0x24 |

Empty/stale slots decrypt to `(0,0,0,1)`. Key stubs are evaluated with Unicorn
(`include/baseline/games/player_array.hpp`, KeyEval, cached per RVA).
`include/baseline/games/player_array.hpp` holds these as constants:
`rva_player_list 0x34F047C8`, `stride 0x370`, `slots 32`, `off_enc 0x100`,
`off_key_rva 0x124`, `off_team 0x120`, `off_plain 0x310`, `rva_local_pos 0x369A9560`,
`rva_view_matrix 0x3526EF50`.

## 4. Skeleton pose descriptor (the 0x50-byte instance) - the bone holder

```
base = (address of the world-position float4 with w=1.0) - 0x40
  +0x18 int64  bone count N : 81 / 85 / 88 / 96 / 103 (105 seen in 2026-12-19 rig set; 10..59 = props)
  +0x28 u64    bone-array pointer (in the same 1 MiB heap chunk)
  +0x30 float4 world quat (unit)
  +0x40 float4 world pos (x,y,z,1.0)
bone record (0x20 bytes): [quat 4f][x y z w=1.0]
world bone = world_pos + qrot(world_quat, local_xyz)
```

14-joint mapping (`skeleton_scan.hpp`): `{6,12,17,1,18,21,2,14,20,74,8,29,7,28}`
(pelvis, chest, neck, head, l_sh, l_el, l_hand, r_sh, r_el, r_hand, l_knee,
l_foot, r_knee, r_foot); 85-bone rigs shift indices >=26 by +2, 96-bone by +4.

**Heap window (session dependent!).** Pose descriptors live in per-session heap
chunks that rotate every tick; the window is *not* a module global:

| session | game PID | window | chunks with hits |
|---|---|---|---|
| 2026-12-19 (current) | 31080 | `0x1B9DB400000 .. 0x1B9DFB00000` (71 MiB) | 4 MiB blocks `0x1b9db4..`, `0x1b9dbc..`, `0x1b9dc4..`, `0x1b9dcc..`, `0x1b9dd4..`, `0x1b9ddc..`, one stray at `0x1b9df4..`; 104 descriptors with non-zero position |
| 2026-12-18 | 21520 | `0x1BAD3800000 .. 0x1BAD7F00000` (71 MiB) | see NEXT-SESSION |

**Auto-hunt (no manual step needed):** `skeleton_feed.hpp` now carries the last
known window as `actor_range_start` (`0x1B9DB400000` / `0x4700000`) and, when a
full sweep finds no rig while player-array actors exist, automatically hunts
`hunt_range_start..hunt_range_end` (`0x1B9C0000000..0x1BB40000000`, 6 MiB per
tick in 1 MiB chunks) for the first humanoid 0x50 pose descriptor and relocates
`window_start` there (`auto_window++`, re-runs discovery). `goji-debug.txt`
status now shows `win=0x… autowin=N hunt=0x…|-`. The hunt range covers every
observed arena (0x1BAD38.. old, 0x1B9DB4.. new); if a future session puts it
outside, widen `hunt_range_start/end` in `skeleton_feed.hpp`.
Manual fallback is still available: `python scripts/marathon_offsets.py
scan-window` prints the exact constants. Recovery step 3 is therefore optional
(verify only).

## 4b. Direct skeleton chain (local rig, live-verified 2026-12-20, PID 7128)

Per-player pointer chain instead of the heap sweep (no descriptor hunting):
`include/baseline/games/direct_skeleton.hpp`. Verified live from standing,
crouched and downed actors (26 / 30 / 40-bone local rigs).

```
PlayerArray slot +0x90  u32 SObject handle (0xFFFFFFFF = no live SObject)
  desc = (handle>>13)&0x3FF, idx = handle & 0x1FFF, raw = base + idx*stride
  desc 972: stride 0x150, mask 0x0, id 0x80872  (pose entity / SObject)
SObject (raw; read 0xD0 bytes):
  +0x0C u32 self handle        == slot pose_handle (validation)
  +0x4C u32 skeleton handle    (desc 964 id 0x209087a or desc 963 id 0x209087b, stride 0x20, mask 0xFFFFFFFF)
  +0xC0 float4 entity quaternion (x,y,z,w)   (a second copy sits at +0x100; +0xC0 is used)
skeleton handle raw entry (0x20 bytes at skelBase + skelIdx*0x20):
  +0x08 u64 backPtr
  component = rawEntry - (int64)(int32)(backPtr & mask)      // mask 0xFFFFFFFF -> low int32
pose data inside the component (their "pose" = component + 0x20):
  component + 0x220 u32 countA          ("pose + 0x200")
  component + 0x230 u32 capacity (40)
  component + 0x250 u32 countB          ("pose + 0x230")
  component + 0x260  count * 0x20 bone records ("pose + 0x240")
bone record (0x20 bytes): +0x00 unit quat (4f), +0x10 local xyz (4f, w=1.0)
world bone = PlayerArray root (decrypted +0x100 position) + qrot(SObject quat, local xyz)
```
Live example (slot 8): pose handle `0x78f983f8` -> desc 972 raw `0x280cf892400`;
self == handle; skeleton handle `0x64f89fe0` -> desc 964 raw `0x280cfd21700`,
backPtr `0xffffffffff6f5f10` (-0x90a0f0) -> component `0x280d062b7f0`;
countA = countB = 40; bone 0 (0,0,0), bone 1 (head) local z 1.662 -> world
root.z + 1.66 with the SObject quat. 30-bone rigs resolve through desc 963.

Local rig 14-joint tables (`direct_skeleton.hpp::local_joint_index_for`,
contract order pelvis, chest, neck, head, l_sh, l_el, l_hand, r_sh, r_el,
r_hand, l_knee, l_foot, r_knee, r_foot):

| bones | indices |
|---|---|
| 26 | 2, 12, 13, 1, 16, 20, 22, 18, 21, 23, 7, 10, 8, 11 |
| 30 | 2, 12, 13, 1, 16, 20, 22, 18, 21, 24, 7, 10, 8, 11 |
| 40 | 2, 18, 20, 1, 24, 28, 33, 26, 30, 35, 7, 13, 9, 16 |

The 26-bone local rig is the player model (the local player's own slot resolves
to 26 bones); 30/40-bone local rigs are AI. Local positions are verified world
metres with the array root at the ground (bone 1 = head at local z ~1.66).

Reads per tick: descriptor rows cached 1 s (misses/expiry in one scatter),
SObject fields one scatter, back-pointers one scatter, counts one scatter, all
bone arrays one scatter. A failed tick reuses the last good skeleton for the
same (array slot, SObject handle) re-anchored to the fresh array root.
While the direct chain returns skeletons the 1 MiB heap sweep is skipped (kept
as fallback when no direct skeleton resolves).

### Where the direct-chain objects live (session heap area)

Nothing in this chain is at a fixed heap address: the descriptor table carries
the per-session base pointers, and the handle pool hides which descriptor rows
are live. The objects all live in the same per-session private heap arena the
player array lives in (observed 2026-12-20, game PID 7128):

| object | address | notes |
|---|---|---|
| heap arena (VAD) | `0x280CB570000..0x280DD56FFFF` (288 MiB, private RW, `p-----` in VAD) | holds PlayerArray, descriptor pools and components |
| PlayerArray | `0x280CEB7A600` | 32 x 0x370 slots (module + `0x34F047C8` points here) |
| handle pool object | `0x28102F0F000` (descriptor table `0x28102F0F080`) | module + `0x3659B6B0`, then `*(pool)` |
| desc 972 pool (SObject / pose entity) | base `0x280CF83EE80`, stride `0x150` | SObjects sit in ~64 KiB cells: slot 8 `0x280CF892400`, slot 17 `0x280CF8A23F0` (idx step 195 x 0x150 = `0xFFF0`) |
| desc 964 pool (skeleton handle entries) | base `0x280CFCE1B00`, stride `0x20` | slot 8 raw `0x280CFD21700` |
| desc 963 pool (sibling) | base `0x280CFD21F80`, stride `0x20` | e.g. slot 17 raw `0x280CFD2FE40` |
| pose components | e.g. `0x280D062B7F0`, `0x280D08595D0`, `0x280D0DCD370` | reached only through the back-pointer; `0x1400+` bytes, counts/bones at +0x220/+0x250/+0x260 |

Previous session (2026-12-19, PID 31080) had the same layout at different
addresses: desc 972 `0x1BAE4A6EE80`, desc 964 `0x1BAE4F11B00`, desc 963
`0x1BAE4F51F80`, PlayerArray `0x1BAE3DAA600`. The 0x50 world-pose descriptors
the old sweep found (`0x1B9DB400000..`) are a separate transient copy; the
direct chain never needs them.

How to re-find after a relaunch / game update (no hardcoded heap addresses):
1. `python scripts/marathon_offsets.py sig` re-derives the module globals from
   the game `.text` signatures: PlayerArray header (`0x34F047C0`; pointer at
   +8, stride at +0x10) and handle-pool global (`0x3659B6B0`). Signatures are in
   `scripts/marathon_offsets.py` and in the notes repo docs/21.
2. `pool = *(base + RVA_HANDLE_POOL)`, `desc_table = *(pool)`; descriptor row
   `d` is `desc_table + d*0x40` with `base` at +0x08, `stride` at +0x30, `mask`
   at +0x34, `id` at +0x38. The desc rows are handle bits (not fixed RVAs):
   recompute from a live slot's pose handle (`slot +0x90`, `desc = (h>>13)&0x3FF`).
3. For a live slot run the chain: pose handle -> desc id `0x80872` / stride
   `0x150` -> SObject (self `+0x0C` == handle) -> skeleton handle `+0x4C` ->
   desc id `0x209087a`/`0x209087b` / stride `0x20` -> raw `+0x08` back-pointer ->
   component; accept only if `+0x220`/`+0x250` counts are in 10..512 and the
   `+0x260` records are unit quats with finite local xyz.
4. `python scripts/marathon_offsets.py check` / `edges` do steps 1-3 and print
   the current pool bases / descriptor ids / one resolved component.
5. If the skeleton chain breaks, the old 1 MiB heap sweep (`scan-window` +
   `actor_range_start` in `skeleton_feed.hpp`) is still the fallback.

### Player-object extra fields (colleague-provided 2026-12-20, live verify pending)

The "player object" is the SObject above (it is a ~64 KiB object even though its
handle slot stride is 0x150). Fields given by the colleague, not yet verified
live:

| field | type | meaning |
|---|---|---|
| SObject `+0x253A` | bytes | player encrypted name |
| SObject `+0x7688` | u32 handle | health/shield component |
| SObject `+0x77C0` | u32 handle | shield level component |
| health component `+0x1058` | float | current health |
| health component `+0x0F78` | float | current shield |
| shield-level component `+0x0DC8` | float/int | shield level |

Resolve the two handles with the same descriptor table (`handle -> desc row ->
base + idx*stride`, mask/type check; mask 0 -> raw). To verify: live probe of
SObjects while in a lobby (health ~100, shield changing when hit), name bytes at
+0x253A and their cipher (compare two players / change name if needed).

## 5. What GojiWare uses (all self-contained, no ref)

- `apps/desktop/runtime.hpp` acquisition loop: ChainedRecordAdapter (profile
  `profiles/marathon-camera-test.json`: camera root `0x36AE5358` + hops
  `0x10`,`0x8`, view `+0x10`, projection `+0x50`) -> `Snapshot::view_projection`.
- `include/baseline/games/skeleton_feed.hpp::feed_step`:
  - camera position from VP or `read_camera_point` (root `0x36AE5358`),
  - `player_array::read_slots` -> 32 slots, decrypted positions,
  - **direct chain** (`direct_skeleton.hpp`, section 4b): per-actor skeleton
    component every tick -> 14-joint world skeletons (no heap sweep while it is
    healthy),
  - fallback: sweep `actor_range_start..+actor_range_size` 1 MiB chunks -> 0x50
    pose descriptors -> bone arrays -> 14-joint world skeletons (`tracked`),
  - merge tracked rigs onto array positions (exact), publish entities.
- Tests: `ctest --test-dir build -C Release` -> 18/18 pass (incl. direct chain).

## 6. After a game update - recovery checklist

1. `python scripts/marathon_offsets.py sig` -> new PlayerArray RVA / pool RVA
   (the signatures are the game's own `.text` code referencing the globals).
   If they moved, update the constants in `player_array.hpp` (`rva_player_list`)
   and `scripts/marathon_offsets.py`.
2. `python scripts/marathon_offsets.py check` -> camera chain + anchors +
   descriptor indices. If descriptor indices change (they are handle bits, not
   fixed RVAs), recompute from a live pose_handle: `desc = (handle>>13)&0x3FF`,
   check its `stride`/`id` (0x150/0x80872) and object `+0x4C` for the skeleton.
3. `python scripts/marathon_offsets.py scan-window` -> new `actor_range_start` /
   `actor_range_size`; paste into `skeleton_feed.hpp`, rebuild:
   `cmake --build build --config Release --target dma_base`; copy
   `build/Release/GojiWare.exe` to `GojiWare-LATEST/`.
4. Run `GojiWare.exe --live "profiles\marathon-camera-test.json" <MemProcFS dir>`
   and check `%TEMP%\goji-debug.txt`: `skelfeed cam=1 ... tracked=N hits=...`
   with `rig=81/96/103/105` entities; `world_ready: 1`.
