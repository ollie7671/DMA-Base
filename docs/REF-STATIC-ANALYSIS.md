# ref static analysis: what we know, what we want, why 1:1 is hard, how to speed it up

All facts from local files (no game/ref running needed):
- `ref\ref Universal.exe` 76,023,574 B, x86-64 native PE, 9 sections (.text 6.4 MiB, .rsrc 1.3 MiB),
  imports KERNEL32/ADVAPI32/ole32/OLEAUT32/USER32/SHELL32 + CRT; embedded single-file-style
  payload metadata strings (`PayloadMetadata`, `MinPayload`, `MaxPayload`, `PayloadCrypto`) -> launcher
  (license/update host, unpacks/loads the payload, side-load file `~<pid>.tmp`).
- extracted payload `%TEMP%\opencode\bones\ref_payload_new.dll` 128,030,720 B, x86-64 DLL, 7 sections:
  .rsrc 114.3 MiB (!), .rdata 8.2 MiB, .text 3.6 MiB, .data 1.6 MiB, .pdata 0x22704 (≈11.7k
  RUNTIME_FUNCTION entries), .reloc 77 KiB, .fptable. 43,318 ASCII strings (>=8).
  Imports: embree4.dll, USER32, ADVAPI32, SETUPAPI, WINMM, OPENGL32, ole32, gdiplus, MSIMG32,
  WINHTTP, KERNEL32, GDI32, SHELL32, VERSION, dbghelp, WS2_32, IMM32. No vmm/leechcore imports ->
  DMA stack (vmm.dll, leechcore.dll, FTD3XX, unicorn, tbb) loaded dynamically (string hits:
  leechcore x14, vmm.dll x4, FTD3XX x7, unicorn x13, embree x12). Payload has its own debug HTTP
  server (port 27183), its own DMA scatter workers and its own ImGui UI (strings: "Show Loot",
  presets, colours, 2869 settings in `ref\Marathon Configs\Marathon.ini`).
- Data assets on disk outside payload: `ref\Chams\marathon_chams_hd.bin` 71 MB,
  `marathon_chams_weapons_hd.bin` 37 MB, `ref\maps\*.vis` (Embree TRC3 per map), icons/HeroIcons.

## What we know vs what we want (gap)
Implemented & live-verified: PlayerArray + direct skeleton chain (26/30/40 rigs -> 14 joints),
AI ESP + AI skeletons + AI names (ref def-id table, + Tick Queen), Team id (slot +0x130) / Team ESP,
Server player list, aimbot (own controller + ABCurves), visual UI, loot catalogue + configs.
Partial: names (dynamic cluster sweep + roster band sweep; full-roster results noisy), loot
(lane 0xD0/0xF0 + kind 9/13/19 records + handle +0x4C; names via archetype tables/candidate mode,
not exact), dead/hide (AI hp<=0.01 only; players no health).
Missing (ref parity): exact container names (0x8080A095 edge child nameDefTag), opened flag,
player stat table (health/shield/downed/alive; anchor+0x1F88 family, dword 0x778@+0x6C8), NPC
NameTags (edge 0x80809912 -> class 0x80805C1F selfHandle+0x2C -> key+0x3C -> npc_names),
shell/backpack/weapon, doors/quests/birds/mines/turrets, radar maps, vischeck (Embree .vis),
chams (mesh bins + skinning), triggerbot/aimbot parity, combat hides, hide-in-menus/outside/
behind-UI/FPS cap, and mirroring 2,869 ini settings into UI.

## Why a 1:1 port is not trivial (root causes)
1. Payload is a statically-linked, heavily optimized/obfuscated C++ binary: median functions
   huge (FUN_1801a4990 = 111 KB decompiled), inlined templates/containers flattened by MSVC O2,
   no RTTI/symbol names; globals are anonymous. Reading = manual dataflow archaeology.
2. ref is not "offsets"; it is a runtime self-healing system: anchors located by .text
   signatures (PlayerArray 0x34F047C0 sig, poolB 0x3659B6B0 sig, camera 0x36AE5358, master
   0x34600F20), descriptor rows re-read from handle pool, encrypted position lanes re-found
   by 1.0f sentinel (cipher 0xD0/stub 0xF0 in latest session), name cluster + name sweep,
   stat-table 0x3800-chunk signature (dword 0x778 @+0x6C8), etc. Port must copy finders AND
   validators, not constants; layout changes each patch/session (heap bases random).
3. Game data is ECS/component-graph heavy: handles -> descriptor rows -> 0x20-byte edge pools
   (rows 0x3C0..0x3C4) -> components keyed by 32-bit class hashes (0x8080A095 containers name tag,
   0x80809912 NPC edge, 0x80805C1F NameTag); structs often dynamic-laid-out (fields found by
   scanning offsets). Our component-graph edge walker doesn't exist yet.
4. Baked tables are massive and version-bound: type/def hashes (AI/loot/items/names/doors/
   rig layouts) come from game packages; our 352-entry loot_defs table is from an older payload
   and doesn't even contain live def hashes; colleague TSVs cover part. Need table extraction,
   not reverse-engineering each name.
5. ref architecture = 3 parts: native launcher (license/update, loads ~<pid>.tmp payload), the
   128 MB payload (all logic + its own ImGui UI + HTTP debug server), and external data assets
   (71+37 MB chams bins, per-map .vis Embree files, icons, 2,869-key ini). "Copy the file"
   only gets you as-is ref; changing UI means hooking its ImGui or rewriting.
6. Different runtime constraints on our side: single-owner FPGA (ref and GojiWare cannot read at
   the same time), MemProcFS scatter limits (2 MiB single Read silently fails -> 128 KiB chunks),
   our feed is synchronous in one thread (adds sweep cost directly to ESP frame time: 12 MiB/tick
   sweep -> 900 ms tick; 1 MiB/tick -> smooth but slow to finish), game state changes every
   few minutes (lobby/outpost/match) and heap randomization resets anchors each restart.
7. UI/feature surface: ref has 2,869 settings (colours per weapon/category, keys, vischeck,
   chams, radar, etc.); ours is hand-built per control. Mirroring all = boilerplate codegen.
8. Testing loop: each live probe needs GojiWare stopped, game in right state, memory dump;
   expensive. Offline ground truth exists only as HTTP snapshot JSON (we captured 5) and payload.

## How to optimize (bulk port plan)
A. Build a reusable "ref core" in GojiWare (one header library): handle-pool resolver, descriptor
   cache, scatter reader with 128 KiB chunking + phase budgets, .text signature scanner (find
   anchors), sentinel-based structure validators (position lane, stat-table signature, name
   cluster), component-graph edge walker (rows 0x3C0..0x3C4, dword[4]=owner, [5]=next, [6]=class).
   Every feature then becomes a 100-line consumer.
B. Automate table extraction from the payload: scan .data/.rdata for sorted {u32 key, ptr,
   meta} arrays and string tables (already done for loot_defs/items/AI names/rig tables;
   extend to doors, NPCs, items_named, container_names/candidates, ability/weapon names, icons).
   Generate headers + tests automatically (like loot_tables.hpp / loot_names.hpp).
C. Auto-extract ref's re-find logic: grep payload strings for self-check messages (`moved`,
   `re-found`, `sentinel`, `layout found`) -> they name the validators; decompile those handful
   of functions once and copy the finder logic into A.
D. Offline replay harness: feed our readers from ref HTTP JSON snapshots (we have 5 captures
   including match entities/loot/ai/skeletons) instead of live memory -> unit tests per feature
   without FPGA/stop-ref. One live snapshot per feature to validate the chain.
E. UI/INI parity by codegen: `docs\ref-ini-defaults.json` (2869 key-values) -> generate GojiWare
   settings structs + menu groups 1:1 (tabs: ESP/AI/Loot/Radar/Aim/Trigger/Chams/Colours/Keys/
   Vis/Menu), preserving ref names and defaults; manual polish only for grouping.
F. Do features in dependency order: ECS core -> stat table (health/shield/downed/alive + dead
   hide) -> nameDefTag edge exact container names + opened -> NPC NameTags -> shell/backpack/
   weapon -> doors/quests/birds/turrets -> radar maps -> vischeck Embree -> chams (mesh bins) ->
   aimbot/triggerbot parity + combat/menu hides/FPS cap.
G. Hybrid fallback: run ref as-is offline for unported features while GojiWare covers ported ones
   (remember single FPGA owner: only one live at a time). Editing ref's UI = hook its ImGui
   (statically linked; intercept its draw/window proc) or ini colours only; it is possible but
   not simpler than porting; the 128 MB payload still needs the launcher/side-load mechanism
   (`~<pid>.tmp` side-load observed, launcher is a native/MSVC host with payload metadata).
