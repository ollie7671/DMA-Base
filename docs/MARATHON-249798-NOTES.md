# Marathon live build 249798 — findings, dead ends, next anchors

Session date: 2026-12-16/17. Live build `249798.26.12.10.2300.gol_retail.rc`,
PID 21520, module base `0x7FF72D360000` (ASLR), image size `0x3ACEF000`.
All reads via MemProcFS `VMMDLL_MemReadEx` (read-only). The old captured PE
(249529) and the ref logs are stale.

## Verified

### Camera chain (works)
- Static root RVA `0x36AE5358` -> `[+0x10]` -> `[+0x8]` -> camera object.
- View matrix `+0x10` (64 B), projection `+0x50` (64 B), position `+0xBE0`
  (`vec3f32`). Same field layout as 249529; root moved +0x10 only.
- Both projection variants appear live: `0.827/1.471` and `0.791/1.391`.
- Player ground point = camera XY with Z - 1.5.
- Root slot is transient: cached MemProcFS reads give a valid camera; reads 0
  outside the lobby / intermittently; fresh NOCACHE reads of the slot return
  0 or varying garbage and must be retried/validated.

### Current-build anchors (strongest)
- **`HANDLE_POOL` global RVA `0x3659B6B0`** -> object `0x1BAC959F000` (tables of
  0x40-byte records with module pointers and IDs). Confirmed by the handle
  resolver in the decrypt stub below (loads this global, masks handle `0x1fff`,
  `imul`, table lookup).
- **Decrypt stub `0x2FF3F630`..`0x2FF3F6DE`**: resolves a handle to an object,
  then reads a 16-byte encrypted block at `[0x34600F28] + rcx + 0x110`
  (key id at block+0x24), calls the per-block key function, `vpxor` + blend masks
  (`vandps/vandnps/vorps`), stores decrypted 16 bytes. Same XOR scheme as the
  March 2026 public reversal.
- Second variant at `0x31B6D04D`: same stub but `add rdx, 0xB00` (another
  encrypted field).
- **`0x34600F28`** -> pointer `0x1BBE22CEE80`, then fields `0x150, 0x2000, 0x1377...`
  (live container/header used as base for encrypted blocks). Not yet identified.

### Public reversal reference (Mar-Apr 2026, older builds — offsets stale, concepts good)
- Globals: `MainManager 0x35E8EA98`, `WorldContext 0x346D8000`,
  `ViewProjMatrix 0x379A33A0`, `PlayerArray 0x343EF840`, `GameSyncMgr 0x3846AF58`;
  container `{ptr, ptr, stride, count}` (DatumArray).
- Entity: valid-checks `+0x88/+0xB8` = `0xFFFFFFFF`, XOR-encrypted position
  `+0xF0` with key at `+0x108`, unencrypted `Position +0x2C0`,
  `PrevPosition +0x2E0`, alive `+0x351`, team `0x4A/0x50/0x52/0x120`,
  `PlayerStride 0x360`, `LocalPlayer 0x4A`.
- April post: actors have an `sobject`; `sobject+0x4C` is a handle to a component
  accessor list; player names are inside a ~0x10000 "player data" object with a
  32-slot array; positions are XOR-encrypted; player data can be reached from
  code around the `vpxor` decrypt path.

## Dead ends (do not repeat)
- **Positions are not plain `vec3` in persistent heap.** Only copies exist in
  per-frame render/scratch pools: `0x1bd42f40000` (64 MB), `0x1bd38f40000`
  (32 MB), `0x1bd47000000`+, `0x964f...`/`0x965...` record pools, particle
  records at `0x1bddd47...`. No incoming pointers to the 64 MB pool exist in
  snapshot-readable memory; 162 pointers into the 32 MB pool come from
  descriptor/chunk arrays, not actor lists.
- **Plain name strings**: "Mr.Manatee" only in Steamworks persona tables
  (`k_EMsg...` / `STEAMINVENTORY_INTERFACE_V003` area). Game names are ciphered.
- **ref log values**: keys `0x80000000xxxxxxxx`, "hull" ids, health anchors
  (`+0x1968`, `+0x1F18`, ...), "player table" phrases are from another tool and
  earlier builds — not usable signatures.
- **March 2026 globals are stale**: old `PlayerArray`/`MainManager`/`WorldContext`
  RVAs read zero or entropy; old entity layout gave only false positives;
  D2 AOB signatures mostly do not match; a `PLAYERS`-sig match resolved to an
  encoded block, not a pointer.
- **`.data` manager survey**: `.data`-referenced objects are config blobs
  (`Blocklist ... LMEMP`), lookup caches and generic containers.
- **32-slot pointer-table scan (7,221 hits)**: generic engine tables; checked
  `0x965d1ed790` (float sample blocks) and `0x1bac2a41c88` (Steam API name
  strings) — not player data.
- **`0x80000000...` tag clusters (254k hits)**: engine tag/handle tables,
  text blobs, GPU data; none showed a 12-slot player table.
- **Other tools on disk** (Rie Enhanced DMA Dec 13 logs/config, Polarity config,
  MyDmaFramework CS2 config, Duck DMA tool): settings/logs only, no offsets;
  packed EXEs contain no plaintext offset strings.

## What was done wrong (lessons)
1. Trusted ref log numbers/patterns instead of fresh-build evidence.
2. Assumed persistent entities store plain `vec3` positions — they are XOR
   encrypted; plain copies live only in render pools.
3. Assumed player names would be plain strings in game memory.
4. Assumed count/pointer-array shape in `.data` without knowing the build's
   container layout.
5. Used `p.memory.read` with large chunks: MemProcFS fails whole reads when a
   page is invalid, silently skipping GBs. Use 4 KB page-granular batched reads
   (salvage) to recover ~4 GB readable.
6. Treated NOCACHE reads of the camera root slot as reliable.
7. Ran broad heuristic scans (pointer tables, key clusters, raw float scans)
   without a ground-truth value/anchor to verify against — produced huge noisy
   candidate lists. Anchor on a *known field value* (camera positions, handle
   pool resolution, decrypted block) and verify before believing.
8. Trusted AOB signature hits without checking what the resolved global
   contains.
9. Assumed old forum offsets transfer between patches without re-validation.

## Handle pool + decrypt stub follow-up (same session)

- `HANDLE_POOL` global `0x3659B6B0` -> pool object `0x1BAC959F000`.
  - `[pool+0x00]` = `pool+0x80` (descriptor table); `[pool+0x20]` = same,
    `[pool+0x28]` = 3, `[pool+0x08]`/`[pool+0x30]` = `0x1BAC961B080`.
  - Descriptor table entries are 0x40 bytes: `base ptr @+0x08`,
    `stride (u32) @+0x30`, `hi/key (i32) @+0x34`, `id (u32) @+0x38`,
    module/vtable ptrs and heap ptrs at `+0x10..+0x28`.
  - **103 descriptors** parsed. Stride histogram: 8 (x21), 24 (x12), 64 (x10),
    96 (x10), 16 (x9), 48 (x5), 40 (x4), 32 (x3), 320 (x2), 12 (x2),
    112 (x2), 704 (x2), plus single stride values including `0x2c0`.
  - Handle resolution (from decrypt stub): index = handle & 0x1fff,
    object = descriptor.base + index * descriptor.stride; descriptor index
    derived from higher handle bits (`and 0xffc0000; shl 6`); one extra
    xor-mask with `descriptor.hi` (u32 sign-extended) & `[object+8]`.
- Decrypt stub `0x2FF3F630..0x2FF3F6DE` resolves a handle via the pool, then
  reads the 16-byte basket at `[0x34600F28] + rcx + 0x110` (key id `+0x24`),
  calls the key function (`lea rax,[r15+rcx]`), `vpxor` with broadcast key,
  mask/blend (`0x32dc6700`, `0x32dc66f0`, `0x32dc6910`), stores 16 decrypted
  bytes at `[rdi]`. Second variant at `0x31B6D04D` uses `add rdx, 0xB00`.
- `0x34600F28` -> `0x1BBE22CEE80`, fields `0x150, 0x2000, 0x1377, 0x150` —
  base structure for the encrypted-block accessor; not yet identified.
- Descriptor `id 0x4000109` = stride `0x2C0`, base `0x1BADAEE0F00`:
  - first 40 slots all populated/non-zero; slot 0 fields: floats at `+0x20`
    (`1.0, 1.0, 0.216, 1.0, 0.3`), tagged values `0x80AA0F03/0x80AA0EFB` at
    `+0x200`, counters 29492/306, float 30.0, sizes 2512/1488/928, heap ptr
    `+0x2A0` -> `0x1BAD5161DD0`; `+0x288` large floats (~1e7).
  - some slots have floats at `+0x100` of 99/100/125/120 (max-health-like), but
    the pool is large/generic; **not confirmed as players yet**.

## Next steps
- Parse the `HANDLE_POOL` (`0x3659B6B0` -> `0x1BAC959F000`): enumerate live
  handles/objects, look for `sobject` layouts (accessor handle at `+0x4C`),
  encrypted position blocks (`[0x34600F28]+0x110` and `+0xB00`), and the
  ~0x10000 player-data object with a 32-slot array.
- Identify the `0x34600F28` container (pointer `0x1BBE22CEE80`, fields
  `0x150/0x2000/0x1377`).
- Verify any candidate by reading known values (camera position, player count
  12/11/8 transitions, health handles) via MemProcFS only.
