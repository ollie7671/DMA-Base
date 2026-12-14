# CyNickal reference review

Reviewed 2026-12-14 at commit
`18fd3ef997de1e7231d3d5bb0390f5f3dac70038` of
https://github.com/Luis-Muller-Larp/fork-remove.
Paths below are relative to `CyNickal Software EFT/`.
This is a focused review of the listed files, not an audit of the whole repository.

| Reference | Finding | Decision in DMA Base |
|---|---|---|
| `DMA/Process.h` | Per-helper handle creation, one prepared range, execute and close | Keep persistent handles and phase-level batches |
| `DMA/DMA.cpp` | Refresh policy and singleton/destructor complexity | Use ordinary RAII and normal MemProcFS refresh policy |
| `DMA/DMA Thread.cpp` | Separate camera/player/discovery intervals | Retain thread separation; independent update rates remain future work |
| `Makcu/MyMakcu.cpp` | Initialization returns false even on success | Interpret SDK error codes in own wrapper; contract-test failure paths |
| `GUI/Main Window/Main Window.cpp` | Docking/multi-viewports useful; `Present(0,0)` comment incorrectly says VSync | Use official pinned ImGui; expose main Present sync interval |
| Same file | Unchecked render-target/resize calls, unreleased factory, caller ignores quit result | Checked HRESULTs, ComPtr ownership, explicit quit handling |
| `GUI/Config/Config.cpp` | Named profiles useful; direct truncation, raw name concatenation, conversion can fail after partial mutation | Restricted names, typed transactional load, temporary-file replacement |
| `GUI/Keybinds/Keybinds.cpp` | Contains local and game keyboard paths | Implement configurable local UI-only edge-triggered keys |
| `GUI/Fuser/Fuser.cpp` | Separate black fuser view; game-specific context and display-size assumptions | Select Windows monitor by device identity and use its actual coordinates |

No EFT game reader, object layouts, target-selection code, dependency binaries,
or fork implementation files were copied. The new UI is original application
code around official ImGui backends. Reference repository license is MIT,
Copyright 2025 CyNickal Software; preserve it if substantial code is copied later.

Useful architecture references do not prove throughput, complete entity
coverage or 120 Hz rendering. These require runtime measurements.
