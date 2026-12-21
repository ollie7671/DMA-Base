# ABCurves resource and native integration

Repository: https://github.com/optima-manent/ABCurves

Pinned commit: `e197441f8d343d3b4a4069c7cae20764d0953d15`.

The native C runtime and selected 44,484-byte renderer model are bundled in
`vendor/abcurves`. Upstream files are unmodified. `SOURCE.json` records the exact
commit, subset and per-file SHA-256. The MIT notice is retained. No movement
datasets are included; `DATASET_LICENSE.md` is retained for reference only.

## What the integration does

ABCurves has two planning systems plus a shared movement renderer. This baseline
integrates **the native movement renderer only**. Its input is a per-tick smooth
movement delta in native mouse counts; its output is a signed integer `(dx,dy)`
mouse report. It does not consume entity bones or a projected target pixel.

The C++ wrapper owns the model bytes and prevents relocation while C structures
refer to them. Multiple streams can share the same immutable model. Each stream
keeps a prepared observation profile separate from mutable event state.

`step_and_send(Mouse&, MotionIntent)` dispatches to the baseline Mouse interface.
It works with DryRunMouse for tests and MakcuMouse for integration. Disconnection,
invalid intent, a renderer error or a rejected movement cancels the stream.
Zero reports advance model state without a redundant mouse-move command.

## Required call order

1. Load the pinned model with `AbcurvesModel::load`.
2. Supply exactly 256 chronological, signed-int16 `(dx,dy)` reports sampled at
   the model's 1 ms logical cadence. The wrapper rejects shorter or longer lists;
   it does not silently trim, pad or infer a history.
3. Call `prepare(history)` once for the representative profile.
4. Call `begin(seed)` once per stream/event.
5. Call `step` or `step_and_send` for each calibrated smooth-intent tick.
6. Call `stop` when finished, interrupted, the target changes identity, or input
   data becomes stale. Begin again explicitly if a new stream is wanted.

The wrapper does not read physical movement history from MAKCU. The current
MAKCU adapter exposes movement output and button state, not raw motion capture.
Actual representative history must come from a separate verified capture source.
The demo's synthetic fixture is only a reproducible software test.

## Units and timing

`MotionIntent.dx/dy` are native mouse **counts per 1 ms tick**, not screen pixels,
world coordinates, bone coordinates, counts per second, or a target position.
The wrapper checks finiteness and signed Q16 range, then converts to fixed-point.
Native output is bounded to signed mouse reports by upstream code. The model
retains fractional displacement internally; the wrapper adds no separate
rounding compensation or last-tick snap.

The caller owns pacing. The wrapper never sleeps or batches multiple ticks into
one move. Neither Windows timer scheduling nor MAKCU serial/firmware timing has
been verified at 1 kHz. Combining several reports can change the intended output
pattern. Do not claim upstream timing or model measurements apply to this host.

Transport cancellation can leave part of a planned displacement unsent; a future
controller must re-observe and replan instead of replaying a stale command backlog.
No automatic retry, target lock or endpoint-correction policy is installed here.

## Build and verify

```bat
BUILD-WINDOWS.cmd -DBASELINE_WITH_ABCURVES=ON
build\Release\abcurves_demo.exe vendor\abcurves\models\renderer_global_h80.bin > motion-report.json
```

The default build remains unchanged unless the option is enabled. The option
builds the upstream C99 sources statically, a `baseline_motion` CMake interface
target, the dry-run demo, wrapper tests and upstream loader/math tests.
No Python model runtime, PyTorch, ONNX Runtime, package installation or model
download is needed for this included renderer.

On Linux:

```sh
sh scripts/check-abcurves.sh
```

The script verifies all vendored hashes, compiles C as C99, runs the upstream
loader/math tests, runs our wrapper tests, and captures a dry-run report.
The preserved upstream standalone CMake file can also be used by developers;
our integration builds only the native static core and tests it needs.

## Using the MAKCU adapter

In a target that already links the MAKCU SDK, link `baseline_motion` as well.
The basic call sequence is:

```cpp
auto model = baseline::AbcurvesModel::load(model_path);
baseline::AbcurvesMotion movement(model);
movement.prepare(recorded_history); // exactly 256 real 1ms reports
movement.begin(event_seed);

// At each scheduled tick, after verifying current input/target freshness:
movement.step_and_send(mouse, calibrated_intent_for_this_tick);

// On release, loss of target, failure, or completion:
movement.stop();
```

`mouse` may be a connected MakcuMouse or DryRunMouse. This example describes an
integration call site, not a complete game controller. Keep game-state decisions
out of the device library and renderer. Do not share one AbcurvesMotion across
threads without external synchronization.

## Still separate from this resource addition

Bone/skeleton reads, selected-bone mapping, visibility/target selection,
activation handling, camera/sensitivity calibration and a live aim controller
remain unimplemented. Upstream learned Continuous/Static planners require their
own runtime/models and unit-conversion integration; a link to their source is
not equivalent to implementing them.

The upstream project also discusses classifier experiments. This baseline makes
no detection-evasion, human-equivalence or anti-cheat compatibility claims.

## GojiWare integration extras (not upstream)

- `include/baseline/aim/prediction.hpp`: per-bone target motion prediction (velocity
  estimate from snapshot timestamps, configurable lead in ms + smoothing) applied before the
  aim controller on both the fixture and live scenes.
- ABCurves strength follows the aim Response strength when "Strength linked to Response" is on.
- Aim page > "ABCurves visualizer": live controller-intent vs ABCurves-output motion trail,
  per-tick magnitude strip and shaping telemetry.
