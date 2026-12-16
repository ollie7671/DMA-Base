## Latest checkpoint — GojiWare 0.5.6 camera alignment

User source count=3 and source A/B/output matrices matched at separate times;
see MARATHON-CAMERA-NOTES.md and issue #3. Do not repeat those manual samples.
New CAMERA-ALIGNMENT.md is the exact next Windows test. The new panel owns a
separate InspectionChannel serviced on the acquisition worker, re-resolves the
candidate chain and reads view/projection in one 128-byte final range. This is
not atomic. It draws only pinned diagnostic points, with explicit row-vector,
-Z perspective convention and 250 ms stale suppression. Read errors clear pins.
No live entities, physical input or game writes were added. No user computer or
browser was opened. Source defaults remain suspected; do not declare active
camera or screen alignment validated until the user test supplies evidence.

## Latest checkpoint — camera variants, 2026-12-14

Publication authorization: automatic approval review initially blocked the new
dump-derived notes because DMA-Base is public. The user then explicitly approved:
"Publish the technical notes to the public repository". Publication of this
technical update is authorized; the supplied binary itself is not included.

Read MARATHON-CAMERA-NOTES.md first. Fresh view samples support a view transform;
projection requests 10/11 repeatably respond to applied 95/105 settings. Request 8
was still 105 (Apply was missed); initial view B duplicated A. Do not repeat those
mistakes or ask for the same FoV tests again.

Offline code now shows two projection variants, explicit per-axis angle margin
doubling, and a source-record collection at owner+0x499D10/count+0x499D18. The
expanded-to-output selection remains unresolved. The next manual step is the
single source-count read in the camera note, then assess before sampling matrices.
No executable/game adapter changed. Existing 0.5.5 is sufficient. Repository was
observed public through GitHub metadata; do not rely on old private labels.
No user computer/browser was opened. Binary retained outside Git.

# Current checkpoint — GojiWare 0.5

User requested virtual aiming, a screenshot-inspired sidebar/card UI, GojiWare
branding and MonsterVerse-inspired colors. Do not open/control their computer.
Windows executable is now GojiWare.exe (CMake target remains dma_base). Existing
LocalAppData/DMA-Base profiles remain compatible. Repository name is unchanged.

New aim/controller.hpp, simulation.hpp and presets.hpp supply only virtual
targeting; ui/aim_panel.hpp renders synthetic scene, controls and reports.
ui/goji_theme.hpp supplies palette and widgets. Main desktop uses six sidebar
pages. Real mouse/MAKCU and live snapshot integration are intentionally absent.
ABCurves remains separate. Read VIRTUAL-AIM.md before extending this module.

The first 0.5 code commit passed Windows/Ubuntu CI run 49395100332.
The expanded feature commit 12ab4a530c01e5f91484e66f4d0407c24dcc5418 passed
Windows/Ubuntu run 49396836146: 8/8 tests each (9/9 local with fake MAKCU contract).
See issue #5 for user visual acceptance; FEATURES.md maps every requested feature.
Read FEATURES.md: normalized synthetic Players/AI/World models and controls,
mock server list/radar/loot, six bones + closest, X/Y speed/smoothing, and virtual
relay were added after the first 0.5 commit. New feature scenes are separate from
acquisition/replay. Real visibility/device passthrough remains unavailable.
No Windows visual or hardware test has occurred in this cloud workspace.

Prior checkpoint follows for provenance.

# Agent handoff — DMA Base 0.4

Repository: https://github.com/ollie7671/DMA-Base .
User wanted a clean reusable baseline, MAKCU/ESP and ABCurves components,
CyNickal-inspired UI/config improvements, Windows binaries and GitHub tracking.
Preserve the older DMA-Baseline and historical ASA project separately.

## Current implementation

Read README for module layout. `apps/desktop/main.cpp` is the new DX11/ImGui
entry point. Its acquisition worker uses `Backend`, `FlatRecordAdapter`, and
`Mailbox`; the render thread only reads completed snapshots. Demo defaults to
three synthetic entities. Live mode is optional at build time and needs a valid
profile/runtime. Connect/disconnect creates/destroys the acquisition backend.

The desktop owns named settings via `ui/settings.hpp`, validated before applying.
The config directory is LocalAppData/DMA-Base. `ui/dx11_host.hpp` owns checked
DX11 resources and Win32 monitor placement. Controls include font size, colors,
three local hotkeys, main-window VSync and an unsynchronized frame cap.
ImGui docking/viewports are enabled. `Copy report` exports acquisition totals
plus observed frame/snapshot timing; counters are cumulative per backend.

Existing MAKCU wrapper and pinned ABCurves integration were retained. They do
not supply target selection, bone transforms, physical history or an aim loop.
`docs/reviews/CYNICKAL.md` records exactly what was reviewed and why.

## Verification and limits

See VALIDATION.md. Six native Linux tests passed, and x64 Windows targets
cross-compiled with LLVM MinGW, including the live MemProcFS adapter. Windows MSVC compilation and five native CI tests also passed in run 49384549279.
Desktop graphics, DLL compatibility, actual DMA and MAKCU are untested.
Do not turn a successful compile or synthetic timing into a hardware claim.
No current ASA/dumpspace offset comparison was performed in this baseline turn.
The historical values remain reference data, not a runnable UE5 adapter.

## Continue

1. Inspect repository HEAD and GitHub issues #1 (Windows visual), #2 (hardware),
   #3 (game adapter/scheduling); preserve user changes.
2. Run/inspect Windows workflow if available. Fix actual compiler failures before
   treating CI as passed; don't rerun tests just to fill time.
3. Ask for user Copy Report plus display/DPI observations from the Windows demo.
4. For live work, obtain exact installed SDK/runtime versions and current dump.
   Match the target's layout before writing an adapter.
5. Record changes, commands, result limits and remaining work in WORKLOG and the
   matching GitHub issue. Update this handoff after each substantive change.

The source import commit is 5f6cb9190f28ff5328f43af9d80d7532fba51a40. It records
the original local snapshot ID; the uploaded Git tree was verified identical.
Local main was synchronized to the exact GitHub commit objects, with older
local history preserved on local-checkpoint-0.3. A fresh agent should use GitHub
main and the handoff/issues, not rely on temporary workspace paths.

## 0.4 continuation checkpoint

New implementation: diagnostics/inspection.hpp (typed read/chain + session
channel), files.hpp (bounded atomic JSON/candidate journal), recording.hpp
(bounded snapshots + deterministic replay), ui/diagnostics_panel.hpp (controls).
Desktop supports --inspect process module runtime-folder without a game adapter.
It requests diagnostic reads on the acquisition worker and labels replay data.

Start next work with docs/DIAGNOSTICS.md. No Marathon addresses or adapter were
introduced. Automatic reattachment, a full memory replay backend and independent
production camera/detail scheduling remain future work. Candidate validation
status is user-entered evidence, never inferred from one successful read.

0.4 Windows/Ubuntu CI run 49390081416 passed (six tests each); local testing also
included the seventh MAKCU fake-API contract test. See issue #4 for new diagnostic
visual/hardware acceptance checks. The corrected source commit is
829de9cbca66345c958b10e7f270a48e5507eb44. No graphic/device test is implied by CI.

## 0.5.1 initialization diagnostics

User confirmed standalone MemProcFS can enumerate Marathon but GojiWare fails
before PID lookup, even when launched from the runtime directory. Added
-memmap auto to match the successful standalone command and enabled SDK
console/file logging. Each attempt writes unique startup-*.txt and memprocfs-*.log
under %TEMP%/GojiWare. Wrapper logs requested/loaded DLL paths and startup stage.
This is a diagnostic fix, not a confirmed hardware resolution. No offsets changed.

## 0.5.2 API argument correction

The user's console showed only an ImGui default-font heuristic warning. Inspection
of upstream VmmDllCore_InitializeConfig shows parsing starts at argv[0] and unknown
arguments return FALSE. Our wrapper prepended baseline/GojiWare, causing rejection
before -printf/device options. Removed this executable-name argument and put
-printf/-v first. Retained memmap auto and per-attempt logs. Explicitly selected
ImGui's bundled vector font to remove the separate initialization warning.
Source: https://github.com/ufrisk/MemProcFS/blob/master/vmm/vmmdll_core.c
Hardware confirmation is still required; the font issue is separate from DMA.

## 0.5.3 controlled target

User confirmed 0.5.2 initialized successfully and read 4/4 module-header bytes
4D 5A 90 00 at the reported module base. This validates that read only, not any
Marathon gameplay offsets. User agreed to move to an owned test application.
Added GojiTest.exe (main PC publisher), generated flat-records-v1 profile, local
keys for health/count/camera/motion and decoder contract tests. See
CONTROLLED-DMA-TEST.md. Keep acquisition view distinct from local feature fixtures.
Test target does not read other processes, use DMA or emit physical input itself.
Remaining: user two-PC hardware verification, true skeletal data and production
coherence. No user computer/browser was opened by the agent.


## 0.5.4 controlled skeleton and scaling checkpoint

User confirmed all 0.5.3 cross-PC controls looked correct and supplied a live report:
119.84 draw FPS, 0.6202 ms sampled snapshot age, 4,568 updates, one scatter handle,
zero failed ranges and full requested byte counts. This is physical validation of
the owned three-entity test, not game offsets or 512-entity performance.

New flat-records-v2 requires the explicit goji-humanoid14-world-f64-v1 contract.
GojiTest generates offsetof/sizeof-derived metadata, supports 0/1/3/32/128/512
entities and independent B arm animation/P motion. Bones are published as world
vectors and decoded into immutable snapshots in the existing contiguous batch.
Renderer draws the supplied bones; replay preserves them and caps serialized data.
Latest sample_ms, skeleton_entities, bone_points and rejected_skeletons join reports.
Old v1 profiles and bone-free recordings remain supported. Both PCs must upgrade
and the profile must be regenerated/copied. See CONTROLLED-DMA-TEST.md.

Remaining: user hardware timing at 32/128/512 and visual bone checks; atomic
cross-read coherence, game adapters and game skeletal transforms are not claimed.
No user computer/browser was opened. Aim lab/device output remains separate.


## 0.5.5 matrix inspection / camera investigation

Read MARATHON-CAMERA-NOTES.md for the source hash, static code anchors, A/B/C
position evidence, interpretation limits and exact next two-sample test.
Added generic mat4f32 (64-byte) inspection, memory-order display and persistence.
The user already confirmed the 0.5.4 controlled target tests, including scaling,
worked; do not ask for another successful report. The supplied three-entity
report is measured evidence; larger-load latency was not independently captured.
The current game candidate remains suspected; no Marathon adapter/entity/bone
source or live input route is implemented. User computer/browser was not opened.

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
