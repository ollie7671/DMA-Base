# Build and run

## Prerequisites

- Windows x64 and Visual Studio 2022 or newer with Desktop development with C++.
- CMake 3.20 or newer. Run commands from the baseline root.
- For live DMA: an official MemProcFS SDK include directory containing
  `vmmdll.h` and `leechcore.h`, plus a compatible runtime directory containing
  `vmm.dll`, `leechcore.dll`, and the device-dependent DLLs required by your setup.
- For MAKCU: a matching x64 makcu-cpp SDK header/library build. The include
  directory must contain `makcu/makcu_c.h`. Use its static library or enable
  the shared option for a DLL import library. Match the compiler runtime/config.

Source references are in `docs/SOURCES.md`. Dependency headers and libraries
should come from a versioned SDK build, not arbitrary binary files in a fork.

## No hardware required

```bat
BUILD-WINDOWS.cmd
build\Release\baseline_demo.exe profiles\demo.json
build\Release\dma_base.exe
```

The script configures x64, builds, and runs tests. Executables reside under
`build\Release` with the Visual Studio generator. Other generators may place
them directly under `build`.

## Enable live DMA and MAKCU

Example paths; replace them with your actual SDK locations:

```bat
cmake -S . -B build-live -A x64 ^
  -DBASELINE_WITH_MEMPROCFS=ON ^
  -DMEMPROCFS_INCLUDE_DIR="C:/SDK/MemProcFS/includes" ^
  -DBASELINE_WITH_MAKCU=ON ^
  -DMAKCU_INCLUDE_DIR="C:/SDK/makcu/include" ^
  -DMAKCU_LIBRARY="C:/SDK/makcu/lib/makcu-cpp.lib"
cmake --build build-live --config Release
ctest --test-dir build-live -C Release --output-on-failure
```

For a MAKCU DLL/import-library pair add `-DBASELINE_MAKCU_SHARED=ON` and put the
matching MAKCU DLL beside the executable. The static build does not need that
DLL. Do not mix SDK headers and binaries from unrelated versions.

`MemProcDriver` loads `vmm.dll` from the supplied absolute runtime directory and
resolves its read-only exports dynamically. No `vmm.lib` is required to link
this baseline. It does not disable MemProcFS's normal refresh policy.

## Test MAKCU independently

```bat
build-live\Release\makcu_test.exe COM3 status
build-live\Release\makcu_test.exe COM3 move 10 0
```

The status command only connects/reports/disconnects. The move command makes one
explicit relative move, then disconnects. Choose your actual COM port. Hardware
tests are separate from automated tests. Do not interpret a contract-test pass
as a hardware connection test.

## Live profile

Copy `profiles/game.template.json`, provide real fields matching the documented
`flat-records-v1` layout, and set `ready` true only after validation. Keep `fixture`
false. For a different layout, implement a new adapter first; changing the
profile's adapter name alone will be rejected.

```bat
build-live\Release\dma_probe.exe profiles\my-game.json C:\MemProcFS > report.json
build-live\Release\dma_base.exe --live profiles\my-game.json C:\MemProcFS
```

The probe performs one snapshot and exits. The ESP samples continuously on a
worker. An unavailable root means process-connected but world-not-ready. The
display hides boxes from snapshots older than 500 ms. Use Disconnect then Connect after a process restart; automatic reattachment
is not implemented.

## Portable core tests

On Linux with g++:

```sh
sh scripts/check-portable.sh
```

Optional MAKCU contract test, using SDK declarations and fake implementations:

```sh
g++ -std=c++17 -pthread -Iinclude -Ivendor -I/path/to/makcu/include \
  tests/makcu_contract_test.cpp -o /tmp/makcu_contract_test
/tmp/makcu_contract_test
```

Windows-specific sources need an actual Windows SDK/compiler for compilation.
The portable compiler does not validate those sources.

## Optional ABCurves native motion renderer

```bat
BUILD-WINDOWS.cmd -DBASELINE_WITH_ABCURVES=ON
build\Release\abcurves_demo.exe vendor\abcurves\models\renderer_global_h80.bin
```

The model and C sources are included and pinned, so this option needs no new
SDK download. Its demo is dry-run only. `baseline_motion` is the link target for
new code using the C++ wrapper; add your existing MAKCU SDK link separately when
using a real MakcuMouse. See `docs/ABCURVES.md` for the 256-report profile and
1 ms intent contract. This option does not enable a target-following planner.


## Reproduce the packaged SDK compile

```bat
python scripts/fetch-memprocfs-headers.py build-sdk/memprocfs
BUILD-WINDOWS.cmd -DBASELINE_WITH_ABCURVES=ON -DBASELINE_WITH_MEMPROCFS=ON -DMEMPROCFS_INCLUDE_DIR=%CD%/build-sdk/memprocfs
python scripts/package-windows.py --binaries build/Release --output build/DMA-Base-Windows.zip
```

The helper retrieves pinned official headers/licenses, not runtime DLLs. The
GitHub Windows workflow uses this path. SDK compilation does not verify that a
particular installed runtime is compatible.

For Linux cross-compilation, obtain LLVM MinGW from its official release, set
CMAKE_SYSTEM_NAME=Windows and CMAKE_C_COMPILER/CMAKE_CXX_COMPILER to its
x86_64-w64-mingw32-clang/clang++, and CMAKE_EXE_LINKER_FLAGS=-static. Run the SDK
helper on that host for its case-sensitive Windows.h forwarding shim. Do not
run Windows CTest binaries on Linux without a suitable runtime. The 0.3 package
was cross-compiled; its native Windows visual checks remain outstanding.
