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

## 0.5.14 integrated UI validation

- `apps/desktop/ui/{menu,widgets,visuals,pages,status}.cpp` and
  `apps/desktop/main.cpp` compile and link with Zig clang
  (`x86_64-windows-gnu`, `-Wall -Wextra -Wpedantic`) into a local
  `GojiWare.exe` (linked with `d3d11`, `dxgi`, `d3dcompiler_47`, `windowscodecs`,
  `dwmapi`, `imm32`, `ole32`, `uuid`, `shell32`).
- Local `--capture` runs produced PNGs for pages 0–6, Snapshot tab and pink
  theme; captures inspected visually (menu layout, pages, live fixture snapshot).
- Portable tests re-run: 14/14 pass (`abcurves_tests` requires the model path).
- `apps/offset_scout/main.cpp` still compiles cleanly against pinned MemProcFS
  headers; usage string bumped to 0.5.14.
- Not verified here: Windows MSVC/CMake build, DX11 live window runtime, DPI
  scaling, live input hotkeys, MemProcFS runtime and physical device. The
  Marathon template remains `ready:false` and unvalidated.

## 0.5.13 discovery workflow helpers validation

- `find_strings` portable tests (ASCII/UTF-16 extraction, min length, bounds)
  added to `tests/scout_test.cpp`; all portable test binaries pass (14/14
  invocations incl. core/chained/ABCurves).
- `apps/offset_scout/main.cpp` compiles cleanly with Zig clang
  `-Wall -Wextra -Wpedantic` against pinned MemProcFS headers; local
  `offset_scout.exe` rebuilt and `help` checked.
- Not verified here: live `verify`/`watch`/`strings`/`prompt`/`--timed`/
  `--confirm`/`--write-profile` behavior, or the corrected adapter-semantics
  chain against a running process.

## 0.5.12 discover wizard validation

- `discover.hpp` portable tests pass (vec3 f32/f64 stability/movement/strafe
  detection, camera origin/orthonormality/determinant); all other portable test
  executables re-run and pass (13/13).
- `apps/offset_scout/main.cpp` compiles cleanly with Zig clang
  `-Wall -Wextra -Wpedantic` against pinned MemProcFS headers; local
  `offset_scout.exe` rebuilt and `help` checked.
- `profiles/marathon.template.json` parses through `load_profile` with camera
  chain values populated and `ready:false`.
- Not verified here: live `discover` behavior (prompts, VAD/heap reads, entity
  candidate scan, position aggregation) against a running game.

## 0.5.11 Offset Scout sessions validation

- `apps/offset_scout/main.cpp` compiles cleanly with Zig 0.17.1 clang
  (`x86_64-windows-gnu`, `-Wall -Wextra -Wpedantic`) against pinned official
  MemProcFS/LeechCore headers; local `offset_scout.exe` linked and `help` plus
  offline `diff` output were exercised.
- Portable tests re-run: all test executables still pass.
- Not verified here: Windows MSVC/CMake build, live `session`/`regions`/
  `findptr`/`heaps` behavior against a MemProcFS runtime, DMA scan speed, or
  `VMMDLL_Map_GetVadU` availability on the user's vmm.dll version.

## 0.5.10 Offset Scout validation

- `tests/scout_test.cpp` (new, portable) compiled and passed on this host with
  Zig 0.17.1 clang (`x86_64-windows-gnu`): parsing, aligned value scans
  (u32/f32/f64), pointer scans and bounds, change detection, synthetic PE
  parsing and pointer plausibility checks.
- `apps/offset_scout/main.cpp` compiles cleanly with
  `-Wall -Wextra -Wpedantic` against the pinned official MemProcFS/LeechCore
  headers. A local static `offset_scout.exe` was linked and its usage output
  checked; no MemProcFS runtime, DMA device or game process is present on this
  host, so no live command has been exercised here.
- Portable tests re-run after the change: 13/13 test executables pass.
- Not verified here: Windows MSVC/CMake build, actual MemProcFS reads, scan
  performance over DMA, and any game offset.

## 0.5.9 GUI refresh validation

- `apps/desktop/main.cpp` (including `ui/goji_theme.hpp` and all UI panels)
  compiles with temporary Zig 0.17.1 clang for `x86_64-windows-gnu` using
  `-Wall -Wextra -Wpedantic` with zero diagnostics.
- Portable behavioural tests were rerun after the UI-only change; no acquisition,
  snapshot, adapter or input logic changed.
- Not verified here: Windows MSVC/CMake build and link, DX11 runtime rendering,
  DPI/layout at differing sizes, and any physical hardware. The `--preview`
  showcase uses synthetic fixtures only.

## 0.5.8 chained adapter validation

Toolchain here: no MSVC/CMake on PATH; a temporary Zig 0.17.1 clang toolchain
was used to compile and run native Windows x64 test executables.

Passed on this host:
- `chained_adapter_tests` (new): profile parsing including Marathon template,
  factory selection, camera convention and row/column conversion against the
  camera-alignment projector, rotated view, pointer chains, component
  indirection, pointer-array and inline storage, optional/omitted health,
  invalid pointers/positions/health, max_entities cap, max_scan rejection,
  non-contiguous matrix offsets, template refusal, generation reset and malformed
  profile rejection.
- Existing `core`, `settings`, `diagnostics`, `camera_alignment`, `visuals`,
  `aim`, `test_target` and `guided_capture` executables, plus ABCurves bridge,
  loader and math tests: 12/12 native tests passed in total. `baseline_demo`
  and `abcurves_demo` also exited 0. Desktop and esp_gdi sources compiled to
  objects; smoke test only, no link/run of the DX11 host.

Not verified here:
- MSVC/CMake configure or full Windows link/package (no CMake/MSVC installed).
- DX11 rendering, DPI, fuser view, MemProcFS DLL runtime and physical hardware.
- Any live Marathon offset, entity discovery, skeleton or input route. The
  Marathon template's camera chain remains suspected until the user's screen
  alignment test supplies evidence.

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
