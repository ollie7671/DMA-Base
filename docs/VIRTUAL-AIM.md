# GojiWare virtual aim lab — 0.5

Run `GojiWare.exe` and select **Virtual aim lab**. Enable the controller, then
hold Space while the app is focused. For an unattended preview choose
**Always (lab)**. This moves only the camera inside the synthetic preview.
The application does not send these reports to Windows, MAKCU or a game.

## Controls

- Select Head, Neck, Chest, Pelvis, Right Shoulder, Left Shoulder or Closest.
  Closest chooses the nearest eligible projected bone among these six. A missing selected bone is rejected; there is no
  silent fallback to a different bone.
- Choose closest-to-reticle or distance priority. Acquisition and release cones
  are half angles in degrees. Target locking retains an eligible target until it
  leaves the larger release cone. Dead, hidden (when required), friendly (when
  excluded), distant and offscreen targets are rejected.
- Response uses separate X/Y exponential angular smoothing (half-lives), strength,
  independent X/Y angular speed limits and a shared acceleration limit, a dead zone and integer report caps. Fractional
  counts accumulate; saturated whole-count backlog is discarded. Stop, reversal
  and no-overshoot clamps can override the smooth acceleration trajectory.
- Calibrate sensitivity with DPI and measured cm/360, independently for hip and
  ADS. These are physical calibration values, not a game's arbitrary sensitivity
  slider. Vertical ratio/inversion and hip/ADS camera FOV are separate controls.
- Hold/toggle/always activation supports Space, Left Shift, Left Alt or V. All
  activation applies only locally while focused and not editing text.
- Toggle snaplines and the acquisition/release FOV circles.
- Test moving targets, visibility, missing bones and stale input. Reset camera
  starts the scene again. Copy virtual report includes settings and simulated
  counts; it is not a hardware throughput measurement.

Settings are validated and saved separately in
`%LOCALAPPDATA%\DMA-Base\aim-presets`. A `default` preset loads at startup but
always starts disabled. Appearance remains in the existing presets folder so
old users retain their saved settings. The repository keeps its DMA-Base name;
the product/window/executable name is GojiWare.

## Boundaries and math

`aim/controller.hpp` is portable and takes normalized scene data: +X right,
+Y up, +Z forward, positive yaw right, positive pitch up. Coordinates use common
arbitrary units. The camera uses horizontal FOV and a perspective projection.
Targets supply explicit per-bone positions and eligibility flags. The controller
returns signed integer reports, status, selected identity and angular error.

`aim/simulation.hpp` owns fixtures and applies reports to its own camera. It
advances at logical 1 ms ticks, admitting at most 50 ms per rendered frame and
dropping excess wall time. This is deterministic offline stepping, not a 1 kHz
physical device scheduler. Tab changes, hidden menu, minimization and focus
loss stop/reset the lab. Config, calibration/ADS, target identity and scene
generation changes discard controller motion state.

The ImGui panel does not accept live snapshots or own a memory/device handle.
Existing ABCurves and MAKCU wrappers remain separate; this controller does not
feed either of them. Engine-specific bone transforms, game calibration, physical
input and real-time scheduling are not implemented by this release.

## Test checklist

1. Disable moving targets; enable the controller and hold Space. Target 1 should
   approach the center and settle. Select another bone or Closest to change the point.
2. Release Space, change tabs, hide the menu or unfocus: aiming stops. Toggle mode
   must be activated again after focus loss.
3. Missing selected bone or stale scene should stop output and explain why.
4. Change DPI/cm360/ADS and inspect the degrees/count and count reports. Camera
   response remains calibrated even though report counts change.
5. Save/reload a named aim preset; change Atomic Blue/Evolved Pink in the sidebar.

`aim_demo.exe` runs a deterministic three-second static synthetic convergence
example. `aim_tests.exe` covers geometry, filtering, lock hysteresis, cancellation,
calibration, bounds, convergence, fixed-time stepping and preset validation.
