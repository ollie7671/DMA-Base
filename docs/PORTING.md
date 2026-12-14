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

