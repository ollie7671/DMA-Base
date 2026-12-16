# Guided capture demo — GojiWare 0.5.7

This is a synthetic diagnostic workflow, not a game-offset finder. It does not
monitor keystrokes, automate gameplay, send MAKCU commands or read a game process.
The downloadable guided-demo executable is compiled without the live MemProcFS
backend. Existing repository components are separate from this capture feature.

## Run

1. Extract the entire ZIP into a new folder; keep your existing installation.
2. Run `RUN-DEMO.cmd` (or `GojiWare.exe` without arguments).
3. Open **Diagnostics > Guided capture**.
4. Click **Use demo probes**. This selects fixture position and health and fills
   the build label `fixture`.
5. Optionally edit the instructions, seconds per step, interval and session notes.
6. Click **Start guided capture**. A banner shows the step, countdown and next
   instruction. It remains visible when the main menu is hidden. Keep the app
   visible: minimizing stops the run and saves a partial report.
7. After completion, use **Copy report path**. Send that JSON if you want the
   synthetic capture checked. You can add a note for a missed/interrupted step.

The default schedule is 37 seconds: ready, still, forward, stop, approximately
180-degree turn, still, forward, stop, look up, look down, still. These are example
instructions; **the fixture values animate independently of your actions**.
You do not need to open a game or physically follow the movement instructions
for this demo. It validates the timing and reporting workflow only.

## Files and limits

Reports save automatically under:
`%LOCALAPPDATA%\DMA-Base\guided-captures\guided-<timestamp>.json`

Stop, disconnect, minimize and normal application exit save a partial report.
A crash or forced process termination can lose an unfinished run. A save failure
leaves the report in memory and blocks a new capture until **Retry save** succeeds.
Post-run notes update that report. Reports are not uploaded automatically.

- Two fixed synthetic probes in the UI; up to 24 editable instructions.
- Each step: 1–60 seconds; total: at most 180 seconds.
- Requested sampling interval: 100–1000 ms. Actual timing is included.
- Maximum 12,000 sample rows, 10 MiB of serialized sample payload and 512 events.
- Final JSON includes the schedule, prompt presentation events, samples, actual
  start/end times, read failures, step-boundary crossings and per-step summaries.
- Instructions shown are not proof that the user performed the action.
- Samples are sequential, not an atomic snapshot. A sample crossing a step
  boundary is explicitly marked.
- Summary changes compare successive successful raw values within each step;
  they do not establish that a value is position, camera, health or any other
  semantic field. No candidate is automatically promoted to validated.

The core has fixture-based behavioral tests. Windows x64 compilation is checked;
Windows graphics and interaction still require a manual runtime test.
