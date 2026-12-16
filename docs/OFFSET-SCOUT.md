# Offset Scout — read-only offset discovery with MemProcFS

`offset_scout.exe` is a read-only command-line helper for finding the game
offsets GojiWare needs. Every command only issues memory reads through
MemProcFS (`VMMDLL_MemReadEx`); it never writes to the target process, injects
code or sends input. It is built only when `BASELINE_WITH_MEMPROCFS=ON` (the
Windows CI package includes it).

## Building

CI already does this with pinned official headers:

```bat
python scripts\fetch-memprocfs-headers.py build-sdk\memprocfs
cmake -S . -B build -A x64 -DBASELINE_WITH_MEMPROCFS=ON -DMEMPROCFS_INCLUDE_DIR=%CD%\build-sdk\memprocfs
cmake --build build --config Release
```

That produces `build\Release\offset_scout.exe` (and `GojiWare.exe`,
`dma_probe.exe`). The tool loads `vmm.dll` at runtime from the MemProcFS folder
you pass as `<runtime>`; no DLLs are bundled.

## Commands

Single-shot form (initializes MemProcFS once per command):

```
offset_scout.exe discover <runtime> <process> <module> [--profile file] [options]
offset_scout.exe verify   <runtime> <process> <module> <profile>
offset_scout.exe info     <runtime> <process> <module>
offset_scout.exe regions  <runtime> <process> <module> [all|heap|private|image|stack]
offset_scout.exe chain    <runtime> <process> <module> <addr> <hops|-> [field=0] [type=u64]
offset_scout.exe watch    <runtime> <process> <module> <addr> <hops|-> [field=0] [type=u64] [count=10] [interval_ms=250]
offset_scout.exe strings  <runtime> <process> <module> <addr> <size> [min_len=4]
offset_scout.exe dump     <runtime> <process> <module> <addr> [size=0x100] [--save file]
offset_scout.exe dumpmodule <runtime> <process> <module> <out-file>
offset_scout.exe scan     <runtime> <process> <module> <range> <type> <value> [tolerance=0]
offset_scout.exe ptrscan  <runtime> <process> <module> <range> <lo> <hi> [align=8]
offset_scout.exe findptr  <runtime> <process> <module> <range> <target> [max_delta=0x1000] [max_hits=256]
offset_scout.exe diff     <a.bin> <b.bin> [width=8] [align=4] [max=200]
```

Session form (MemProcFS initialized once; commands omit the runtime/process/module):

```
offset_scout.exe session <runtime> <process> <module> [script-file]
```

Each line is one command (`info`, `regions`, `chain`, `watch`, `strings`, `dump`,
`dumpmodule`, `scan`, `ptrscan`, `findptr`, `verify`, `prompt`, `diff`, `help`,
`quit`); `#` starts a comment. Without a script file the session reads stdin. Errors are
reported per line and do not stop the rest of the script. `prompt <text>` prints
your text and waits for Enter (useful in script files to pace commands on the
DMA PC). Example script:

```
# verify camera candidate, then dump a region
info
chain rva:0x36AE5348 0x10,0x8 0x10 mat4f32
chain rva:0x36AE5348 0x10,0x8 0x50 mat4f32
chain rva:0x36AE5348 0x10,0x8 0xBE0 vec3f32
regions heap
```

- `<addr>`, `<lo>`, `<hi>`, `<field>` accept `rva:0x...` or `+0x...`
  (module-relative), or `0x...` (absolute). `<hop>` values are plain offsets.
- `chain` follows the same chain convention as the `chained-records-v1` adapter:
  read the pointer stored at `<addr>` to get the first object, then for each hop
  read the pointer at `object + hop`; finally add `field` once for the typed read.
  With `-` as hops, `<addr>` is treated as the object directly (no dereference).
  Types: `u8 u16 u32 u64 f32 f64 ptr vec3f32 vec3f64 mat4f32 bytes:N`.
- `watch <addr> <hops|-> [field] [type] [count] [interval_ms]` resolves the chain
  once, then reads the typed value `count` times (`interval_ms` apart, fresh
  NOCACHE reads) and prints `[i] value`. Use it to confirm axis directions or
  watch a health/state value change while you act.
- `strings <addr> <size> [min_len=4]` extracts printable ASCII and UTF-16LE
  strings from a fresh dump of that range (for finding player names or labels).
- `scan` types: `u8 u16 u32 u64 f32 f64`; integer values match exactly, float
  values match within `tolerance` (0 means exact).
- Ranges: `image` (full PE image), `data` (`.data` section), `rdata`
  (`.rdata`), `heaps` (all VAD heap regions), `private` (all private VAD
  regions), or `rva:START:SIZE` / `abs:START:SIZE`.
- `regions` lists the target's VAD map (start-end, size, heap/private/image/stack
  flags, protection, description). Use it to choose smaller scan ranges.
- `ptrscan` finds aligned 8-byte slots in `<range>` whose value lies in
  `[lo, hi)`; `findptr` does the same around a target pointer (`target ±
  max_delta`) and prints the signed delta. Use `findptr` to walk one pointer
  level toward a static root.
- `dumpmodule <out-file>` saves the whole loaded module as a flat image
  (`RVA == file offset`, unreadable pages zeroed, failed byte count reported)
  for offline static analysis after a game update. Large (~1 GB for Marathon)
  and read-only; use `scout-out/` so the file stays out of Git.
- `dump --save` writes the raw bytes to a file; `diff` compares two saved dumps
  and prints changed offsets with their prior/new float and integer values.
  `diff` needs no runtime or process.
- Scans/pointer searches use MemProcFS's read cache; `chain`/`dump` force fresh
  device reads so movement changes are visible.

Example (Marathon template camera candidate):

```bat
offset_scout.exe info  C:\MemProcFS Marathon.exe Marathon.exe
offset_scout.exe chain C:\MemProcFS Marathon.exe Marathon.exe rva:0x36AE5348 0x10,0x8 0x10 mat4f32
offset_scout.exe chain C:\MemProcFS Marathon.exe Marathon.exe rva:0x36AE5348 0x10,0x8 0x50 mat4f32
offset_scout.exe chain C:\MemProcFS Marathon.exe Marathon.exe rva:0x36AE5348 0x10,0x8 0xBE0 vec3f32
```

## Automated discovery wizard (`discover`)

`discover` runs the camera, entity-source and position stages in one process,
pausing for physical actions instead of requiring a separate command per step:

```bat
offset_scout.exe discover C:\MemProcFS Marathon.exe Marathon.exe --profile profiles\marathon.template.json
```

It prints a prompt and waits for **Enter** at each capture point:

1. **Camera** — resolves the camera chain from the profile (or `--camera-rva`,
   `--hops`, `--view`, `--proj`). Prompts for a still sample, then an in-place
   rotation sample. Reports view/projection matrix deltas, view-matrix
   orthonormality/determinant and view origin.
2. **Entity source** — asks for the number of visible actors in a controlled
   scene (or `--count N`). Scans `.data` for that count and validates nearby
   heap pointer slots (stride 8 then 16, requiring >=75% of entries 0..N to be
   valid heap/private pointers), both as direct static count+array pairs and as
   static root pointers to objects containing count+array fields. Candidates are
   ranked by valid entry count.
3. **Position** — takes the top 4 actors from the best entity candidate and
   prompts for: still A, still B (~2 s later), walk forward, strafe. Each actor
   is scanned for 3-component f32/f64 vectors that stay stable between still A
   and still B and change on movement; candidates are aggregated across actors
   and ranked by number of matching actors, strafe response and average move
   delta.

Results are written to `scout-out/discover-report.json` (override with
`--out`), including resolved addresses, probe deltas and candidate offsets. Use
`--save-bins` to keep the raw actor captures for offline `diff`, and
`--skip-camera|--skip-entities|--skip-position`, `--actor-size 0x1000`,
`--root-limit 2000` to tune it. `discover` is intended for single-shot use (it
shares stdin with the prompts). Everything stays read-only.

Additional wizard helpers:

- `--timed <seconds>` (0.25..60): after the first Enter in each stage, movement
  steps print a countdown and capture automatically after that many seconds
  (rotate, stay still, walk, strafe). No second Enter needed.
- `--confirm`: after the camera stage and after the entity stage, print a summary
  and wait for Enter before continuing, so partial results can be reviewed.
- `--write-profile <file>`: writes a draft profile from the base `--profile`
  file (or defaults) merged with the wizard's results: camera chain, the best
  `root-object` entity candidate, and the top position candidate. The draft is
  always `ready:false`, appends an evidence note to `source`, and is validated
  through the profile parser; use `verify` afterwards before trusting it.
  (A `static-array` entity candidate cannot be expressed as a chain and is
  reported rather than written.)

## Verifying a profile (`verify`)

```bat
offset_scout.exe verify C:\MemProcFS Marathon.exe Marathon.exe profiles\marathon.json
```

`verify <profile>` reads a `chained-records-v1` profile and tests it live:
camera chain resolution, 64-byte view/projection reads, matrix finiteness and
rotational rigidity; world chain resolution, array pointer/count read, pointer
array plausibility, and the first actor's position (plus optional health). It
prints `verify: OK` or `verify: FAILED failures=N` and exits non-zero on
failure. It does not change the profile or require `ready:true`.

## Discovery workflow

### Stage 0 — Connect and confirm the build

Run `info`. Check the PID, module base, image size and section table. Record
the build label/source hash in the profile. If `info` fails, the problem is the
MemProcFS runtime, DMA connection, process name or module name — fix that
before looking for offsets.

### Stage 1 — Verify the camera chain

1. Run the `chain` examples above. View (field `0x10`) and projection (field
   `0x50`) should print as 4x4 float matrices; `0xBE0` should print a position
   that changes when you walk.
2. Rotate the camera in place. Re-run the view/projection `chain` commands.
   The view matrix should change; the projection matrix should stay constant
   unless you change field of view.
3. Use GojiWare **Diagnostics → Camera alignment** for the pinned-point test
   (see CAMERA-ALIGNMENT.md). Do not treat the camera as validated until this
   passes.

### Stage 2 — Find the entity collection

1. Load a controlled scene with a known, small number of actors (tutorial,
   firing range, private match). Note the exact count.
2. Search `.data` for a small integer equal to that count:

   ```bat
   offset_scout.exe scan C:\MemProcFS Marathon.exe Marathon.exe data u32 3
   offset_scout.exe scan C:\MemProcFS Marathon.exe Marathon.exe data u64 3
   ```

   Also try `data` for an 8-byte pointer whose address range points to heap
   objects near where actors live. `dump` suspected globals with `--save`.
3. For an address the game produced (for example a pointer you saw in a
   `dump`), find static roots pointing at it:

   ```bat
   offset_scout.exe ptrscan C:\MemProcFS Marathon.exe Marathon.exe data 0x<lo> 0x<hi>
   offset_scout.exe findptr C:\MemProcFS Marathon.exe Marathon.exe data 0x<target>
   ```

   `ptrscan` looks for aligned 8-byte values in `[lo, hi)` inside the range;
   `findptr` searches `target ± max_delta` and prints each slot, value and
   delta. Run `regions heap` to see heap ranges, then search `heaps` or a
   specific `abs:START:SIZE` range for the pointer that holds an actor address.
   Feed a slot address back into `findptr` to walk one more level toward the
   module root. Large heap scans can take a while over DMA; prefer the
   smallest range that still contains the pointer.
4. Verify candidates across a scene reload and a game restart (module base can
   change, so prefer module-relative RVAs for static roots).

### Stage 3 — Find the per-actor position offset

1. Get one actor object address (from the entity collection candidate).
2. Dump a window around it, move for a moment, and dump the same window again:

   ```bat
   offset_scout.exe dump C:\MemProcFS Marathon.exe Marathon.exe 0x<actor> 0x800 --save scout-out/actor_a.bin
   (move and stop briefly)
   offset_scout.exe dump C:\MemProcFS Marathon.exe Marathon.exe 0x<actor> 0x800 --save scout-out/actor_b.bin
   offset_scout.exe diff scout-out/actor_a.bin scout-out/actor_b.bin 8 4 300
   ```

   Look for three consecutive floats (or doubles) that changed smoothly and
   return when you stand still again. Confirm the type and up axis by walking
   along each axis. `dump` also annotates candidate pointers and floats inline.

### Stage 4 — Fill the profile and validate

1. Copy validated values into `profiles/marathon.template.json` and set
   `ready: true` only after evidence. Leave unproven fields null.
2. Test with `dma_probe.exe profiles\marathon.json C:\MemProcFS` — it prints a
   snapshot report and exits 0 only when `world_ready` is true.
3. Run GojiWare in live mode: `GojiWare.exe --live profiles\marathon.json C:\MemProcFS`.

## What to send back during a session

Run commands with output redirected to `scout-out\*.txt` (or copy the terminal
text) and share the files. If several probes are needed, put them in one script
and run `offset_scout.exe session <runtime> <process> <module> script.txt >
scout-out\session.txt` (one MemProcFS startup). Useful outputs to capture:

- `info` output (once per session).
- Camera `chain` output before/after rotating or changing FOV.
- Count scan hits and pointer scan hits (with ranges and absolute addresses).
- Actor `dump --save` pair and the `diff` output.

Absolute heap addresses are session-specific; always include the module base
and any module-relative (RVA) values reported so results can be re-resolved
after a restart.
