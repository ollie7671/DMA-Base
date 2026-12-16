# Verification record — 0.3.0

Date: 2026-12-14. Build host: Linux. Windows target: x86_64.

## Passed

- `scripts/check-portable.sh`: scatter lifecycle, failure handling, bounds,
  profile parsing, projection, snapshots, dry-run input and settings persistence.
- `scripts/check-abcurves.sh`: pinned-file hashes, native C loader/math tests,
  ownership/history/cancellation/Q16/transport tests and synthetic demo.
- CMake Release configure/build with GCC 14.2, ABCurves enabled, and MAKCU
  contract-test header: **6/6 CTest tests passed** (settings, core, ABCurves bridge,
  upstream loader/math, MAKCU contract).
- Windows CMake cross-build with official LLVM MinGW 20261202 / Clang 23.1.7:
  `dma_base`, `esp_window`, `dma_probe`, portable demos and test EXEs.
  ABCurves and MemProcFS compile options enabled. Official header revisions:
  MemProcFS `4ab7925a6afea1d269f472f615a2014efadc16ad`,
  LeechCore `23f1919853d4e365e6873576e0f58176c84f81a4`.
- `dma_base.exe` inspected as PE32+ Windows x64. Imports are Windows system/UCRT
  DLLs; C++ runtime is statically linked in the cross-built package.

Native tests run on Linux. Windows test EXEs were built, not executed here.
Upstream GCC C99 array-qualifier warnings remain unchanged. GitHub run [49384549279](https://github.com/ollie7671/DMA-Base/actions/runs/49384549279)
completed successfully for source commit 5f6cb9190f28ff5328f43af9d80d7532fba51a40.
Windows Server 2022/MSVC 14.44 compiled all enabled targets and executed all five
CI tests successfully. The Ubuntu job also passed all five. The local sixth test
is the MAKCU fake-API contract test; its external SDK header is not supplied in
CI. These are automated unit tests, not desktop visual or hardware tests.

The Actions artifact is an MSVC build; the separately supplied cross-built ZIP
uses static C++ runtime linkage. The default MSVC build may need the Microsoft
Visual C++ x64 Redistributable installed. Both compile the same application code.

## Not verified

- Windows visual behavior, GPU support, mixed DPI, 120 Hz performance or fuser.
- Installed MemProcFS DLL compatibility, real DMA timing and process restarts.
- MAKCU hardware, COM/firmware, delivered motion or real 1 kHz output.
- A live game adapter, current offsets, UE5 enumeration or bone targeting.

The delivered Windows executable is a test build. Its default scene is synthetic.
The live path needs compatible runtime DLLs and a validated flat-record profile;
changing historical ASA offsets cannot make that layout a UE5 reader.

## Earlier verification

The v0.1 portable core also passed ASan/UBSan with leak detection disabled in a
ptrace environment. That earlier result does not cover the new desktop or prove
leak freedom. v0.2 added the ABCurves loader and wrapper tests now rerun above.

## 0.4 diagnostic extension

Local Release configure/build and all **7/7** native tests passed, including the
new diagnostic suite. That suite covers hex/address overflow, pointer-chain
semantics, typed/raw reads, incomplete and non-finite values, diagnostic phase
accounting, stale/duplicate completion rejection, candidate evidence/persistence,
recording round trips/caps, invalid JSON/finite data, deterministic playback and
original source-age preservation. Existing core/settings/ABCurves/MAKCU contract
tests also passed.

The 0.4 Windows x64 cross-build completed, including the live backend, desktop
and diagnostics test EXE. No new compiler warnings were emitted in that final
incremental build. This is not a visual or hardware test. Windows CI results for
0.4 are recorded below when available; the earlier run above applies to 0.3.

Corrected 0.4 CI run
[49390081416](https://github.com/ollie7671/DMA-Base/actions/runs/49390081416)
passed for commit `829de9cbca66345c958b10e7f270a48e5507eb44`: Windows MSVC build
and **6/6 native Windows tests**, plus the Ubuntu build and six tests. The extra
local seventh test uses the separately available MAKCU contract header. The first
Windows run failed on a test identifier colliding with the SDK's `small` macro;
the renamed fixture passed the corrected run. Desktop visual and actual hardware
checks remain open in issue #4.

## 0.5 virtual aim and GojiWare UI

Local GCC Release build: 8/8 CTest tests passed. New virtual_aim suite covers
projection/signs/wrapped yaw, exact bone selection, eligibility, lock hysteresis,
priority, sensitivity, cancellation, stale/invalid input, bounded reports,
static convergence, inverse-Y calibration, fixed tick determinism and preset
validation. Existing settings tests cover new styling and legacy preset loading.
The three-second synthetic demo settled to 0.0256507 degrees error. This is a
fixture result, not an accuracy claim for a live game.

Windows x64 LLVM MinGW build passed with GojiWare.exe, aim_demo.exe and
aim_tests.exe, plus the existing targets. No new warnings in these build logs.
Actual DX11 rendering, keyboard/focus UX, DPI behavior and hardware are untested.

### Expanded feature list

After the user's additional requirements, the local suite passed **9/9** tests.
New visual_features covers absent optional data, synthetic fields, loot filtering,
settings validation and bounded/disabled/unfocused virtual relay behavior. Aim
tests additionally cover nearest supplied bone and independent X/Y response.
The expanded Windows cross-build passed. The first 0.5 CI run 49395100332 passed
7 tests on Windows and Ubuntu before this expansion; a new CI run follows.

Final expanded code commit: 12ab4a530c01e5f91484e66f4d0407c24dcc5418.
GitHub Actions run [49396836146](https://github.com/ollie7671/DMA-Base/actions/runs/49396836146)
passed on Windows Server 2022/MSVC and Ubuntu: **8/8 tests each**. Windows compiled
and packaged GojiWare.exe and the test/demo programs. The additional ninth local
test uses an external fake MAKCU API header. Compilation emits MSVC conversion
warnings; none blocked the build or tests. No physical device or DX11 visual test
is implied. The separately delivered ZIP uses the cross-built static C++ runtime.

## 0.5.1 initialization diagnostics

User confirmed standalone MemProcFS can enumerate Marathon but GojiWare fails
before PID lookup, even when launched from the runtime directory. Added
-memmap auto to match the successful standalone command and enabled SDK
console/file logging. Each attempt writes unique startup-*.txt and memprocfs-*.log
under %TEMP%/GojiWare. Wrapper logs requested/loaded DLL paths and startup stage.
This is a diagnostic fix, not a confirmed hardware resolution. No offsets changed.

0.5.1 Windows x64 cross-compilation passed for desktop, probe and GDI example.
Initialization against user hardware remains untested; collect the new logs.

## 0.5.2 API argument correction

The user's console showed only an ImGui default-font heuristic warning. Inspection
of upstream VmmDllCore_InitializeConfig shows parsing starts at argv[0] and unknown
arguments return FALSE. Our wrapper prepended baseline/GojiWare, causing rejection
before -printf/device options. Removed this executable-name argument and put
-printf/-v first. Retained memmap auto and per-attempt logs. Explicitly selected
ImGui's bundled vector font to remove the separate initialization warning.
Source: https://github.com/ufrisk/MemProcFS/blob/master/vmm/vmmdll_core.c
Hardware confirmation is still required; the font issue is separate from DMA.

0.5.2 Windows x64 cross-build passed. Existing GDI MONITORINFO initializer
warning remains. Actual hardware connection and Windows font display need testing.

## 0.5.3 controlled target

Local GCC suite passed 10/10 tests. New test samples the controlled target's
compiled layout through FlatRecordAdapter using the in-memory driver and checks
health changes, zero/one/three entity counts, mirrored camera and pause/reset.
This is a decoder contract test, not hardware validation. A Windows-only startup
self-test checks generated root RVA/profile and local publication without DMA.


## 0.5.3 user hardware evidence

User confirmed health, motion, counts and mirror controls looked correct across
both PCs. Report: 119.8446 draw FPS, 0.0159 ms draw CPU, 0.6202 ms sampled snapshot
age, 4,568 updates, one opened scatter handle, zero failed ranges/clear failures,
and all requested bytes received. Average accumulated execute time per update
was about 1.26 ms. This covers the owned 3-entity target, not games or larger loads.

## 0.5.4 local validation

GCC Release suite passed 10/10; Windows x64 LLVM MinGW cross-build passed.
Controlled tests cover 0/1/3/32/128/512 counts, 14 bones/entity, independent animation
and pause, projected grid bounds, finite-data rejection, failed record reads,
over-limit counts, overflow-safe skeleton bounds, replay round-trip/legacy input
and settings compatibility. Native Windows CI is tracked on issue #6 after push.
Physical testing of this version and 512-entity timings remain pending.


## 0.5.5 matrix inspection

Local GCC Release suite: 10/10 passed. New diagnostic checks cover all sixteen
components of a non-symmetric matrix in memory order, candidate/recording round
trips, a non-finite final element, and a 63/64-byte short read. Windows x64 LLVM
MinGW build passed; GojiWare.exe inspected as PE32+ x86-64. This build has not
been run on Windows or against the user's hardware in this workspace. No active
Marathon camera role or projection convention is validated by these tests.

## 0.5.6 camera alignment validation

Local GCC Release build and all 11/11 CTest tests passed. The added camera suite
checks the three-hop/128-byte read contract, one persistent scatter handle,
serialization/recording compatibility, explicit row-vector view/projection order,
translated and rotated cameras, off-axis projection, clipped/behind/near points,
stale and future timestamps, non-finite values, non-rigid view, mismatched
perspective, short 127-byte reads and stale-session completion rejection.

Windows x64 LLVM MinGW cross-build passed, including GojiWare.exe and the new
camera test EXE. Only the pre-existing GDI MONITORINFO initialization warning
appeared. The new desktop diagnostic has not been run on Windows or hardware
in this workspace; user screen alignment and lifecycle validation remain open.
No live entity adapter or physical input route was added.

## 0.5.7 guided capture — 2026-12-16

Added synthetic-only guided capture with editable 37-second protocol, actual
sample timing, prompt presentation events, explicit unobserved-action labels,
per-step summaries, interruption notes and bounded JSON reports. UI exposes only
fixed fixture position/health probes. Acquisition services it only with its
owned FixtureDriver; live/replay sessions cannot start it. No MAKCU output,
keylogging, game offset discovery or updated game offsets were added.

Read GUIDED-CAPTURE.md. New diagnostics/guided_capture.hpp owns the bounded report
and thread-safe scheduler; ui/guided_panel.hpp owns prompts and autosave. Memory
reads stay on the acquisition worker. Reports survive graceful stop/disconnect/
minimize/exit; forced termination is not crash recovery. An unsaved report blocks
starting another run. Prompt events record UI drawing, not observed actions.

Native CTest: 12/12 passed, including new boundaries, mismatch validation,
read-failure summaries, caps, stop/restart and JSON roundtrip tests. Windows x64
cross-build checked; desktop runtime has not been exercised here. Dedicated
package is built with BASELINE_WITH_MEMPROCFS=OFF and --guided-demo packaging.
The user's recent game update invalidates assumptions about historical offsets;
no new build or offset validation is claimed. No user computer/browser opened.

Next: user acceptance of the demo banner, resize behavior, report save path and
post-run note. Keep further capture work on owned fixtures or application telemetry.
