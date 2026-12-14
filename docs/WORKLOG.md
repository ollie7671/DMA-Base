# Work log

## 2026-12-14 — 0.3 desktop baseline

- Preserved the original DMA-Baseline and created DMA-Base as a local Git repo.
- Imported tested v0.2 code and pinned ABCurves; split header/app responsibilities.
- Reviewed the scoped CyNickal UI/config/acquisition files listed in reviews.
- Added official ImGui docking at 8e37352da450748cb038ea9f80b5d320be070ac2.
- Implemented DX11 resource ownership, resizing/quit handling, desktop panels,
  display selection, DPI, explicit VSync, measured performance and Copy Report.
- Implemented named typed presets, bounded names/file sizes, transactional loads,
  temporary-file replacement and conflict-free local hotkeys.
- Fixed the ABCurves CMake source path following the folder reorganization.
- Portable scripts passed; CMake Linux configure/build and all six tests passed.
- Obtained official LLVM MinGW 20261202, built PE32+ x64 executables. Fixed missing
  GDI link dependency and supplied an annotation-only MinGW SAL compatibility
  definition. Official SDK headers are unchanged; a Linux cross-build-only
  Windows.h forwarding shim handles filename case.
- Cross-compiled desktop/GDI/probe against pinned official MemProcFS headers.
  DLL import inspection shows Windows system/UCRT dependencies; no extra MinGW
  runtime DLL is required. MemProcFS is dynamically loaded only for live mode.
- GitHub connector appeared after connection refresh. Verified user repository
  is private with push permission. Upload and CI outcomes are recorded separately.

Known warnings: upstream ABCurves C99 pointer qualifiers on GCC; legacy GDI
aggregate initialization. Neither is evidence of failed tests. No hardware or
Windows runtime testing was available in the Linux build environment.

GitHub repository verified private at ollie7671/DMA-Base. Workflows pin checkout
and upload-artifact action commits; portable CI uses five tests because no
MAKCU SDK is supplied there (six tests ran locally with the contract header).
