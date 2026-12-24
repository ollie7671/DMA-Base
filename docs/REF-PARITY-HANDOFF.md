# Handoff — GojiWare <- ref parity work (2026-12-22)

Read this first in a new session. Repo root `C:\Users\ollie\OneDrive\Desktop\Marathon DMA\DMA-Base`.
Docs: `docs/REF-PARITY-MAP.md` (feature status), `docs/REF-PORT-PLAN.md` (ordered plan),
`docs/REF-LIVE-STATE.md`, `docs/MARATHON-OFFSETS.md`, `docs/WORKLOG.md` (full session log),
`docs/ref-ini-defaults.json` + `docs/ref-ini-keys.txt` (all 2869 ref settings -> UI checklist),
`docs/REF-PAYLOAD-ANCHORS.md`.

## State
- GojiWare is self-contained (MemProcFS/FPGA reader, own UI, no ref runtime). ref payload copy:
  `%TEMP%\opencode\bones\ref_payload_new.dll` + Ghidra project `%TEMP%\opencode\bones\ghidra_ref_new`
  + helper scripts in `%TEMP%\opencode\bones\ghidra_scripts` (REFStrInfo/REFRefs/REFScan/DecompFile/
  X8FindRefs/REFMemFind). Decompiled C files in `%TEMP%\opencode\bones\dec_*.c` (dec_lootdef.c,
  dec_lootlane.c, dec_lanefind.c, dec_loadout.c ...).
- Live ref HTTP captures (`ref-live-capture\2026-12-21-*`): match ground truth: entities (names,
  health 0..1, shield, downed, *_valid, player_id, slot_index), loot (handle, type_hash, item_id,
  pool_kind, name, category, tier, is_item, opened, x/y/z), ai (handle, type_hash, def_id,
  name_hash, name, health/shield valid), skeletons (handle, schema_handle, type_id,
  vertex_count, is_player, player_id, hull_entity, joints, valid_mask), unknown_containers,
  doors, quests, quest_targets, modules. `/` lists all endpoints.
- Colleague TSVs copied into `include/baseline/games/loot_names.hpp` (container_names 180,
  container_archetype_names 1614, container_archetype_candidates 13667, items_named 3731,
  npc_names 126); `loot_tables.hpp` has old payload loot_defs (352) + loot_items (3824).
- Single FPGA owner: ref and GojiWare can't read at once. Stop GojiWare (not game) to probe
  with `scripts/marathon_offsets.py` (`mo.V(mo.DEFAULT_SDK)`); restart GojiWare after. Never
  stop ref unless the user says so. Build: cmake --build build --config Release --target
  dma_base skeleton_tests visuals_tests aim_tests; copy build\Release\GojiWare.exe to
  ..\GojiWare-LATEST; ctest --test-dir build -C Release (18 tests).

## Done & live-verified
- Player/AI skeletons, AI ESP+names; team id slot+0x130; Team ESP; skip_friendly; skeleton
  colour swatch; ABCurves visualizer/strength link/prediction.
- Loot: lane discovery (cipher 0xD0 / stub 0xF0, 1.0f sentinel, KeyEval), 0x150 master pool
  records (kind +0x08 = 9/13/19, handle +0x4C); record+0xBC = item id for loose items;
  SObject+0xA8 archetype tag -> ref's own baked container type table (ref_container_tags.hpp, 351
  entries from payload .rdata RVA 0x387178: type_hash -> name/category/tier), then
  container_archetype_name / item_def_name / container_candidate_mode fallback (Container if
  unknown). Stale duplicate positions collapsed.
- Loot exact container names (2026-12-23, offline from live ref /loot): a loot handle's descriptor
  slot (desc=(h>>13)&0x3FF, idx=h&0x1FFF, the 0x20-stride component family) has dword0 =
  0xC000xxxx, constant per ref type_hash.  `ref_loot_type_keys.hpp` maps key -> ref /loot
  name/category/tier/is_item (23 keys harvested live, containers 1:1).  `item::resolve_type_keys`
  reads the key (budget 12 handles/tick, desc rows cached 2 s) and the publish step overrides the
  coarse record+0xA8 label; status shows `lootkey=<resolved>/<keys read> lootkr=<reads>`.
- Loot catalogue menu (2500 dedup groups, search/type/tier, per-item on/off, favourites with
  colour/size/style), configs page (auto-save toggle -> loot-config.json, named configs,
  share/import JSON).
- Player names: dynamic name-cluster sweep (0xBEEF magic, stride 0x1C8) with walk-back +
  window [desc_table-0x60000000, desc_table+0x08000000]; full-roster name sweep band
  [PlayerArray-0x20000000, PlayerArray+0x08000000].  Fast path: 4 observed desc_table deltas
  (0x0C6CD820, 0x323CDF40, 0x4BB3DF40, 0x18148DD40) probed once per anchor before the sweep;
  roster/dynamic sweeps capped at 8 x 128 KiB chunks/tick (ref 8 ms budget pattern).
- Auto-reattach to restarted game (MemProcDriver::reattach every 40 ticks, resets feed state).

Offline review (2026-12-23): stage budget counter + fairness guard, MVIS load 0.61 s + background thread, budgeted vischeck (4 rays/frame, 150 ms cache), no per-frame Settings copy, interp map pruned.  Done since last edit (offline, tests only): MVIS vischeck engine (vischeck.hpp, 19th ctest, real maps match ref log, optional aim vischeck via Settings::vis_map); shell/backpack/weapon Entity fields + badges/labels + shield bar + downed tag + AI icon badge + esp interpolation + world marker settings; ref native ESP icon names (ref_icons.hpp); editable ref settings mirror (REFOverrides + ref-overrides.json).  ref aimbot parity fields added to aim::Config (ignore_downed, ignore_fast, max_target_speed, reaction_ms, switch_delay_ms, Target.downed/speed).  Triggerbot parity added (aim/trigger.hpp, trigger_* defaults, live Scene evaluation, MAKCU click pulse, Aim page card).  Feed stage telemetry + optional stage budget added (stage_ms[5], stg=/deferred= status, feed_step stage_budget_ms; mandatory camera/array/direct/names stay each tick, optional AI/loot/components defer on overrun).  Still open offline: full async worker split (separate threads with double-buffered publish).  Still open live (Marathon): stat-table base validation, 0x8080A095 container edge, 0x80809912 NPC NameTag, shell/backpack/weapon reads, world object readers.
Done since last edit: fps cap parity (fps_cap_enabled + limit 30..360, Display toggle); crosshair overlay (crosshair_* defaults, overlay draw in draw_entities, World tab card, tests); ref radar style parity (shape/rotation/grid/rings/max entities/show_ai/show_team/edge clamp/colours, World tab card; visuals::Settings + tests); ref container type table (351 entries); loot mark-searched (opened).

## Open (next steps, in order)
1. Container exact names: SObject+0x4C pose handle -> linked list of 0x20-byte edge records in
   pool row 0x3C1 (id 0x209087D): dword[4]=owner pose handle, dword[5]=next edge, dword[6]=edge
   class. Class 0x8080A095 edge reached for Trunk (a8=0x80B0B5F8). Child whose first DWORD is
   nameDefTag (candidate tags for 0x80B0B5F8: 0x80A82A15 Trunk, 0x80AEE7BD Coffer, 0x80B06546
   Arms Locker...). Edge d1/d2 are not pool handles; nameDefTag-tagged component-like objects
   found at heap: [0,0,0,0, nameDefTag, classHash(0x808035B7/0x8080BA71/0x80802975), size...].
   Then container_pair_name(def, tag), drop +0xBC guess entirely.  `opened`: ref's opened is
   ref's own searched state (FUN_18018a670), not a game flag - ported as item::mark_searched +
   Runtime::request_mark_searched + Visuals > World button (hide_opened already hides them).
2. Player stat table (health/shield/downed/alive + dead entity hiding): ref exact layout decoded
   from FUN_180184050 (docs/REF-PAYLOAD-ANCHORS.md "Stat table"): 9 windows 0x2F00+0x3000k (0x4000 B),
   header [1,0,0xE00,0] + 4x 0xFFFFFFFF at +0x30 + 48-byte template @RVA 0x4A1260 at +0x40,
   health at stat_off+0x770, shield at stat_off+0x850, range [-0.001,1.001].  Implemented in
   ref_core::find_stat_table / scan_stat_window (tested) and wired budgeted into
   direct_skeleton::ensure_stats (3 windows/tick over candidate bases: pose SObject, pose component,
   skeleton raw entry; health*100 -> Entity.health, shield -> Entity.shield; health 0 hides player).
   Live validation pending (Marathon not running); downed/alive (FUN_1801b1e20 0x778@+0x6C8) still open.
3. NPC names via edge class 0x80809912 -> NameTag comp (class 0x80805C1F, selfHandle +0x2C) ->
   name key +0x3C -> npc_names.tsv. Also AI def "Tick Queen" 0x80A97490 seen live.
4. Player shell/backpack/weapon, doors/quests/birds/mines/turrets, radar maps, vischeck
   (Embree .vis), chams bins, aimbot/triggerbot parity, combat hides, hide-in-menus/behind-UI/
   FPS cap, and mirroring all 2869 ref settings in our UI.

## Gotchas
- VMM read of 2 MiB in one GojiWare scatter Read silently failed -> use <=128-256 KiB chunks.
- Direct skeleton chain occasionally rejects all (dir=0/N) -> players fall back to synthetic
  mannequin bones (misaligned); check st.direct.drej / list_ptr state; direct live status line
  in %TEMP%\goji-debug.txt (cam, arr, dir, names, loot, lootlane, lootdef, lootunk, feedms).
- 128-bit float position lanes: decrypt = XOR 16 bytes with 64-bit key repeated; w==1.0f check.
- Old payload loot_defs (352) does NOT contain live def hashes (ref logs "unnamed for now"
  too); live names come from colleague TSVs / item ids.
