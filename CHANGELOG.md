# Changes

## 0.2.0

- Added a pinned, unmodified ABCurves native C renderer and selected model.
- Retained upstream license, model manifest and per-file source hashes.
- Added a C++ wrapper with model/profile ownership, explicit stream lifecycle,
  Q16 input validation and cancellation on errors.
- Connected renderer report dispatch to the existing Mouse interface, usable
  with DryRunMouse and MakcuMouse.
- Added an optional CMake feature, portable build/check script, upstream and
  wrapper tests, and a synthetic dry-run demo.
- Documented the distinction between movement rendering and target planning.

No game-specific aiming, bone reader, learned Continuous/Static planner or
prebuilt Windows executable is introduced in this version.

## 0.1.0

Initial DMA transport, MAKCU wrapper, Windows ESP demonstration, profile format,
sample game adapter, tests and porting notes.
