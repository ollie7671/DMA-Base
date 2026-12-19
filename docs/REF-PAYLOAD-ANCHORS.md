# ref payload analysis - anchor signatures (2026-12-19)

The ref launcher is a .NET UI only (previous note); the real cheat is a native
x64 DLL that the launcher writes to `ref\~*.tmp` (MZ, ~126,731,776 B, `.text`
RVA 0x1000 size 0x30334c, base 0x180000000, compiled Dec 15 2026 14:09:46 -
matches the `[main] Marathon DMA starting, DLL compiled Dec 15 2026` log line).
46 copies exist; `ref\~328448281.tmp` (Dec 18 16:20) is the newest.  A private
copy (`%TEMP%\opencode\bones\ref_payload.dll`) was imported into Ghidra 12.2
(project `%TEMP%\opencode\bones\ghidra_ref`, 10,194 functions) and the anchor
resolver `FUN_18015de10` was decompiled.

## Anchors ref resolves at runtime (signature scan of game .text)

The resolver scans the unpacked game `.text` for three byte signatures and
validates the candidate globals; it self-heals a +/-0x40000 `.data` shift by
page probing.  `FUN_1801725d0` validates a PlayerArray header (0x20 bytes:
heap ptr at +8, stride u32 at +0x10 in 0x40..0x2000, count u32 at +0x14 in
1..0x40 and <= stride).  `FUN_180172670` validates three separate globals
(qword heap ptr, u32 stride 0x40..0x2000, u32 count 1..50000).
`FUN_180172530` validates the handle-pool global.

| anchor | signature string (RVA in ref payload) | ref resolver |
|---|---|---|
| PlayerArray | `48 83 EC 40 48 8B 05 ?? ?? ?? ?? 48 8D 3D ?? ?? ?? ?? 48 8B 48 08 48 8B 59 10 48 8B CF E9` (0x3c23d0) | `FUN_18015de10` @ 0x15df33 -> `FUN_18015d900` |
| master table ("roster") | `48 8D 64 24 08 4C 8B 05 ?? ?? ?? ?? 48 8B 15 ?? ?? ?? ?? E9` (0x3c1ef8) | `FUN_18015d3b0` -> `FUN_180150800` |
| poolB (handle pool) | `41 81 E0 FF 1F 00 00 C1 F8 0D 8B D0 0F B7 C0 81 CA 00 00 FC 0F C1 EA 12 23 D0 48 8B 05 ?? ?? ?? ?? C1 E2 06` (0x3c2430) | `FUN_18015d900` |

Health/AI logs: `FUN_18016fb60` ("Health layout found ..."), `FUN_18014e780`
("Wide AI stat search ..."); the search walks 0x3800-byte chunks and looks for
the dword 0x778 at +0x6c8 as a "stat table" signature.  The shell/hull list is
`FUN_180160220` ("Unknown %s hull layout ...; skeleton suppressed").  Entity
debug JSON (`FUN_1801c1e10`) shows per-entity fields including `pose_handle`
(u32 +0x38), `pose_entity` (u64 +0x48), `hull_entity` (u64 +0x50),
`shell_pose_entity`, `shell_hull_entity`.  Handles resolve through
`FUN_180151b10` (index = h & 0x1fff, descriptor = (h>>13)&0x3ff).

## Verified against snap9 (19 GB memory snapshot, build 249798)

Signatures scanned over the snap9 module `.text` (base 0x7ff72d360000):

- PlayerArray sig: 23 hits; valid candidate global **RVA 0x34f047c0**
  (header: ptr 0x1bbe160a600, stride 0x370, count 0x20) - the known array.
- master-table sig: 2 hits; valid candidate global **RVA 0x34600f28**
  -> data ptr **0x1bbe22cee80**, stride **0x150**, count **0x1377** (4983
  entries; entries 0.. carry an index-like pattern, 32 slots in the first
  0x20, the rest other records).
- poolB sig: 3 hits, all `mov rax,[rip+...]` -> **RVA 0x3659b6b0**
  = handle pool global [0x3659b6b0] = 0x1bac959f000, desc table 0x1bac959f080.

Note: the older `scout-out/marathon-249798.img` (986 MB memory PE) is from a
different run/build than snap9 - its `.text` bytes at the same RVAs differ
(payload `.text` is the same build as that file though: its own signature hits
decode to sane globals there).  Scan snap9 directly for live values.

## Still open

- Where ref gets the bone/pose transforms for its skeleton ESP (the entity
  records carry `pose_handle`; the heap-sweep pose descriptor is not in the
  first 2 MB of any of the 375 valid handle-pool descriptors in snap9).
- The master-table entries look obfuscated (XOR/hash-like); not decoded yet.
- Live verification needs Marathon running on the target (DMA is live, PID
  absent at time of writing).
