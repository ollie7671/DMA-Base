# ref smoothness + update re-find framework (extracted from payload strings)

## How ref stays smooth (payload perf strings)
- Separate workers with per-stage rates in the perf log:
  `render %.0f Hz | data %.1f ms (peak) | bones %.0f Hz %.2f ms/%d | camera %.0f Hz age %.1f ms gap | entities %.0f Hz loop (peak) | round trips %.0f/s | card %.0f%% (cpuest %.0f%%) fails %.0f/s`
  Live values observed: render 248 Hz, data ~3.4 ms, bones ~137 Hz, camera 250 Hz (age ~1.5 ms),
  entities 144 Hz loop ~0.5 ms (peak 2-5 ms), round trips ~900-1500/s, card 22-36%.
- Budgeted stages: `Entity read time per sample. Budget is 8 ms.` and `Worker time per sample. Budget is 8 ms.`
  -> reads are chunked and capped per tick instead of unbounded sweeps.
- GojiWare by contrast runs one synchronous feed loop (camera + players + AI + loot + name sweeps
  all in the same tick), so any heavy sweep directly adds latency to the ESP frame publish.
  Fix direction: dedicated, budgeted background stages + snapshot publish (double buffered).

## How ref survives game updates / heap randomisation (payload self-check strings)
- `Self-check: PlayerArray %s, poolB %s, master table %s, .data shift %+lld | camera RVA 0x%llX%s, VP +0x%llX | code end RVA 0x%X%s | lanes player +0x%X/+0x%X%s record +0x%X/+0x%X%s | loot panel %s | ...`
- `Camera block moved: view %+lld, VP %+lld bytes from the baked RVAs%s` and
  `Camera block re-found by .data search at RVA 0x%llX, VP +0x%llX (baked 0x%llX, %.0f ms)`
- `Settings block re-found by fingerprint at RVA 0x%llX (baked 0x%llX)`
- `%s field moved: slot +0x%X -> +0x%X (re-found by its check)` and
  `%s field fails its check at slot +0x%X and no unique re-find exists: disabled, fail-safe in use`
- `Loot panel global moved: list block re-found at 0x%llX by the owner tag (count %u); searched marks use it directly`
- `%s position lane: no (cipher, stub) pair decodes all %zu records; positions stay unreadable`
- `re-found after a game update`
=> ref's framework = baked RVAs + `.data` shift + code signatures + fingerprint/owner-tag/sentinel
   validators + fail-safe disabling. Port these validators verbatim into GojiWare's reader core.

## Applied in GojiWare (2026-12-22)
- Name cluster fast path + budget: `direct_skeleton.hpp` tries the 4 observed `desc_table` deltas
  once per anchor (16 small reads) and caps the roster/dynamic sweeps at 8 x 128 KiB chunks per
  tick (previously 96 chunks = 12 MiB/tick, the ~900 ms tick stalls).  Test: `skeleton_scan_test`
  `test_name_fast_path`.
- Shared budget helper: `refcore::budget_sweep` (ref_core.hpp).

