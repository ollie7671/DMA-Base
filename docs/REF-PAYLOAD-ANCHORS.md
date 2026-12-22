# ref payload analysis - anchor signatures (2026-12-19)

The ref launcher is a .NET UI only (previous note); the real cheat is a native
x64 DLL that the launcher writes to `ref\~*.tmp` (MZ, ~126,731,776 B, `.text`
RVA 0x1000 size 0x30334c, base 0x180000000, compiled Dec 15 2026 14:09:46 -
matches the `[main] Marathon DMA starting, DLL compiled Dec 15 2026` log line).
46 copies exist; `ref\~328448281.tmp` (Dec 18 16:20) is the newest.  A private
copy (`%TEMP%\opencode\bones\ref_payload.dll`) was imported into Ghidra 12.2
(project `%TEMP%\opencode\bones\ghidra_ref`, 10,194 functions) and the anchor
resolver `FUN_18015de10` was decompiled.

## Anchors ref resolves at runtime (signature scan of game .text)

The resolver scans the unpacked game `.text` for three byte signatures and
validates the candidate globals; it self-heals a +/-0x40000 `.data` shift by
page probing.  `FUN_1801725d0` validates a PlayerArray header (0x20 bytes:
heap ptr at +8, stride u32 at +0x10 in 0x40..0x2000, count u32 at +0x14 in
1..0x40 and <= stride).  `FUN_180172670` validates three separate globals
(qword heap ptr, u32 stride 0x40..0x2000, u32 count 1..50000).
`FUN_180172530` validates the handle-pool global.

| anchor | signature string (RVA in ref payload) | ref resolver |
|---|---|---|
| PlayerArray | `48 83 EC 40 48 8B 05 ?? ?? ?? ?? 48 8D 3D ?? ?? ?? ?? 48 8B 48 08 48 8B 59 10 48 8B CF E9` (0x3c23d0) | `FUN_18015de10` @ 0x15df33 -> `FUN_18015d900` |
| master table ("roster") | `48 8D 64 24 08 4C 8B 05 ?? ?? ?? ?? 48 8B 15 ?? ?? ?? ?? E9` (0x3c1ef8) | `FUN_18015d3b0` -> `FUN_180150800` |
| poolB (handle pool) | `41 81 E0 FF 1F 00 00 C1 F8 0D 8B D0 0F B7 C0 81 CA 00 00 FC 0F C1 EA 12 23 D0 48 8B 05 ?? ?? ?? ?? C1 E2 06` (0x3c2430) | `FUN_18015d900` |

Health/AI logs: `FUN_18016fb60` ("Health layout found ..."), `FUN_18014e780`
("Wide AI stat search ..."); the search walks 0x3800-byte chunks and looks for
the dword 0x778 at +0x6c8 as a "stat table" signature.  The shell/hull list is
`FUN_180160220` ("Unknown %s hull layout ...; skeleton suppressed").  Entity
debug JSON (`FUN_1801c1e10`) shows per-entity fields including `pose_handle`
(u32 +0x38), `pose_entity` (u64 +0x48), `hull_entity` (u64 +0x50),
`shell_pose_entity`, `shell_hull_entity`.  Handles resolve through
`FUN_180151b10` (index = h & 0x1fff, descriptor = (h>>13)&0x3ff).

## Verified against snap9 (19 GB memory snapshot, build 249798)

Signatures scanned over the snap9 module `.text` (base 0x7ff72d360000):

- PlayerArray sig: 23 hits; valid candidate global **RVA 0x34f047c0**
  (header: ptr 0x1bbe160a600, stride 0x370, count 0x20) - the known array.
- master-table sig: 2 hits; valid candidate global **RVA 0x34600f28**
  -> data ptr **0x1bbe22cee80**, stride **0x150**, count **0x1377** (4983
  entries; entries 0.. carry an index-like pattern, 32 slots in the first
  0x20, the rest other records).
- poolB sig: 3 hits, all `mov rax,[rip+...]` -> **RVA 0x3659b6b0**
  = handle pool global [0x3659b6b0] = 0x1bac959f000, desc table 0x1bac959f080.

Note: the older `scout-out/marathon-249798.img` (986 MB memory PE) is from a
different run/build than snap9 - its `.text` bytes at the same RVAs differ
(payload `.text` is the same build as that file though: its own signature hits
decode to sane globals there).  Scan snap9 directly for live values.

## Skeleton / pose path (continued decompile, 2026-12-19)

Following the render queue from the "render: wanted=%u no_pose=%u ..." stats
string found the pose consumer chain:

- `FUN_180182020` - queue one chams mesh: calls `FUN_1801758f0` (pose apply)
  and on success pushes a 0x68-byte queue entry (mesh, colours, bounds).
- `FUN_1801758f0` - **bone matrix builder** (GPU skinning): takes the pose
  context (r8 from `FUN_18017c0f0`), mesh, root transform, world pos, out
  buffer.  For each `ushort` in `ctx+8 .. ctx+0x10` (remap array) it does
  `out[k] = mesh_bind_matrix[remap[k]] * ctx_matrix[k] * root`, then adds
  `world_pos - entity+0x120` to the translation column.  `ctx` layout:
  `+4` u32 mesh/type id, `+8`/`+0x10` begin/end of ushort remap array,
  `+0x20` pointer to 0x30-byte matrices.  Mesh layout: `+0` u32 id,
  `+4` u32 bone count, `+0x10` ptr / `+0x18` end of `count x 0x30` bind
  matrices.
- `FUN_18017c0f0` - **pose lookup** for one record (0x180 stride - see live
  confirmation below; the caller `FUN_1801a5830` indexes `*param_3 +
  idx*0x180` where `param_3` is the vector at state `DAT_180bcf980+0xe8`):
  checks flags `+0x161` (set) and `+0x15a` (clear); `rcx = [rec+0x110]`
  (the **skeleton object**); `N = [rcx+4]` must be nonzero;
  `([rcx+0x18] - [rcx+0x10]) >> 2 == N*12` i.e. **N x 0x30-byte bone
  matrices at [rcx+0x10]**, end pointer at [rcx+0x18]; `[rcx+0]` u32 rig id
  is looked up in ref's rig table `DAT_180bd48a0` (entry stride 0xa8, loaded
  from the baked chams files by `FUN_180177130` - "loaded %s: %zu meshes,
  %zu rigs, %zu cosmetic bodies").  Output ctx = `{rig_entry, rcx, rec+0x120}`.
- **Which matrices are whose** (corrected 2026-12-19 evening): in
  `FUN_1801758f0(param_1 = rig_entry, param_2 = skeleton object, ...)`:
  `*param_2 == *(uint *)(rig_entry+4)` (rig id match); `param_2[1]` = N
  (game side), `[param_2+0x10]`/`[param_2+0x18]` = game-side N x 0x30 matrix
  array.  `rig_entry+8..+0x10` = ushort remap array, `rig_entry+0x20` =
  baked 0x30-byte matrix array.  Per bone: `out[i] = M_skel[remap[i]] *
  M_rig[i] * root`, then `world_pos - [rec+0x120]` added to the translation
  column.  So `SKEL+0x10` holds the **live bone matrices** from the game;
  the remap/bind data comes from ref's `marathon_chams_hd.bin`.
- `FUN_180160220` copies the skeleton pointer into a client record of a
  different table: `rec+0x110 = src+0xC8`, `rec+0x118 = src+0xD0` (refcount
  handle), `rec+0x120/0x128 = src+0xD8/0xE0` (world position).  Note the
  source record here is 0x180-stride too but with the skeleton pointer at
  +0xC8; the animated-skeleton records used by chams (below) carry it at
  +0x110 instead.

So ref's skeleton bones are **3x4 (0x30-byte) matrices inside a skeleton
object**: `{u32 type_id, u32 bone_count, ?, ptr, end}` at +0/+4/+0x10/+0x18.
That is a different, more direct format than our quat+local-pos 0x20-byte
records.  The snap9 3x4 runs (`runs3x4_snap9.txt`, lengths 81/84/85/88/96/
103/105) are this matrix format; an exact-layout scan of snap9 for skeleton
objects (`E-P == N*0x30` + count at +4) found only one coincidental hit
(`0x1bae8abf058`, type 0x21a0, count 80, element 0 vtable `0x7ff760458288`),
i.e. the skeleton objects are not in the captured snap9 pages or the count
sits elsewhere in that build - needs a local/live check.

## Live confirmation of the skeleton pointer (2026-12-19 17:20, ref PID 2620)

Chams were enabled (`Marathon.ini`: `chams_enabled / team_chams_enabled /
ai_chams_enabled = true`, backup at `%TEMP%\opencode\bones\Marathon.ini.bak`)
and ref restarted; log then showed `no_pose=0` and `implausible_bones>0`
(pose lookup running).  By decompiling the render loop caller
`FUN_1800252a0` (called from `FUN_18021afd0`), its helper
`FUN_180035f10` and `FUN_1800397e0`, the chams pose path was traced to the
global state struct `DAT_180bcf980` (payload RVA `0xbcf980`):

- `state+0xd0` vector {begin,end,cap}: 0x7a0-byte entity-info records
  (`/entities`).  Live: 6 entries (slots 9,19,21,24,25,29); their `+0x110`
  was 0 in this hub session.
- `state+0xe8` vector {begin,end,cap}: **0x180-byte animated-skeleton
  records** - this is the array chams iterates (`FUN_1801a5830` param_3).
  `FUN_180035f10` returns both vector pointers as out-params; `FUN_1800252a0`
  feeds `+0xe8` to `FUN_1800397e0` (filter snapshot into
  `DAT_180bcf820+0x40`, empty at rest) and then to `FUN_1801a5830`.
  Record layout (observed): `+0x00` f32 x,y,z (world pos), `+0x10` u32
  handle (matches `/skeletons` handle), `+0x110` u64 **SKEL pointer**,
  `+0x120` u64 pose entity (0), `+0x130..+0x138` f32 (velocity),
  `+0x140` f64 timestamp/time, `+0x159`/`+0x15a` 0, `+0x161` 1 (gate).
- **SKEL object** (read from the `+0x110` pointer): `+0x00` u32 type_id
  (rig key, e.g. `0x80AA0D7A`), `+0x04` u32 bone_count N (81), `+0x08` u32
  vertex_count (26), `+0x0c` pad, `+0x10` u64 ptr, `+0x18` u64 end
  (`end - ptr == N*0x30`), `+0x20` u64 cap.  Bone array: N rows of 12 f32 =
  3x4 row-major affine matrices (orthonormal rows; translation in
  elements 3/7/11).  All 6 live records validated (`end-ptr=0xf30`,
  `N*0x30=0xf30`), e.g. rec0: handle `0x2CF87219`, SKEL `0x1DEAF294CD0`,
  type `0x80AA0D7A`, N=81, ptr `0x1DEACE66310`, bone[1] translation
  `(0.1793, 0, 1.6600)`.
- Both SKEL headers/bone arrays and the record vector live in ref's own
  heap (ref's cached copy of DMA-read skeleton data); they are re-allocated
  across ticks (pointer values rotate within the same heap).  `ref` payload
  base in that run was `0x7FFBBB4A0000` (module `~80483765.tmp`); RVAs are
  stable (`state = base + 0xbcf980`).
- Reproduce with `scripts/ref_skel_finder.py` (reads ref process memory via
  ReadProcessMemory, no ref HTTP API, no DMA): prints each record's handle,
  world pos, SKEL pointer, type/N/ptr/end and first bone matrices, optional
  `--json`.

## Binary Ninja (installed, used via its built-in MCP)

- Binary Ninja 5.x at `C:\Users\ollie\AppData\Local\Programs\Vector35\BinaryNinja`
  (GUI running).  Its UI MCP is HTTP JSON-RPC at `http://127.0.0.1:24642/mcp`
  (helper: `%TEMP%\opencode\bones\bn_mcp.py`, `list | call <tool> <json> | open <path>`).
- `C:\Users\ollie\AppData\Local\BinaryNinjaResearch\bn17\Marathon.exe.bndb`
  (706 MB, saved Dec 18 18:03) opened via `bn_open_item_open`: PE view
  `view_7`, base 0x140000000, end 0x17acf0120, entry 0x15cc4ae19 (packed
  disk exe - remember file bytes != snap9 runtime bytes in ~45% of .text).
- Caveat for BN tools: files opened from the UI are not MCP-active until
  `bn_binary_view_list` + `bn_binary_view_set_active`; `bn_function_decompile`
  gives pseudo-C for a function address.

## Still open

- The live SKEL objects found are ref-side copies in ref's heap; the
  game-memory pointer/offset ref reads through DMA to build them (for a
  standalone ESP without ref) is not identified yet.  Game-memory `/dump`
  scans over `0x1B9D0000000..0x1C500000000` found no exact SKEL shape (the
  0x180 records' handles are ref-side handles; the game-side source struct is
  still unknown).
- Where the 0x180-byte source records (with skeleton pointer at +0xC8) come
  from in game memory / how ref enumerates them (hull list producer).
- The master-table entries look obfuscated (XOR/hash-like); not decoded yet.
- Live verification needs Marathon running (DMA link was up but Marathon.exe
  absent; user will install the game on this PC for direct local probing).


## Stat table (health / shield / downed) - exact ref layout (2026-12-22)

Decompiled from `ref_payload_new.dll` (Ghidra project `ghidra_ref_new`):
`FUN_180184050` ("Wide AI stat search", caller `FUN_180193f70`), also called
from the health-layout pass `FUN_1801b1e20` (`dec_health_new.c`).

- The per-entity stat buffer is searched in **9 fixed 0x4000-byte windows** at
  `entity_base + (0x2F00 + k*0x3000)`, k = 0..8 (first 0x2F00, last 0x1AF00);
  the chunk read succeeds count is logged as `chunks=%u/%zu`.
- Inside each window a stride-4 scan `s = 0 .. 0x3768` accepts a stat block when:
  `dword[s]=1`, `dword[s+4]=0`, `dword[s+8]=0xE00`, `dword[s+0xc]=0`,
  `dword[s+0x30..s+0x3c] = 0xFFFFFFFF` (4 dwords) and
  `memcmp(window + s + 0x40, template, 0x30) == 0` where the 48-byte template is the
  payload `.rdata` at RVA 0x4A1260 (VA 0x1804A1260):
  `{0,0,-1,-1,-1,-1, 0,0,-1,-1,-1,-1}` (dwords).
- Reported stat-table offset ("stat table +0x%X") = `window + s + 0x40` = offset of the
  0x30-byte template.  **health float = offset + 0x770**, **shield float = offset + 0x850**.
- Candidate accepted when both floats are finite (exponent != 0x7F800000) and inside
  `[-0.001, 1.001]` (payload DAT_1803de8e0 = 0xba83126f = -0.001f,
  DAT_1804a3738 = 0x3f8020c5 = 1.001f); first valid candidate wins and `FUN_180184050`
  returns it as a u32.  Duplicate offsets are collapsed before validation.
- ref logs: `Wide AI stat search key=0x%llX entity=0x%llX chunks=%u/%zu reflected=+0x%X base=0x%X candidates=%zu chosen=+0x%X`
  and `  stat table +0x%X health=%.4f shield=%.4f`.
- Secondary "health layout" pass (`FUN_1801b1e20`, `dec_health_new.c`): for each entity
  with `+0x15` flag set, resolves `anchor` + `downed` through `FUN_1801ab580`, checks
  `dword[chunk + anchor + 0x6C8] == 0x778` and `anchor + 0xFC8 + 4 <= 0x3800`,
  then calls `FUN_180184050`.  Layout record: key `0x8000000000000000|pid` at +0,
  `(anchor+0x778, downed)` at +8, alive/valid byte at record +0x1DC; per-entity stat copy
  is 0x1c4 bytes from `entity + *(u32*)(rec+0x20) + *(u64*)(rec+0x18) + 0x770`.
  ref logs `Health layout found %s key=0x%llX entity=0x%llX anchor=+0x%X downed=+0x%X%s`.
- GojiWare implementation: `ref_core::find_stat_table(reader, entity_base)` /
  `scan_stat_window` / `StatTableHit` (include/baseline/games/ref_core.hpp), unit-tested
  in `tests/live_scene_test.cpp`.  Live offsets still to be confirmed in-game.

## Stat-table base resolution + ref entity cache layout (decompiled 2026-12-22)

`FUN_1801b1e20` (health-layout pass, `dec_health_new.c`) resolves each entity's stat base as:
- entity map entry (0x18 bytes): `+8` = cached base, `+0x10` = entity handle (u32), `+0x14` = player flag.
- when the player flag is set: `obj = FUN_1801983a0(param_1, handle)` (handle -> object, delegates to
  `FUN_180187830`), read dword at `obj + 0x4C`; if that is a valid handle (1..0xFFFFFFFD),
  `base = FUN_1801983a0(param_1, *(u32*)(obj + 0x4C))` (two-hop handle resolve; cached for 2 s).
  `FUN_180184050` then reads its 0x4000 windows at `base + 0x2F00 + k*0x3000`.
- GojiWare runs the same probe budgeted in `direct_skeleton::ensure_stats` against 3 candidate bases
  per player (pose SObject address, pose component, skeleton raw entry) because the live two-hop
  resolve has not been confirmed in-game; the strict header + 48-byte template gate means a wrong
  candidate cannot produce false health values (default stays 100 HP).  On a hit health/shield
  (0..1) become `Entity.health = health*100`, `Entity.shield = shield`; health 0 hides the player.

ref `/entities` JSON emitter `FUN_18021bd90` (`dec_entity_shell.c`) serializes ref's own entity cache
(vector stride **0x7D0** = 2000 bytes per player).  Record fields read by the emitter:
- `+0x2C` pose_handle (u32), `+0x30` slot_index (u32), `+0xA4` is_local (char)
- `+0x2F` downed_raw (u8), `+0x30`... (tag at qword indices) `+0x30` downed_tag, `+0x32` downed_va (u64),
  `+0xBB` downed_valid (char)
- `+0x42` have_backpack (char), `+0x34` backpack_item_id (u16), `+0xD2` backpack_tier (u8),
  `+0x35` backpack_raw_tier (u8), `+0x36` backpack_name (str), `+0x3E` backpack_source (str)
- `+0x78/+0x80/+0x88` shell_type / shell_model_type / shell_schema_handle (string handles at qword
  index 0x0F/0x10/0x11), `+0x90` shell_pose_entity (u64), `+0xA0` shell_hull_entity (u64)
- `+0x1E4` ability_def, `+0x1E6` ability_shell (char*), `+0x1E8` ability_tactical, `+0x1E9` ability_prime
- `+0x776` held_weapon_item (u16), `+0x1DE` held_weapon_tier (i8), `+0x1DC` chams_weapon_tag (u64),
  `+0x1DD` chams_weapon_bone (u16), `+0x73E` have_skeleton (char)
- `+0x2F`... `downed_raw`; `+0x1DC`... note the emitter indexes with qword array `puVar53[i]` where
  `puVar53` is `undefined4*`, so `puVar53[0x0F]` = byte offset 0x3C (not 0x78) for the std::string-like
  fields; byte offsets above for u8/u16 fields are exact, qword-index fields are listed as indices.

## ref container/object type table (baked in payload .rdata, extracted 2026-12-22)

Payload `.rdata` RVA `0x387178..0x389260` (file 0x385d78.., region base 0x386c00) holds a static
array of **351 entries x 0x18 bytes**: `{ u32 name_rva|0x80000000, u32 1, u32 kind, u32 0, u32 type_hash, u32 0 }`.
- `type_hash` = the `type_hash` in ref `/loot` JSON (0x80xxxxxx family); the same 351 tags appear
  in the 4 duplicate payload copies at file 0x385d78/0x39b150/0x47bc30/0x49b6b0 (name + type tables).
- `kind = (tier << 8) | category`; categories 0 munitions, 1 weapons, 2 valuables, 3 supplies,
  4 special; tiers 0..5 (verified against ref live captures: 34/35 container (category,tier) pairs
  match exactly; 365/611 capture loot rows hit the table, the rest are loose items handled by the
  item-id tables).
- GojiWare: generated `include/baseline/games/ref_container_tags.hpp` (`baseline::reftags::entries`,
  `find(tag)`), used first in `item::classify()` for `SObject+0xA8` (before colleague TSV tables),
  so tags in this family get ref's exact name/category/tier (e.g. 0x80A82A15 "Fire Equipment
  Cabinet" cat 4 tier 0, 0x80B06546 "Firestorm Arms Locker" cat 1 tier 2, 0x80B72EC9 "UESC T3
  Lockbox" cat 2 tier 3).  Tests: `visuals_test` (table lookups) + `skeleton_scan_test`
  `test_ref_container_tags` (classify).

## ref loot `opened` flag = ref's own "searched" state (decompiled FUN_18018a670, dec_lootsearch.c)

ref does not read an opened flag from game memory for `/loot`: its loot row (0x90 bytes) has
`opened` at row `+0x88`, set to 1 by the `/search` smoke routine (`FUN_18018a670`, "searched: %s
(%.1f m)") on the nearest loot row with `handle != 0` (row +0x18) that is not `is_item` (row +0x87)
within a search radius; the row's item id is also looked up in the search table (`+0xe0 = 1`).
GojiWare port: `item::mark_searched(state, pos, radius)` (item_entities.hpp) marks the nearest
unsearched track `opened = true`; `Entity.opened` propagates it and `draw_entities` hides it when
`LootStyle::hide_opened` is on.  Wired to Runtime `request_mark_searched()` (Acquisition marks around
the camera eye on the next feed tick) and a Visuals > World button "Mark nearest loot searched".

## MVIS visibility maps (ref `maps/vis/*.vis`) - exact format (decompiled FUN_1801dc110, 2026-12-22)

`FUN_1801d44d0` loads a map via `FUN_1801dc110` (MVIS reader) and builds an Embree scene; the checks
in the decompile give the full file layout (little-endian):
- header `0x18` bytes: `"MVIS"` | `u32 version = 1` | `u64 payload_size` (= file size - 0x18) |
  `u64 payload_hash` = FNV-1a 64 of the payload (offset `0xcbf29ce484222325`, prime `0x100000001b3`).
- payload: `u32 mesh_count`, `u32 instance_count`;
  each mesh: `u32 vert_count`, `u32 index_count` (multiple of 3), `vert_count * 3` floats, `index_count` u32;
  each instance `0x34` (52) bytes: `u32 mesh_index` + 12 floats 3x4 row-major affine matrix
  (`wx = m0 x + m1 y + m2 z + m3`, `wy = m4..m7`, `wz = m8..m11`).
- ref guards: mesh_count 1..499999, instance_count 1..4999999, vert_count <= 1e7, index_count <= 3e7,
  finite floats.  Verified against the real files: perimeter.vis -> 2957 meshes, 147406 instances,
  bb [-635.6,-739.9,-91.9..541.8,479.0,124.9] == ref log `Loaded Embree map perimeter.vis: 2957
  meshes, 147406 instances ... bb=[-636,-740,-92..542,479,125]`; sanctuary.vis 479 meshes / 23830
  instances; cryo_archive 2627/225999; marsh 2421/155679; outpost 3156/116647.
- GojiWare: `include/baseline/games/vischeck.hpp` (own BVH over instance world AABBs +
  Moller-Trumbore, no Embree).  Wired as optional aim vischeck: `ui::Settings::vis_map` path ->
  `Runtime::tick_live_aim` loads the MVIS map and `aim::scene_from_snapshot` sets `Target.visible`
  from `!vischeck::Scene::occluded(camera_eye, head_bone)` (feeds `require_visible`).

