# Local (no-DMA) probing on the game PC - 2026-12-19 pivot

User decision (2026-12-19): stop using DMA/FPGA reads to *discover* offsets.
Marathon will be installed on this PC (the one with Ghidra, Steam and the
FPGA) so the game can be probed directly; the DMA pipeline stays for the
live ESP on the second side.  BattlEye flagging on a throwaway account is
accepted.

## What is already on this PC

- Ghidra 12.2: `C:\Users\ollie\ghidra-install\ghidra_12.2_PUBLIC`
  (`support\analyzeHeadless.bat`, JDK `C:\Users\ollie\ghidra-install\jdk-21.0.13.1+2`).
  REA MCP server is also connected in the agent session.
- Python 3.14 with capstone, unicorn, numpy, pefile; MSVC BuildTools 14.44;
  Windows SDK 10.0.26100.0 (user-mode only).  **No WDK**: `Windows Kits\10`
  has no `km` headers/libs, so a kernel driver needs a WDK install (winget is
  available at `%LOCALAPPDATA%\Microsoft\WindowsApps\winget.exe`).
- Steam client installed (`C:\Program Files (x86)\Steam`, account ollie7671
  remembered) but Marathon is not in its libraries yet.
- `ref\~*.tmp` = ref payload DLLs, Ghidra analysis in `%TEMP%\opencode\bones`
  (docs/REF-PAYLOAD-ANCHORS.md has the anchor signatures + snap9 results).

## Tool: `scripts/local_probe.py` (read-only, user-mode, no driver)

`OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION)` + `ReadProcessMemory`
+ `VirtualQueryEx` + `EnumProcessModulesEx`.  Nothing is written, no threads
are touched, no DLL is injected.  Commands (game running locally):

| command | what it does |
|---|---|
| `info <proc> [module]` | pid + module list (base, size) |
| `regions <proc>` | private readable regions (VirtualQueryEx) |
| `read <proc> <hexaddr> <size>` | hex dump |
| `sig <proc> <module> <pattern> [max]` | byte pattern with `??` wildcards in .text |
| `anchors <proc> [module]` | resolves ref's three anchors live: PlayerArray, master table, poolB (signature scan of .text + ref's validation rules) |
| `posedump <proc> [MB]` | heap sweep for the 0x50 pose descriptor (count 70..160, unit root quat, root w=1.0, heap bone ptr) - the old heap-sweep signature |
| `image <proc> <module> <out>` | dump module image as mapped in memory (for Ghidra / REA) |

`anchors` was verified against snap9 through a read shim (same code path):

- PlayerArray global RVA `0x34f047c0` -> ptr `0x1bbe160a600`, stride `0x370`,
  count `0x20` (two more loose candidates pass the ref check in snap9:
  RVA `0x35121260` stride 0x538 count 26, RVA `0x34f35100` stride 0x270
  count 3 - pick the one whose stride is 0x370).
- master-table globals RVA `0x34600f28` (ptr) / `0x34600f30` (stride) /
  `0x34600f38` (count) -> ptr `0x1bbe22cee80`, stride `0x150`, count `4983`.
- poolB global RVA `0x3659b6b0` -> pool `0x1bac959f000`, descriptor table
  `0x1bac959f080`.

## Plan once Marathon is installed locally

1. Start Marathon, enter the social hub; `python scripts/local_probe.py anchors Marathon.exe`
   - confirm the three anchors are the same values as snap9 expects (they are
   build-specific RVAs; the signatures self-heal shifts).
2. `posedump Marathon.exe` -> live pose-descriptor copies; `image Marathon.exe
   marathon_mem_local.bin` -> fresh memory image for Ghidra/REA decompile of
   the owner code.  Ghidra can also open the disk exe statically (no game
   needed, zero BE exposure).
3. Handle route: ref resolves handles through `FUN_180151b10` (index =
   h & 0x1fff, descriptor = (h>>13)&0x3ff); its entity JSON has `pose_handle`
   (+0x38), `pose_entity` (+0x48), `hull_entity` (+0x50).  In snap9 the 375
   valid handle-pool descriptors show no pose/skeleton layout in their first
   64 entries; the skeleton owner is still open.
4. Fold any confirmed chain into `skeleton_feed.hpp` (array fast path already
   works for positions/head/torso/top; bones still come from the transient
   0x50 pose descriptors).

## BattlEye notes

- Static decompilation of Marathon.exe on this PC cannot be flagged: the game
  and BattlEye are not involved.
- Local `OpenProcess + ReadProcessMemory` on the running game is ordinary
  user-mode read access; a same-PC debugger / driver is more visible and may
  get the account flagged (accepted, throwaway).
- Kernel driver option: a read-only `.sys` (e.g. MmCopyVirtualMemory style)
  needs the WDK; RPM is sufficient for reads unless BE blocks handles.
