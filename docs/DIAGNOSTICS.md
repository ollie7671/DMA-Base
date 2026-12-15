# Inspection, candidate notes and replay — 0.4

The diagnostics workspace is engine-independent. It accepts addresses you supply;
it does not scan for offsets, bypass protections, or contain a Marathon adapter.

## Try it without hardware

1. Run `dma_base.exe` normally. Open **Memory inspection** from the top menu.
2. The initial sample is a synthetic position: module-relative `0x100`, pointer
   offsets `0 0`, type `vec3f64`. Click **Sample once**, or enable the 250 ms watch.
3. Observe the changing vector, raw bytes, resolved address, byte count, timestamp
   and request/session identifiers. Copy the inspection JSON if useful.
4. Give the candidate a name, add notes/evidence, and save it. Reload it through
   the saved-candidate selector. A validation label is your assessment; the
   software never turns a plausible value into an automatically validated offset.
5. Open **Recording / replay**, click **New capture**, and collect a few seconds
   of movement/inspection samples. Stop, choose a name and save.
6. Select that recording and load replay. Acquisition disconnects. Play/pause,
   step or scrub frames, or adjust playback speed. Replay is labeled even in
   the fullscreen view. Exit replay, then use Connect to resume acquisition.

Files are local at `%LOCALAPPDATA%\DMA-Base`:

- `candidates.json`: up to 128 named candidates and their provenance/evidence.
- `recordings/<name>.json`: captured snapshots and selected inspection samples.

Nothing is uploaded automatically. To view a shared recording, copy its JSON
into that recordings folder and refresh the list. Back up or share specific
files deliberately. Saved files replace the same name using a temporary file.

## Inspect a process before an adapter exists

With compatible MemProcFS runtime DLLs available:

```bat
dma_base.exe --inspect PROCESS.exe MODULE.exe C:\MemProcFS
```

Replace all example values. This mode looks up the process and module, exposes
its module base, and runs only requested inspection reads. It has no entity
reader, so an empty preview is expected. No game profile or offsets file is
required. A matching runtime and working DMA connection are still required.

Candidate process/module names must match the connected session exactly when
nonempty. Editing candidate metadata does not switch the target process.
Disconnect/reconnect performs a fresh lookup; automatic restart detection and
reattachment remain future work. Absolute addresses may change after a restart.

## Address and pointer-chain convention

All address/offset fields are **unsigned hexadecimal**, with optional `0x`.
Offsets are separated by spaces and are nonnegative, with at most eight hops.

- Absolute start: begin at that virtual address.
- Module-relative start: begin at the current module base plus the RVA.
- Empty offset list: read the selected type at that start address.
- Each offset: read an eight-byte pointer at the current address, then add the
  offset. After the last hop, read the selected value.

For example, `start=0x100, offsets=0x20 0x8` means:
`read_value(read_ptr(read_ptr(module_base + 0x100) + 0x20) + 0x8)`.
This is a convention to record explicitly, not a claim that another tool uses
identical pointer-chain syntax. Structure-member offsets belong in the chain
only when the corresponding dereference actually occurs.

Types: u32, i32, u64, f32, f64, three f32/f64 components, and x64 pointers.
Values are interpreted little-endian. Overflow, invalid addresses, pointer-read
failures and incomplete final reads are reported. Non-finite floating values
retain successful raw bytes but are marked invalid interpretations. Failed reads
are not displayed as zero-valued successes.

## Scheduling and session handling

The renderer submits requests through a channel with one outstanding request.
The acquisition worker owns the MemProcFS handle, resolves dependent hops and
performs the final typed read. It never shares its handle with a UI thread.
Inspection has a separate `diagnostics` phase in Copy Report. A long pointer
chain adds synchronous reads; the watch is limited to one request per 250 ms and
runs while the inspector panel is rendered. It is not a high-speed scanner.

Disconnect clears queued/results state and invalidates old-session completions.
Connection attempts increment the snapshot generation. A read already inside a
vendor call cannot be cancelled; stopping/replay loading may wait for it.

## Recording format and bounds

Schema `dma-base-recording`, version 1:

- Source description, up to 600 snapshots sampled at no more than 10 Hz.
- Relative capture time, original snapshot age, world/connect state, publication
  generation/sequence, matrix and entity data.
- At most 512 entities per frame and 32,768 across the whole recording.
- Up to 128 selected inspection results with candidate metadata, raw value bytes,
  timestamps, resolution path and explicit read/interpretation failures.

Capture stops at a capacity limit and asks you to save. It does not silently
wrap, drop the oldest frames or save an unlimited memory dump. JSON writes are
limited to 16 MiB. Imports enforce file/depth limits, schema, finite positions/
matrices, entity bounds and monotonic times. A malformed load leaves an existing
replay intact. Empty-frame recordings can retain inspection evidence, but cannot
be played as entity snapshots.

Replay uses recorded intervals, supports 0.25x–4x speed, and pauses at the end.
It does not interpolate entities, run hardware reads or issue mouse commands.
Original snapshot age is preserved for stale-data hiding. Replay reports contain
recorded frame data; live acquisition counters are not fabricated for replay.

The capture contains decoded snapshots and explicitly selected inspection values,
not all source memory. It can reproduce rendering/timeline problems and preserve
inspection evidence; it cannot rerun arbitrary decoders against an entire process.


## 0.5.5 matrix inspection

Select `mat4f32` to read sixteen float32 elements in one 64-byte final read.
Display groups four elements per line in memory order without transposing or
assigning a view/projection role. Any non-finite element invalidates the entire
interpretation; successfully read raw bytes remain available. A short read is
not displayed as a partial matrix. Saved candidates, copied JSON and recordings
preserve the type. Earlier types and pointer-chain semantics are unchanged.
