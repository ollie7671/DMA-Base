# ref live state, pointers and debug structures (captured 2026-12-20)

While ref Universal is attached to Marathon (PID 30116, module base
`0x7FF6E6340000`, build `249798.26.12.10.2300.gol_retail.rc`) it exposes two
read-only views of everything it resolved. Both were copied out on
2026-12-20 while the game was being played:

1. **ref debug HTTP server** `http://127.0.0.1:27183` (logged by ref as
   `Debug HTTP server listening on http://127.0.0.1:27183`). 20 endpoints,
   no auth, JSON.  This is the decoded result of ref's work: players with
   names/health/shield/downed/shell/backpack/weapon, AI pool, loot, hulls,
   skeletons, doors, quests, modules and the target memory map.
2. **ref payload global state struct** read with `ReadProcessMemory` on the
   ref process (`~<pid>.tmp` module, base `0x7FFBA4000000`, size `0x7A30000`).
   Contains the resolved game anchors and ref's cached record vectors.

Capture script: `scripts/ref_live_capture.py` (HTTP + state, read-only).
Captures (workspace `..\ref-live-capture\`):

| folder | content |
|---|---|
| `2026-12-20-1846-full\` | HTTP snapshot in a lobby/outpost: 45 AI, 419 loot, 49 hulls (4 player), 289 doors, 519 unknown containers |
| `2026-12-20-1900-match\` | HTTP + state snapshot in a match: 4 players, 30 AI, 155 loot, 36 hulls, `ref_state.bin`, `capture_meta.json` |
| `2026-12-20-1855\` | HTTP + state while between matches (player_count 0) - anchors only |

The payload build at the time: `DLL compiled Dec 19 2026 20:50:44`
(file hash equals `ref\~169383796.tmp`; a copy for offline analysis was
imported into a fresh Ghidra project `ghidra_ref_new`, image base
`0x180000000`, so RVA = payload VA - base).

## 1. Payload state struct (ref process)

- payload module `~<pid>.tmp`, base `0x7FFBA4000000`, size `0x7A30000`
- **state RVA `0xCC2DF8`** (payload VA `0x7FFBA4CC2DF8`), live-modified block
  `0xCC2DF8..0xCD5CE8` (`0x12EF0` bytes)
- code refs to the state: `FUN_180041e80` (state data),
  `FUN_18003e200` (state+8).  Other state readers: `FUN_1801983e0`
  (name sweep), `FUN_1801b1e20` (health layout search), `FUN_1801a0690`
  (hull layout), `FUN_18002b2e0` (entity update, references
  "Resolving player names..." and "AI discovery"), `FUN_180121220`
  (overlay "TOTAL PLAYERS").

### Resolved game anchors (qwords in the state)

| state RVA | state off | value | meaning |
|---|---|---|---|
| `0xCC2F28` | `+0x130` | `0x7FF6E6340000` | game module base |
| `0xCC2F50` | `+0x158` | `0x7FF71B5280C4` | `base + 0x351E80C4` (unidentified: holds float 1.0 + flag bytes) |
| `0xCC2F60` | `+0x168` | `0x7FF71B2447C0` | `base + 0x34F047C0` **PlayerArray header** (reads: ptr `+8` = `0x1338A0DA600`, stride `0x370`, count `0x20`) |
| `0xCC2F68` | `+0x170` | `0x7FF71A940F28` | `base + 0x34600F28` master/roster header (`ptr +8` = `0x1338AD9EE80`, stride `0x150`, count `0x2000`; `+0x18` = `0x19B7` = 6583 = `ai_pool_count`) |
| `0xCC2F70` | `+0x178` | `0x7FF71A940F30` | master header `+0x10` (stride field) |
| `0xCC2F78` | `+0x180` | `0x7FF71A940F38` | master header `+0x18` (count field) |
| `0xCC2F80` | `+0x188` | `0x7FF71C8DB6B0` | `base + 0x3659B6B0` **handle pool global** (reads: pool `0x1327C26F000`, desc table = pool `+0x80`) |

Master table header `0x34600F28` live read:
`ptr=0x1338AD9EE80 stride=0x150 count=0x2000 (+0x18 0x19B7)`.
PlayerArray header `0x34F047C0` live read:
`{0x1338A0E1420, 0x1338A0DA600, 0x370, 0x20, 0x0F}`.

### Cached vectors in the state (begin/end/cap at state+off)

| state RVA | state off | stride | count (match 19:00) | label |
|---|---|---|---|---|
| `0xCC30F0` | `+0x2F8` | `0x370` | 32 | raw PlayerArray copy (32 slots; active rows had pose handle `+0x90`, plain float4 `+0x310`) |
| `0xCC3390` | `+0x598` | `0x180` | 30 | **AI entity records** (see layout below) |
| `0xCC3470` | `+0x678` | `0x180` | 11 | world objects (UESC Turret / Claymore Mine) |
| `0xCC4240` | `+0x448` | `0x150` | 5 | SObject / pose entities (0x150 pool entries) |
| `0xCC5778` | `+0x980` | `0x180` | 30 | AI records (duplicate buffer) |
| `0xCC5818` | `+0xA20` | `0x180` | 30 | AI records (duplicate buffer) |
| `0xCC5900` | `+0xB08` | `0x180` | 11 | world objects (duplicate buffer) |

Counts track the match: AI vector 46 records at 18:46 (45 AI seen), 21 at
18:58, 30 at 19:00.

### AI record (0x180 bytes) - live example `UESC Grenadier`

```
+0x00 f32 x, +0x04 f32 y, +0x08 f32 z, +0x0C f32 (unknown; 171.98)
+0x10 u32 handle     0x43F83756   == /ai "handle" == "Health layout found AI key=..."
+0x14 u32            0x0225180A   (flags/unused, same in all records seen)
+0x18 u32 type_hash  0x80A8E093   == /ai "type_hash" (all UESC share it)
+0x1C u32 def_id     0x80A97319   == /ai "def_id" (Grenadier; Recruit = 0x80A636E6)
+0x20 u32 name_hash  0x8D9CB3B4   == /ai "name_hash" (Recruit = 0xB924EAC8)
+0x24 char name[]    "UESC Grenadier\0"  (Recruit / Assault Trooper / Ghost / TOX Warden / Grenadier Cmdr / Ghost Cmdr)
     rest of the 0x180: float arrays (hull/vertex data; not decoded)
```

World object record (0x180): same vector shape; name string at `+0x65`
("UESC Turret", "Claymore Mine"), `+0x10` fields differ (e.g. `0x43214846`).
SObject entries (0x150): `+0x00` u32 handle (e.g. `0x56F89F32`), `+0x04`
`0x200`, `+0x08` ptr, `+0x10` ptr, ... (not decoded further).

## 2. ref debug HTTP server (127.0.0.1:27183)

Root lists: `/info /camera /entities /ai /loot /birds /unknown_containers
/doors /skeletons /player_list /quests /quest_targets /modules
/regions?vamin=..&vamax=..  /scanplain?p=HEX,..&vamin=..&vamax=..&ms=20
/read?va=0xADDR&size=N  /readrva?rva=0xRVA&size=N  /dump?va=0xADDR&size=N
/memsearch?pattern=HEX&vamin=0x..&vamax=0x..&max=N
/findmany?p=HEX,..(<=16)&vamin=..&vamax=..&max=N&ms=BUDGET`.

`/read` returns `{success,address,size,hex,ascii}`; `/readrva` adds module
base to the RVA (`/readrva?rva=0x34f047c0&size=0x20` returned the
PlayerArray header).  `/memsearch` searched the game heap
(`vamin=0x13200000000&vamax=0x13220000000`) for ASCII name strings and
found them in plain text.

### /info (19:00 match)

`connected true, pid 30116, module_base 0x7FF6E6340000,
pipeline_bootstrapped true, camera_valid true, camera_rva 0x389B43A0,
vp_rva 0x389B4460, fields {relation off 0x52, squad off 0x38, lifestate off
0x1D0, downed off 0x74 (source native_stance, field 0x2F247BFF, class
0x80803936, downed_tag 0x3997FB0E)}`
counters at 19:00: `player_count 4, animated_skeleton_count 36,
valid_player_count 4, local_player_count 1, names_cache_size 20,
ai_pool_count 6583, ai_slot_count 30, hull_slot_count 42,
ai_discovery_cursor 6583, ai_discovery_count 6583, ai_seen_count 30`.

At 18:46: `player_count 3, animated_skeleton_count 49, names_cache_size 9,
ai_slot_count 55, hull_slot_count 66, ai_seen_count 45`.

ref log self-check (same build): `PlayerArray baked, poolB baked, master
table baked, .data shift +0 | camera RVA 0x389B43A0 (baked), VP +0xC0 |
code end RVA 0x32D9FEBC | lanes player +0x100`.
Note: our own camera chain uses RVA `0x36AE5358` and VP `0x3526EF50`;
ref's `/info` reports `0x389B43A0` / `0x389B4460` - not reconciled yet.

### /entities and /player_list (identical schema)

Per player: `slot_index, is_local, valid, player_id, name, x, y, z,
health, shield, health_valid, shield_valid, downed, downed_valid,
downed_raw, downed_tag, downed_source, downed_va, tag_hash, pose_handle,
shell_type, shell_model_type, shell_schema_handle, shell_pose_entity,
shell_hull_entity, ability_def, ability_shell, ability_tactical,
ability_prime, shell_name, have_backpack, backpack_item_id,
backpack_tier, backpack_raw_tier, backpack_name, backpack_source,
held_weapon_item, held_weapon_tier, chams_weapon_tag, chams_weapon_bone,
holstered, have_skeleton, anim_valid_mask, anim_joint_count, update_age_s,
update_speed, xor_key, entity_root`.

Live 19:00 examples: `slot 10 Mr.Manatee (local) 0x67975D46, shell
Assassin, pose_handle 0x15F9824C, entity_root 0x1338A0DC860`;
`slot 11 D1ZZMO 0x979F2D55, shell Thief, health 1.0 shield 0.725`;
`slot 12 x WlZARD x 0xE9E5F5B4, shell Vandal`.  `entity_root` is the
PlayerArray slot row (`0x1338A0DA600 + slot*0x370`).  `pose_handle` is the
slot +0x90 pose handle used by GojiWare's direct chain; `shell_pose_entity`
is an SObject (`0x1338AEE....`); `shell_hull_entity` is the hull object.
`xor_key` is per-player (`0x8089AC427D46FC99` seen).

### /ai

`count` + list of `{handle, type_hash, def_id, name_hash, name, x, y, z,
distance, health, shield, health_valid, shield_valid, dead_flagged,
life_raw, dead_streak, life_resolved, last_seen_age_ms, have_skeleton,
anim_valid_mask, anim_joint_count}`.  Names seen: UESC Recruit (28),
UESC Assault Trooper (9), UESC Grenadier (5), UESC Ghost, UESC TOX Warden,
UESC Grenadier Cmdr.  `handle` equals the AI record +0x10 and the health
layout key (see below).  `health`/`shield` 1.0 for all 45 in the 18:46
snapshot.

### /skeletons

`count` + list of `{handle, schema_handle, type_id, vertex_count,
is_player, player_id, pose_entity, hull_entity, name, valid, valid_mask,
valid_joint_count, distance, joints}`; `joints` = 16 x [x,y,z] world
points.  Players: `schema_handle 0x80AA11ED, type_id 0x80AA0D7A,
vertex_count 26, is_player true, name`.  Non-players: e.g. `type_id
0x80A63676, vertex_count 32, hull_entity 0x1338D89FD40, name ""`.

### /loot and /unknown_containers

`/loot` (419 at 18:46, 155 at 19:00): `{handle, type_hash, item_id,
pool_kind, name, category, tier, is_item, opened, x, y, z, dist}`.
`pool_kind` 19 (208), 9 (206), 13 (5); categories 0..4; item names e.g.
"Anti-Virus Pack".
`/unknown_containers` (519..564): `{def_id, pool_kind, seen, x, y, z}`.

### /doors, /quests, /quest_targets, /modules, /regions, /camera

- `/doors`: `table true, shapes 90, defs 50, enabled true, sweep true,
  live 350, generation 581, map "outpost", pool "0x1338AD9EE80" (== master
  table ptr), stride 336 (0x150), count 289/564, sightings, leaves 350`.
- `/quests`: `{valid, status "Active contract", card_id, player_id,
  assignment, group, entry, title, profile, source_rva, age_ms, steps,
  assigned_cards}`.
- `/quest_targets`: `{card_id, map, interactable_count, objectives:[{card_id,
  assignment, id, text, hints, current, goal, map_allowed, markers,
  authored_sites}]}`.
- `/modules`: `{connected, modules:[{name, base}]}` - 204 entries (game
  loaded modules + `_data-0x13504ED0000.dll` style synthetic names).
- `/regions`: 1466 VAD entries `{start, end, private, image, committed,
  protection}`.
- `/camera`: `{valid, view[16 f32], projection[16 f32]}` - projection was
  all zero in the captures; view is row-major.

## 3. Health / downed layouts (ref log, current build)

- Player: `Health layout found player key=0x800000003DDA9551
  entity=0x1338BF64620 anchor=+0x1F88 downed=+0x21860 (player table)`.
  key = `0x8000000000000000 | player_id` (e.g. `0x67975D46` local).
  The entity is a per-player game object, **anchor varies per player**
  (`+0x1F88`, `+0x1E38`, `+0x1D58`, `+0x1968`, `+0x2098` seen); downed
  offset likewise (`+0x21860`, `+0x1FED0`, `+0x200D0`, `+0x1ED70`,
  `+0x201D0`).  "Player stat table failed its signature at entity ...:
  re-resolving" indicates the table is signature-validated.
- AI: `Health layout found AI key=0x51F7F1A3 entity=0x1338EBC2B90
  anchor=+0x1F18 downed=+0x0`; key = AI record +0x10 handle, entity =
  game-side AI entity VA; anchors `+0x1F18`, `+0x2278`, `+0x22D8` seen.
  "Wide AI stat search key=... entity=... chunks=... candidates=...
  chosen=+0x..." is the fallback search.
- `fields.downed`: `off 0x74, source native_stance, field 0x2F247BFF,
  class 0x80803936, downed_tag 0x3997FB0E`; `/entities` exposes
  `downed_va` (e.g. `0x1338ED54304`).

Not verified: whether these anchors are fixed per class or per instance
(the log shows different values for different players in the same match).

## 4. Player names - where ref gets them

ref does not read the colleague's `playerobj + 0x253A` field in this build
(no `0x253a` immediate in the payload).  Instead:

- ref loads a **name cluster** from the game heap: log `Loaded name cluster
  cache [0x13209931148..0x13209932A38]`.  The block at `0x13209931140`
  (`0a 00 00 00` then a 0x20-byte id/hash run `00 75 82 44 c8 3f ef be
  44 84 84 93 77 3d 34 10 ...`) carries the **plain ASCII name at
  block+0x30** (e.g. `0x13209931170` "Scrofula89"), followed by ptrs like
  `0x1339D....`.
- `/memsearch` for a name over `0x13200000000..0x13220000000` finds it in
  plain text (6 hits for one name, 13 for another), including a chat-style
  copy (`Name#7850', fireteam ...`).
- log: `Cold name scan ... hits, named`, `Name sweep %s [..] roster
  0x%llX ...`, `Resolved N player name(s); cache=N`; `names_cache_size`
  9..20.

So the name is available as plain text in the roster/name-cluster region
of the game heap; the roster matches by name hash.  The colleague's
`+0x253A` encrypted name (and `+0x7688`/`+0x77C0` handles) were not
located by ref; they remain open (verified only if we find the base
object).

## 4b. AI name table (hash -> display name, from /ai)

`/ai` resolves display names from `(type_hash, def_id, name_hash)`; the AI
name strings are **not** in game memory as plain text (heap/module
`/findmany` for "UESC Recruit"/"UESC Grenadier" returned 0 hits) - they are
baked into the ref payload `.rdata` (e.g. "UESC Recruit" at payload RVA
`0x3FF6C7`, "UESC Grenadier" at `0x4003D0`, "UESC Assault Trooper" at
`0x400448`, "Claymore Mine" at `0x3FE318`, "UESC Turret" at `0x3FF6FF`):

| type_hash | def_id | name_hash | name |
|---|---|---|---|
| 0x80A8E093 | 0x80A96705 | 0x4E379230 | UESC Assault Trooper |
| 0x80A8E093 | 0x0 | 0x60B8992D | UESC Ghost |
| 0x80A8E093 | 0x80A97319 | 0x8D9CB3B4 | UESC Grenadier |
| 0x80A8E093 | 0x80A96C46 | 0x2584C361 | UESC Grenadier Cmdr |
| 0x80A8E093 | 0x80A636E6 | 0xB924EAC8 | UESC Recruit |
| 0x80A8E093 | 0x0 | 0xB924EAC8 | UESC Recruit |
| 0x80A8E093 | 0x80AB0D66 | 0x9B7A8CFB | UESC TOX Warden |

("UESC Ghost Cmdr" also appears in the state AI vector, name_hash not
captured in `/ai`.)  For GojiWare the table can be embedded as a static
hash->name map, with the hash fallback shown if unknown.

## 4c. AI entity chain found through ref's poolB (live 2026-12-20 19:xx)

The `/ai` handle is a **poolB handle** and resolves:

- `handle 0x76F804AE` -> desc row `0x3C0` (row = (h>>13)&0x3FF), slot `0x4AE`,
  desc `{base 0x1338B342D00, stride 0x20, mask 0xFFFFFFFF, id 0x209087E}`;
  back-pointer -> **AI entity component** `0x1338DDE08F0` (same back-pointer
  rule as the skeleton descriptor).
- component `+0x04` = `def_id` (`0x80A97319` = UESC Grenadier, matches
  `/ai`), `+0x30` = `0x80A961F3`, `+0x34` = `0x80809FB7` (name/type hash?),
  `+0x1F18` = `0x3F800000` (1.0f = health, matches `/ai health 1.0`; the
  `/ai` "Health layout found AI ... anchor=+0x1F18" line).
- position floats around `component + 0x8F0` / `+0x910` / `+0xB20`
  (e.g. 109.108, 5.570, -10.004 vs `/ai` x=109.146 y=5.339 z=-10.5);
  the exact field and the anchor variants (+0x2278 / +0x22D8) are not pinned
  yet.
- Where the handle comes from: the **master-table pool** (`0x1338AD9EE80`,
  stride 0x150, 0x2000 entries) holds a 0x150 entry per pose/AI object; the
  AI handle sits at **entry + 0x4C** (hit for `0x76F804AE` at
  `0x1338AEB89EC` -> entry 3434 @ `0x1338AEB89A0`), type hash at entry+0x80
  (`0x80A8E093`), self handle at +0x0C, quat-like floats at +0xC0.  ref's
  `ai_pool_count 6583` == master header `+0x18` (`0x19B7`), so its AI
  discovery walks these 0x2000 pool entries (`ai_discovery_cursor`).
  This is the game-side AI source for GojiWare: master header RVA
  `0x34600F28` -> pool ptr; entry+0x4C handle -> desc id 0x209087E ->
  component -> def_id/health/position.

## 5. Reproduce

- `python scripts/ref_live_capture.py --out <dir>` while ref is attached
  (HTTP endpoints + state anchors/vectors + `ref_state.bin`).
- `/readrva?rva=0x3659b6b0&size=8` -> `0x1327C26F000`; descriptor table
  `pool + 0x80`; handle decode `row=(h>>13)&0x3FF`, `slot=h&0x1FFF`.
- Ghidra project `ghidra_ref_new` (payload imported from
  `ref\~169383796.tmp`), script `REFScan.java` for immediate constants,
  `REFRefs.java` for data refs, `DecompFile.java` for decompiles.
