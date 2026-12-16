# Component boundaries

The acquisition worker owns `MemProcDriver`, `Backend` and `GameAdapter`.
The renderer only reads `Mailbox::latest()`, a completed immutable snapshot.
A separate caller/input worker owns `MakcuMouse`; it never operates on a
partially-built snapshot or shares the DMA driver's handle.

## Memory lifecycle

`Backend::read_many` allocates all request storage before preparation, then:

1. Opens a scatter handle on the first batch.
2. Prepares independent ranges, each with its own byte-count output.
3. Executes once for the prepared ranges.
4. Clears while all buffer/count pointers remain alive.
5. Retains the handle for the next batch. If clear fails, closes it and opens
   a new handle on the next batch.

No temporary output pointer survives clear/close. An initialization failure
marks all ranges failed. A preparation failure affects that range. An execute
failure invalidates the batch. Short reads retain a diagnostic byte count but
their buffers are zeroed and typed extraction is rejected.

Limits: 1 MiB per range, 16 MiB and 4096 ranges per batch; x64 lower user-space
addresses only. These are baseline design limits, not universal DMA limits.
All driver SDK operations have a non-throwing interface. Use only one acquisition
thread per Backend. The snapshot mailbox, not the backend, is thread-safe.

## Dependent reads

An address dependent on the result of another read cannot join that same batch.
Stage pointer roots first, independent object headers second, then positions and
details after their addresses are known. Do not create one scatter handle per
scalar field. Use contiguous reads for truly contiguous records, not for scattered
objects whose addresses happen to be nearby.

## Scheduling and caching

The included sample uses a 16 ms requested acquisition interval with no catch-up
burst when sampling overruns. Slow sampling does not block WM_PAINT. This is not
a validated high-rate scheduler or a guarantee of 60/120 Hz.

For a production game adapter, introduce independent due-times for camera,
positions, details and discovery. Measure their actual durations first. Reserve
discovery time independently of tracked-object refresh; cap each batch because
a synchronous hardware call cannot be preempted by a time-budget check.

Cache metadata by stable identity and invalidate it on process/world generation
changes. An address alone is not stable identity: allocations can be reused.
Each engine adapter must define an identity/serial strategy. The flat example
uses record addresses only and does not claim stable identity across respawns.

## Diagnostics

Counters are cumulative per Backend and broken down into discovery, position,
details and camera. Reports include batch/range counts, requested/received bytes,
prepare/execute/clear time, handle opens/closes, and clear failures. Timings are
wall-clock SDK call time, not pure hardware latency. No target FPS or startup
latency is inferred from synthetic fixture results.

## Rendering

The sample stores a row-major view-projection matrix and projects a column
vector. Input adapters must convert engine conventions explicitly. The renderer
checks finite coordinates and clip W, rejects offscreen points, and hides stale
snapshots. It does not infer bone positions, team classification or names.
The sample estimates heads by adding a configured Z height; replace that in a
game-specific reader where skeletons/capsules are available.


## Diagnostic extension (0.4)

InspectionChannel serializes one user request at a time onto the acquisition
worker. Dependent pointer hops and the final value read use a separate telemetry
phase. Session reset rejects old completions and clears pending/result state.

Recording/Replay are portable data/timeline components. DiagnosticWorkspace owns
local candidate/capture files and the ImGui controls. It never owns or calls a
memory driver. Replay loading stops acquisition; the renderer receives labeled
recorded snapshots with their source age preserved. See DIAGNOSTICS.md for limits.

## GojiWare 0.5

The primary desktop is a sidebar/card shell; utility diagnostics remain detachable.
The virtual aim module has no transport dependencies. AimPanel owns synthetic
Simulation and separate validated presets. It receives only frame elapsed time
and focus, never acquisition snapshots. The output affects its virtual camera.
See VIRTUAL-AIM.md for coordinates, reset conditions and tick limits.


## Controlled skeleton extension (0.5.4)

flat-records-v2 is an owned test layout: 14 world-space float64 vectors per record
with fixed normalized parent indices. Rendering consumes these snapshot vectors;
it does not read hardware or synthesize missing limbs. V1 remains bone-free.
Bone indices/names are defined in core/snapshot.hpp; the publisher exports their
contract in its generated profile. See CONTROLLED-DMA-TEST.md for offsets/limits.
Acquisition adds no per-bone reads. The publisher is not a cross-read atomic
protocol; camera/count transitions can briefly show intermediate states.

## Camera alignment diagnostic (0.5.6)

CameraPanel uses a separate InspectionChannel on the existing acquisition worker.
The generic camera_pair_f32 type reads 128 contiguous bytes after the dependent
pointer chain. Pure diagnostic math decodes row-vector view/projection explicitly;
it does not feed the game snapshot or aim lab. Pins are world coordinates and
project using completed fresh pairs. Stop/source changes/disconnect reset the
channel; old completions are rejected. No engine frame/version token exists, so
neither a contiguous range nor shape checks guarantee cross-field atomicity.

## Guided capture

The new capture scheduler runs only in the synthetic fixture branch. Its report
builder is bounded and separately tested. UI polling never reads memory; it
draws timed instructions and saves completed JSON. Prompt events are separate
from the schedule and do not imply observed or injected user actions.
