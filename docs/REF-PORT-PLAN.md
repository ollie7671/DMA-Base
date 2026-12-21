# ref -> GojiWare port plan (stolen features, priority order)

Ground rules
- GojiWare never runs ref: all logic/tables are copied into our source or read from the game
  with our own MemProcFS/FPGA backend.
- Sources for "lifting": ref payload DLL `ref\~<pid>.tmp` (128 MB native, no exports; copy in
  `%TEMP%\opencode\bones\ref_payload_new.dll`, Ghidra project `ghidra_ref_new`), the ref folder
  data files (`Chams\*.bin`, `maps\`, `Marathon Configs\`), ref's debug HTTP JSON captures
  (`ref-live-capture\*`) and live probing through MemProcFS.
- ref's payload is fully offline at runtime (DMA stack linked in); only the .NET launcher needs
  their servers. So everything below can be copied and run without them.
- Every offset below is live-verified on build 249798.26.12.10.2300 (PID 30116) unless marked
  open. Keep the update-recovery approach: descriptor rows/bases are live data, type ids are
  constants.

## Inventory of ref work (what exists to steal)

| area | in ref | where it lives | status in GojiWare |
|---|---|---|---|
| player skeleton + chain | PlayerArray slot +0x90 -> desc 0x80872 -> skeleton comp -> local bones (absolute) | code + snapshots | done (direct chain) |
| player names | heap name cluster (16 x 0x1C8, magic 0xBEEF, pid +0x20, UTF-8 name +0x30) + heap name sweep | code + `names.cache` | done (cluster, 0.5 s refresh); heap sweep fallback open |
| AI components / ESP | 5 poolB rows id 0x209087A..0x209087E (stride 0x20, mask 0xffffffff), def_id +0x04, schema +0x20, posoff +0x28, pos float4, schema health anchors | code + state AI records | done (box/name/HP, 1.9->per-schema heights) |
| AI names | (type_hash, def_id, name_hash) -> "UESC ..." | payload .rdata | done (def_id table) |
| AI skeletons | AI comp +0x4C pose handle -> SObject 0x80872 -> +0x4C skeleton handle -> 32-bone FK component | code (chams/skeleton) | **not yet - item #1** |
| dead / life state | life_raw=2, dead_streak>=5, dead_flagged; "skips.dead" in AI scan | code (AI slot scan) | open (#2), currently hp<=0.01 + 1 s expiry |
| player HP / shield / downed | per-player "player table" stat object (key 0x8000000000000000\|pid; anchor +0x1F88/+0x1E38/+0x1D58/+0x1968/+0x2098; downed +0x21860/+0x1FED0/...), found by heap stat-table scan (0x3800 chunks, dword 0x778 @ +0x6C8) | code + `/entities` health/shield/downed/downed_va | hardcoded 100 (#3) |
| loot / containers | master 0x150 pool entries -> item handle/type_hash/item_id/pool_kind/name/category/tier/is_item/opened/pos; `/loot` 419, `/unknown_containers` 519, world objects (turrets/claymore) | code + `/loot` `/unknown_containers` | not yet (#4) |
| player shell / backpack / weapon | shell_name, backpack_item_id/name, held_weapon_item/tier, holstered; `/entities` | code | not yet (#5) |
| names completeness | heap name sweep bands (ref resolved 34+ names across matches; cluster only holds 16) | code (`Name sweep`, `Cold name scan`) | open (#6) |
| chams | GPU skinning: mesh bind matrices, rig remap, 189 meshes/22 rigs + 357 weapons + cosmetic bodies | `Chams\marathon_chams_hd.bin`, `weapons_hd.bin`, code `FUN_1801758f0` | not yet (phase 3) |
| vischeck / LOS | TRC3 Embree vis maps per map; raycasts for visible-only ESP/aim | `maps\*.vis`, embree4.dll | not yet (phase 3) |
| doors / quests / birds / mines / turrets | `/doors` shapes/defs pool, `/quests` + `/quest_targets`, `/birds`, `/mine` etc | code + `marathon_doors.bin` | not yet (phase 2) |
| aim assist | bezier curves (ABCURVES.md), humanization, target lock, team check, FOV | code | GojiWare has own aim; borrow curve/humanization later |
| radar / maps | radar maps decoded from map data, FOV wedge | code + `maps\` | not yet (phase 4) |
| debug HTTP server | `/info /entities /ai /loot /skeletons ...` port 27183 | code | optional dev aid |

## Ordered port list

### 1. AI skeletons (FIRST)
Value: AI boxes currently have no bones; ref draws full AI skeletons with the same visual
contract as players.

Known chain (verified live 2026-12-20):
- AI component (from pool rows 0x209087A..E, same comp as the AI ESP fields):
  `comp + 0x4C` u32 = pose handle (e.g. 0x7DF98D46).
- pose handle -> desc row id `0x80872` (stride 0x150, mask 0) -> SObject:
  self handle +0x0C == pose handle; quaternion +0xC0; skeleton handle +0x4C
  (live: 0x1CF8038C, desc id 0x209087E - the AI component row - so the bone component
  shares the pool row family; resolve with the same back-pointer rule).
- bone component: countA +0x220 = 32, countB +0x250 = 32, bone records +0x260:
  0x20 bytes = [unit quat 4f][local xyz, w=1.0].
- Difference from players: player local bones are absolute rig-space positions
  (pelvis 0.92, head 1.59 etc). AI local xyz are small (0.0..0.5) => **parent-relative FK**,
  the bone hierarchy (parent index per bone) is required to accumulate world positions.
- World root = AI comp position (comp + posoff float4 z-0.5 = ground; x,z as given).

Where the parent table comes from:
- (a) ref chams rigs: `marathon_chams_hd.bin` holds 22 rigs (per-rig remap + `count x 0x30`
  bind matrices = model-space bind pose). Parent of bone i = the bind-pose bone whose
  position (bind matrix translation) is the closest plausible ancestor; validate by
  parent world position == child position - child local rotated.
- (b) ref's own `/skeletons` JSON joints (16 points per AI) from the 1900-match capture:
  ground truth to verify FK output (head top dz 1.52..1.72, spine/legs cluster) without
  live play.
- (c) possibly a parent array in the bone component itself; check nearby offsets
  (+0x2xx) before assuming FK.

Steps:
1. Parse `marathon_chams_hd.bin` rig records; extract bind matrices per rig.
2. Probe live a non-player skeleton component (32 bones): dump 0x260..0x260+32*0x20 and
   look for an int16 parent table nearby; if absent derive hierarchy from bind translations
   (for 32/42/46-vertex rigs seen: Recruit 32, Assault 42, Grenadier 46).
3. FK accumulate: world_i = root + qrot(SObject quat, local_chain) using the AI root; map
   bone indices to the 14-joint contract (pelvis/chest/neck/head/shoulders/elbows/hands/
   knees/feet) - derive the index mapping for the 32/42/46 bone rigs from the bind-pose
   height ordering (same method as the 26/30/40 player tables).
4. Feed `e.bones` (14 Vec3) with kind=AI so the existing skeleton painter/menu works; box
   height/head can then come from joints[3] like players.
5. Verify against ref `/skeletons` capture (joints for the 3 AI types) and live visual.

### 2. Dead / life state flag
- ref AI scan has skip reason "dead" and logs `life=2 streak=5`; JSON fields `life_raw`,
  `dead_streak`, `dead_flagged`, `life_resolved`.
- Open: the game offset of life_raw. Approach: probe an AI comp before/after death (health
  stays 1.00 at removal), diff comp/header/stat-block bytes; or find the ref code that logs
  "removed ... reason=dead" in FUN_180199cb0 (dec_ai_scan.c) and read the offset.
- Result: dead AI disappear instantly; optional "dead" style.

### 3. Player health / shield / downed (and real HP for players)
- ref "player table" stat object: heap object keyed `0x8000000000000000 | player_id`; health
  float normalized 0..1 at anchor (seen +0x1F88 / +0x1E38 / +0x1D58 / +0x1968 / +0x2098),
  shield at +? ; downed at anchor+downed (+0x21860 / +0x1FED0 / +0x200D0 / +0x1ED70 /
  +0x201D0); stat block signature: dword 0x778 at +0x6C8 of a 0x3800 chunk (Wide AI stat
  search); "reflected" key offset found by scan; candidates validated by health/shield ranges.
- Steps: live-probe the player table (we have example entity addresses from ref logs),
  map the table layout (key offset, health/shield/downed offsets, the "reflected" pointer),
  then port the chunk scan (budgeted, cached per player id) into GojiWare; e.health and
  shield for players; downed state.

### 4. Loot / containers / world objects
- ref `/loot` fields: handle, type_hash, item_id, pool_kind (9/13/19), name, category (0..4),
  tier, is_item, opened, pos; `/unknown_containers`: def_id, pool_kind, seen, pos.
- Source: master 0x150 pool (`RVA 0x34600F20` -> ptr, 0x2000 entries) + handle -> poolB
  component -> item fields; world objects (UESC Turret, Claymore Mine) are 0x180 records in
  the ref state vector (we saw them in the pool scan: entry name at +0x65).
- Steps: reverse the item component layout from a live probe (compare with `/loot` capture
  419 items), port item-name table (dump from ref `/loot` names or payload rdata), add Loot
  category in Visuals with icons optional.

### 5. Player shell / backpack / weapon (info lines)
- `/entities`: shell_name (Assassin/Thief/Vandal/...), backpack_item_id + name, held_weapon
  item/tier, holstered list, shell_icon (ref has icons/maps for shells and guns).
- We have player SObject + shell handles: probe fields (shell_pose_entity / shell_hull_entity
  in ref JSON correspond to handles in the player record), copy ref's name tables.

### 6. Name resolution completeness
- ref name sweep scans heap bands for name blocks (magic 0xBEEF prefix + pid/name) beyond
  the 16-entry cluster; cache grows to 34+ names across matches.
- Port: when an active slot's pid is not in the cluster, scan the known heap range for a
  0xBEEF magic qword in chunks (budgeted, once), extract pid/name -> cache.

### 7 (phase 2) Doors, quests, birds, turrets/mines lists
- `/doors`: pool ptr == master table ptr 0x1338AD9EE80, stride 0x150, shapes/defs from
  `marathon_doors.bin`; `/quests`/`/quest_targets`: global card/objective structures;
  birds = flock records; turret/claymore = the world-object records.

### 8 (phase 3) Vischeck (visibility)
- ref maps: TRC3 Embree `.vis` files; raycast from camera to entity; used for visible-only
  ESP/aim. Could start with a cheap 2D/angle heuristic if full Embree port is heavy.

### 9 (phase 3/4) Chams, radar, aim extras
- Chams: skinning via rig bins (FUN_1801758f0: out[i]=M_skel[remap[i]]*M_rig[i]*root, GPU
  upload). Heavy; optional.
- Radar maps: decode `maps\`.
- Aim: port ref's bezier/humanization curves into GojiWare's aim (ABCURVES.md already in
  repo docs).

## Execution approach per item
1. Probe live (GojiWare closed, FPGA free) or use capture JSON + Ghidra decompile to pin
   offsets/constants; validate with ref's JSON ground truth where available.
2. Implement in GojiWare (`include/baseline/games/...`); unit test with synthetic MapDriver
   where possible; ctest.
3. Live verify with GojiWare (status line counters), capture before/after if useful.
4. Commit + update this file / WORKLOG.
