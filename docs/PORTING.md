# Porting to another game

## What carries over unchanged

DMA lifecycle/batching, byte-count validation, telemetry, immutable snapshot
publication, the MAKCU input abstraction, and rendering of normalized entities.

## What must be established per game/build

| Item | Required evidence |
|---|---|
| Executable and module | Exact process/module names; tested main-menu attachment |
| Global roots | Module-relative RVA, pointer versus inline value, build/source/hash |
| Entity source | A verified loaded-entity collection and its count/stride/layout |
| Identity | Serial or generation strategy for destroyed/recycled addresses |
| Metadata | Class/name decoding, health/team types, ownership semantics |
| Position | Float versus double, relative versus world coordinates, hierarchy |
| Camera | Projection convention, handedness, aspect ratio, viewport and origin |
| Units | World units per meter and correct model/capsule dimensions |
| Streaming | Entry/removal behavior and what is actually loaded client-side |

The flat-record adapter is a worked example, not a universal engine SDK.

## Exact example layout

- `module_base + globals.root_pointer_rva` contains a 64-bit pointer to a root.
- At `root + members.root.array_data` is a 64-bit pointer to contiguous records.
- At `root + members.root.array_count` is a signed 32-bit count.
- At `root + members.root.view_projection` is a 64-byte array of 16 floats,
  row-major with `clip = M * [x,y,z,1]`.
- Each record has configured stride. Position is three little-endian doubles
  at `record.position_f64x3`; health is one little-endian float at
  `record.health_f32`. Up is +Z. No name, class, or team is decoded.

If your game uses this exact layout, supply a profile. Otherwise implement
`GameAdapter::sample` and `reset`, producing the same Snapshot type. Add a loader
branch for the new adapter id. Do not reinterpret unrelated structures just to
make their offsets fit the example.

## Chained-records-v1 layout

Use `adapter: "chained-records-v1"` for pointer-chain layouts. A root is a
module-relative RVA whose address holds a pointer to the first object. Each hop
reads a pointer at `object + hop`; field offsets are relative to the final
object. See `profiles/marathon.template.json` for a schema example.

- `camera.root_rva` / `hops`: resolve to the camera entry. `view_offset` and
  `projection_offset` read two 64-byte float32 row-major matrices (one 128-byte
  read when adjacent). The convention matches Camera alignment: row-vector
  `world * view * projection`, rigid view, perspective looking down -Z, depth
  0..1. The adapter converts the pair into Snapshot's column-vector matrix.
- `world.root_rva` / `hops`: resolve to the object holding the entity array.
  `array_data` and `array_count` are offsets of a u64 data pointer and i32 count.
  `array_storage: "pointers"` treats data as pointer entries with `array_stride`
  (at least 8); `"inline"` treats data as contiguous records with `array_stride`.
- `position`: optional `pointer_offset` reads a component pointer at
  `actor + pointer_offset` (for example AActor::RootComponent); `offset` is then
  relative to that component (or the actor when omitted). `type` is `f32x3` or
  `f64x3`. The snapshot renders +Z as up and derives the head from `head_height`.
- `health`: optional; same field form with scalar `f32` or `f64`. When omitted or
  unreadable/non-finite, published health defaults to 100.
- `limits.max_entities` caps published entities; `limits.max_scan` (default 4096)
  caps scanned array entries. A count above `max_scan` fails the snapshot instead
  of silently truncating. Exceeding `max_entities` marks the status as capped.
- Every sample re-resolves both chains. Dependent hops use separate batches; the
  Backend retains one scatter handle. Per-actor pointer/position/health read
  failures skip only that actor; camera, world or array-header failures clear
  entities. Entity identity is the actor/record address and is not stable across
  object recycling or respawns.

Marathon 249529 candidate (`profiles/marathon.template.json`) records the
suspected camera chain `0x36AE5348 -> +0x10 -> +0x8`, view `+0x10`, projection
`+0x50`. Entity fields are unset and `ready` remains `false`; validate the camera
with Diagnostics > Camera alignment and discover entity offsets with Memory
inspection before enabling live sampling.

## Bring-up sequence

1. Record executable build, dump source/date and file hashes. Keep old values in
   reference data; never silently mix globals from one build with another.
2. Connect device, locate process/module, verify a small known read.
3. Validate root pointers and counts without assuming a world exists in menus.
4. Compare discovery against a controlled scene with a known entity count.
5. Verify position/camera values while standing still, turning and moving.
6. Test partial reads, world transitions, actor removal and reconnect behavior.
7. Measure first discovery, refresh latency and batch timing before tuning.
8. Integrate input only after the render-only path is stable. MAKCU accepts
   relative mouse units; projected pixel error is not automatically a calibrated
   mouse delta. Sensitivity/FOV mappings belong to a separate per-game controller.

## ASA carry-over

`reference/asa-historical.json` preserves globals and selected member offsets
from the saved Native 3.5 catalog. It is not a live profile and cannot be loaded
by the sample. It does not establish current compatibility.

Earlier work compared 38,262 comparable member offsets between a saved DumpSpace
dataset and uploaded assertions, with no differences. Several globals differed.
That was a historical static comparison, not live verification. Matching object
layouts do not locate entities or establish complete discovery.

World Partition cell/hash members are investigation leads. Seeing static scenery
in level arrays does not itself prove the arrays exclude gameplay actors.
For UE5, validate traversal, loaded levels, class filtering and rejection reasons
before introducing a different entity source. FName layout and object-item stride
must be confirmed for the actual build; they are not universal constants.

