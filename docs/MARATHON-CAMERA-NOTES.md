# Marathon 249529 camera investigation

Status: candidates under investigation; no game adapter or active-camera validation.
This note records evidence so another agent can resume without repeating hardware tests.

## Source and coverage

User-supplied MemProcFS reconstructed pefile.dll, build
249529.26.12.02.1920.gol_retail.staging, 904,980,992 bytes.
SHA-256: 1ca71d5eb34758b97ac93762c145246a049d7b1495a53138f592e5afb34e30ad.
Header/captured image base: 0x7FF703E30000. Addresses below are RVAs unless
explicitly called structure offsets. The binary is retained in the user's supplied
attachment, not in this repository. Its .rdata and _RDATA matched earlier supplied
section dumps. No PDB contents were supplied.

The file is not a process heap capture. Global 0x36AE5348 lies beyond raw-backed
.data (end 0x35440600), so its runtime contents are absent. Some captured code
ranges contain zeros or embedded data; follow instruction boundaries and branches.
Nearest exported names printed by objdump are NOT reliable function identities.

## Position evidence

At 0x315A0DDD, RDI is loaded from module + 0x36AE5348 and null-checked.
The diagnostic block at 0x315A11ED loads [RDI+0x10], then [result+0x8],
then float32 values at object + 0xBE0/0xBE4/0xBE8. The format string at
0x32F022C0 is Camera xyz: (%0.3f, %0.3f, %0.3f).

GojiWare candidate: module-relative start 0x36AE5348, offsets
`0x10 0x8 0xBE0`, type vec3f32. Each offset means read pointer, THEN add offset.
The final offset is a field offset, not another dereference of that field.

User-supplied successful 12-byte samples:

| Sample | X | Y | Z |
|---|---:|---:|---:|
| A stationary | -149.09111022949219 | -64.217201232910156 | 13.724584579467773 |
| B turn without walking | -149.09111022949219 | -64.217185974121094 | 13.724595069885254 |
| C walking | -149.27415466308594 | -71.744796752929688 | 13.724710464477539 |

These support a movement-following position. They do not distinguish a camera
origin from player origin, establish units/axes, or validate restart stability.
The heap addresses changed across samples; re-resolve the chain every sample.
The earlier vec3f64 interpretation was wrong; the code uses float32.

## Matrix and frustum evidence

1. Routine 0x314AD640 uses its owner argument's +0x10 then +0x8 pointer path.
   At 0x314AD6AD..0x314AD6BC it selects an entry at `base + index * 0xE1E0`.
   It passes that entry as R9 to 0x316643D0. Index zero corresponds to the
   unindexed path used by the diagnostic. This does not prove index zero is
   always the active camera or that every owner argument is the global owner.
2. Routine 0x316643D0 preserves R9 in R12; at 0x3166468C it passes R12 as the
   output object to 0x2FB9A1F0. Two stack matrices and a position vector are inputs.
3. At 0x2FB9A91A..0x2FB9A947, the latter routine copies 64 bytes to object+0x10,
   another 64 bytes to +0x50, and 16 bytes to +0x90. It passes the same matrix
   inputs and position to 0x30D8D8F0, with output object+0xBE0.
4. Helper 0x31602700 performs cofactor/determinant-style arithmetic and reciprocal
   scaling, consistent with general 4x4 inversion, rather than a simple transpose.
   0x30D8D8F0 applies it to both matrices, transforms eight corner vectors, divides
   by homogeneous W, constructs six normalized plane vectors, and writes count 6
   at output+0x80. At 0x30D8DD9D it copies the position vector to output+0.

Interpretation: +0xBE0 is the origin at the start of a frustum-like block. The
following vectors are plane data; do not call +0xBF0 a rotation or forward vector.
Object+0x10 and +0x50 are specific 64-byte matrix candidates. Their view/projection
roles, multiplication order, handedness, temporal jitter and applicability to the
active gameplay camera remain unverified. +0x90 is a possible position duplicate.
No field has been added to a runnable game profile.

A separate routine at 0x31C53000 sets named DLSSG CameraViewToClip,
ClipToCameraView, CameraUp/Right/Fwd and other parameters from its fifth argument.
Its caller at 0x2FE11958 passes a stack object; the visible setup zeros several
camera fields. Its field offsets therefore are NOT replacements for offsets in
our candidate object and do not establish a stable live pointer path.

## Next manual check with 0.5.5

No new dump or repeat GojiTest scaling checks are required. On the main PC,
return to the same controllable area used for A/B/C when ready. On the second PC,
close standalone MemProcFS or another application using the card, then launch:

```bat
GojiWare.exe --inspect Marathon.exe Marathon.exe "C:\Users\ollie\Downloads\MemProcFS_files_and_binaries-win_x64-latest (1)"
```

Use Diagnostics > Memory inspection. Preserve the old position candidate and
create a new name: Marathon matrix candidate 1. Set process/module Marathon.exe,
build 249529, module-relative enabled, start 0x36AE5348, offsets
`0x10 0x8 0x10`, and type **mat4f32**. Keep status Suspected and Watch unchecked.
Save the new candidate. Sample once while stationary (A), turn roughly 90 degrees
without walking, then sample once (B). Copy both inspection JSON results.
Expected transfer is 64/64 bytes; finite numbers alone do not validate the role.
Stop and report an error if the pointer/read fails; don't substitute random addresses.

After inspecting those results, candidate 2 uses the same start and first two
offsets but ends in 0x50, also mat4f32. Do not substitute vec3f64 for either matrix.
Changing FOV/zoom, translation, persistence and projection alignment are later
checks after the first matrix's behavior is understood. Do not enable a game
adapter or live aim route based on these candidates.

## Tooling checkpoint

0.5.5 adds generic mat4f32 inspection: one 64-byte final read, all sixteen
components preserved in memory order, four components per display line. It
rejects incomplete/non-finite interpretations and retains successful raw bytes
for diagnosis. Saving/recording preserves the type; existing types retain their
numeric enum values. This is an inspection update, not working Marathon ESP.
