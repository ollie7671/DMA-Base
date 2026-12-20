# MAKCU and ESP integration

`MakcuMouse` wraps makcu-cpp's C API; no serial packet format is invented here.
It owns the device object, reports SDK errors, validates relative movement bounds,
tracks buttons requested down and attempts to release them before disconnecting.
The wrapper does not switch firmware, change device identity, lock physical
inputs or reconnect silently. These operations are not necessary for this baseline.

Implemented calls:

- `connect(port)`, `connected()`, `error()`, `disconnect()`
- `move(dx,dy)` for signed relative movement in the SDK's supported range
- `down(button)`, `up(button)`, `state(button, pressed)`

Supported buttons: left, right, middle, side1, side2. A single input thread/caller
owns the wrapper. `state` preserves the SDK's reporting semantics; it does not
promise to distinguish injected input from physical button state.

`DryRunMouse` exposes the same interface and records actions in memory. Use it
to validate a controller independently of the device. `makcu_contract_test.cpp`
uses the actual C header with fake API implementations to verify wrapper calls,
error handling and cleanup. It cannot validate firmware or COM communication.

## Connect it to your application

Keep acquisition, drawing and input as separate responsibilities:

1. The game adapter publishes complete entity/camera snapshots.
2. The ESP window projects and draws them without issuing mouse commands.
3. Your input controller reads the latest snapshot, checks its generation and
   age, and chooses explicit commands for the Mouse interface.
4. Test controller output with DryRunMouse, then use MakcuMouse for hardware.

This folder includes the device interface and standalone input test; it does
not implement automatic target selection, aiming or firing. Those are not
determined by memory offsets and require additional per-game behavior and
calibration. A new game port should not need changes to the serial/device wrapper.

## ESP presentation

`esp_window` uses a black-background Windows GDI window suitable for testing a
fuser presentation path. F11 fills the current monitor; Esc closes. Window
dimensions determine projection, so use the resolution/aspect ratio expected
by the camera matrix. Actual fuser hardware behavior remains untested.

The display draws boxes and health labels from normalized snapshots. It hides
boxes after 500 ms without a fresh snapshot. The sample repaint timer requests
16 ms; GDI/Windows timer scheduling is not a 120 Hz guarantee. For a production
high-refresh overlay, the mailbox and entity model can feed an ImGui/DX11 renderer
without changing the DMA or MAKCU adapters.

## Optional ABCurves stage

`AbcurvesMotion` can render per-tick calibrated count deltas and send resulting
reports through this same Mouse interface. It is independent of ESP graphics.
It requires a representative 256-report history and caller-owned pacing. The
adapter does not capture that history or derive a target path from entity bones.
See `ABCURVES.md` for build steps, unit/lifetime contracts, and the dry-run test.


## Physical button input (2026-12-20)

`km.buttons(1)` makes the firmware push `km.<mask>` events on physical button edges; the SDK
caches that mask (`makcu_mouse_button_state` / `makcu_get_button_mask`).  This firmware ends its
`>>> ` prompt without a newline, which the upstream SDK listener did not accept as a line start,
so the events were dropped; the local parser patch is in `docs/patches/makcu-cpp-button-prompt.patch`
(apply to the makcu-cpp source and rebuild the static lib).  GojiWare merges the five MAKCU
buttons into the aim activation keys (VK 0x01/0x02/0x04/0x05/0x06) and also polls the latched
`km.catch_*` command every 8 ms as a fallback (`MakcuMouse::catch_press`).  The MAKCU connects at
4 Mbaud; only one program can own the COM port at a time.
