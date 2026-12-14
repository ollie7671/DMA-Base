# Sources and reuse decisions

Inspected source references (2026-12-14):

- MemProcFS C API: https://github.com/ufrisk/MemProcFS/wiki/API_C
- Official header: https://github.com/ufrisk/MemProcFS/blob/master/includes/vmmdll.h
- MAKCU C++/C API reference: https://makcu-cpp.k4tech.net/
- MAKCU firmware documentation: https://makcu.com/en/api/
- User-supplied reference commit:
  https://github.com/Luis-Muller-Larp/fork-remove/tree/18fd3ef997de1e7231d3d5bb0390f5f3dac70038

The reference commit's `DMA/Process.h` creates a scatter handle per helper call,
prepares one range, executes and closes it. This baseline instead retains a
handle across batches and queues multiple independent ranges where appropriate.

The reference worker separates update intervals for camera/players/discovery.
That is a useful architecture reference, but its intervals are not evidence of
achieved latency. Its `-norefresh` setting is not copied into the baseline.

`Makcu/MyMakcu.cpp` is a small connect/info wrapper and returns false even after
its success path. This baseline uses the SDK return codes and has failure-path
tests rather than copying that initialization function.

Reference license: MIT, Copyright (c) 2025 CyNickal Software. No reference-fork
implementation files or precompiled binaries are incorporated. If future work
copies substantial portions, preserve its actual license and notices.

The SDK declarations used for the MAKCU contract test were read from
`Dependencies/Makcu/include/makcu/makcu_c.h` at the pinned reference commit.
The referenced MemProcFS header identifies itself as version 5.15. SDKs are not
bundled; compile against and record the versions actually installed by the user.

## Bundled dependency

`vendor/json.hpp`: nlohmann JSON, with upstream license in
`vendor/JSON-LICENSE.txt`, carried forward from the user's existing project.
The baseline's own code is separate from this dependency.

## ABCurves addition

https://github.com/optima-manent/ABCurves/tree/e197441f8d343d3b4a4069c7cae20764d0953d15

Bundled subset: native C renderer, its tests/docs, selected renderer model and
model manifest. License: MIT, Copyright (c) 2026 Optima Manent. License text and
dataset-license notice are preserved under `vendor/abcurves`; no dataset is
included. The 24 upstream files are unchanged and recorded in `SOURCE.json`.
The wrapper, build integration and baseline tests are separate new files.

The model is 44,484 bytes with SHA-256
`405c34bceb55485dfd6bd3c0368bce079feea680a64c6b261904ef5b4713e240`.
Its C loader checks format, CRC and source identity; our CMake configure step
also checks the pinned model SHA-256, and `verify-abcurves.py` checks all copied
files against the supplied manifest. These checks detect accidental changes;
the manifest itself is not a signed trust root.


## Desktop addition (0.3)

Official Dear ImGui docking:
https://github.com/ocornut/imgui/tree/8e37352da450748cb038ea9f80b5d320be070ac2

The 15 upstream files in vendor/imgui are unmodified. SOURCE.json records
SHA-256 values and git blob identities were checked when retrieved. Its MIT
license is preserved. This pinned revision identifies itself as 1.93.2 WIP;
updates require a deliberate compatibility/build review.

See reviews/CYNICKAL.md for the exact additional files reviewed. We did not
claim or perform an audit of every file in the reference repository.

The cross-build used official SDK declarations at MemProcFS
4ab7925a6afea1d269f472f615a2014efadc16ad and LeechCore
23f1919853d4e365e6873576e0f58176c84f81a4. The download helper pins SHA-256 values
and retrieves their original licenses. The headers and runtime DLLs are not
vendored; preserve upstream license obligations when distributing dependencies.

Windows cross-compiler: official mstorsjo/llvm-mingw release 20261202,
ucrt-ubuntu-22.04-x86_64. Compiler binaries are not part of this repository.
