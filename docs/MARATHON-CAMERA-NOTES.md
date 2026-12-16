# Marathon 249529 camera investigation

## Build 249798 re-derivation — 2026-12-16

The live game updated to `249798.26.12.10.2300.gol_retail.rc` (Dec 10); the
249529 PE and its RVAs are stale. Live module base was `0x7FF72D360000`, image
size unchanged (`0x3ACEF000`), live `.text` at RVA 0x1000 differed from the old
PE and the old camera RVA held different code.

A read-only flat dump of the live module (new `offset_scout dumpmodule`) was
scanned offline. Findings for 249798 (RVAs):

- `Camera xyz: (%0.3f, %0.3f, %0.3f)` moved to `0x32F02540`.
- The diagnostic block is at `0x3057653d..0x3057658d`: `[rdi+0x10]` then
  `[rax+8]` then float32 at `+0xBE0/+0xBE4/+0xBE8` — field layout unchanged.
- The 64-byte matrix copy routine at `0x2F775ACE` still stores view at `+0x10`,
  projection at `+0x50`, 16 bytes at `+0x90`, and frustum/position at `+0xBE0`.
- New camera owner global: `0x36AE5358` (`mov rdi,[rip+...]` at `0x3057612d`).

Live chain with root `rva:0x36AE5358`, hops `0x10,0x8`, view `0x10`,
projection `0x50`, position `0xBE0` (vec3f32) returned a valid pair in the
social space: view rotation `(0.9994,0.0109,-0.0328)` orthonormal, projection
`0.7912 / 1.391 / -1 / -1 / -0.15` (16:9, 105 FoV), position
`(-149.797, -78.332, 14.357)`.

Caveat: the owner global is transient. Fresh NOCACHE reads of the slot returned
zero or changed between heap addresses at ~30 ms cadence while cached reads kept
one pointer per ~1 s; only non-zero values resolved to a valid camera. Retry on
null when sampling. This is a live-camera candidate for 249798; screen alignment
and entity layout are still unvalidated. `profiles/marathon.template.json` now
records the 249798 root/build with `ready:false`.

Status: camera candidates under investigation; no validated entity adapter or
active-camera claim. `profiles/marathon.template.json` (GojiWare 0.5.8) records
the suspected camera chain below with the generic `chained-records-v1` adapter;
its entity fields are unset and `ready` is false. This note records evidence so
another agent can resume without repeating hardware tests.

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
Object+0x10 and +0x50 are specific 64-byte matrix candidates. The live evidence
below supports their view/projection roles. Full multiplication order, temporal
jitter and applicability to the active gameplay camera remain unverified. +0x90 is a possible position duplicate.
No field has been added to a runnable game profile.

A separate routine at 0x31C53000 sets named DLSSG CameraViewToClip,
ClipToCameraView, CameraUp/Right/Fwd and other parameters from its fifth argument.
Its caller at 0x2FE11958 passes a stack object; the visible setup zeros several
camera fields. Its field offsets therefore are NOT replacements for offsets in
our candidate object and do not establish a stable live pointer path.

## Live matrix results — 2026-12-14

The initial A/B view submissions were the same request/timestamp; do not count
that duplicate as evidence. The subsequent fresh request 6 changed orientation.
For the two distinct samples, the 3x3 blocks are approximately orthonormal
(maximum error about 2.3e-7) and determinant approximately 1. Under the row-vector
view convention, origin `-translation * transpose(rotation)` is:

- A: (-150.16190743, -70.91415869, 13.72432909).
- Fresh B: (-150.16195019, -70.91412172, 13.72432927).

The origins differ by approximately 0.00005652 units while orientation changes
about 177.84 degrees. This strongly supports a view transform. These were not
simultaneous with the older position samples and do not prove final screen alignment.

All projection samples have the perspective pattern, in reported memory order:

```
sx  0   0                    0
0   sy  0                    0
0   0  -1.0000026226043701   -1
0   0  -0.15000039339065552   0
```

| Request | Applied setting / correction | sx | sy | Derived H angle | Derived V angle |
|---|---|---:|---:|---:|---:|
| 7 | 105, earlier sample | 0.82727199792861938 | 1.4707056283950806 | 100.799996 | 68.427151 |
| 8 | Still 105; user had NOT applied 95 | 0.79117035865783691 | 1.3909516334533691 | 103.299999 | 71.427153 |
| 10 | 95 applied | 0.93742185831069946 | 1.6399797201156616 | 93.699986 | 62.746640 |
| 11 | 105 applied again, no mouse movement | 0.79117035865783691 | 1.3909516334533691 | 103.299999 | 71.427153 |

Angles use `degrees(2 * atan(1 / scale))` for this symmetric matrix pattern.
Request 11 is fresh (new request/time) and all 64 bytes match request 8.
The changed matrix responds repeatably to the applied setting. Mouse movement
was not needed to reproduce the request-8 matrix.

Observed numerical hypothesis: removing 2.5 degrees horizontally and 3 degrees
vertically from requests 10/11 produces a 16:9 pair. The resulting horizontal
angles are approximately 0.96 times the setting. Request 7 matches the narrower
105 pair. This does NOT justify a hardcoded 0.96 multiplier or angle subtraction.

## Static follow-up: two projection variants

At camera-building routine 0x2F7AC500, destination is the first argument and a
margin parameter block is the third. At 0x2F7AD343, projection constructor
0x2F52AB90 produces the matrix copied to destination+0xC0 (64 bytes).
At 0x2F7AD361..0x2F7AD37F, parameter+4 and parameter+8 are each doubled and
added to the horizontal and vertical angle inputs. Helper 0x30700FF0 computes a
ratio from the two half-angle tangent results. The second projection constructor
call at 0x2F7AD469 writes destination+0x140. These are two projection variants,
the second expanded relative to the first on this path; they are not proven to
be the final rendering matrix for the selected runtime camera.

Captured scalar constants and code references:

| RVA | Captured float32 | Evidence |
|---|---:|---|
| 0x34F7E058 | 1.25 | Fragment 0x19BA75BB multiplies into parameter+4 |
| 0x34F7E05C | 1.5 | Same fragment multiplies into parameter+8 |
| 0x34F7E064 | 1.0 | Alternate branch 0x2F7AC919, parameter+4 |
| 0x34F7E068 | 1.0 | Alternate branch 0x2F7AC936, parameter+8 |
| 0x32E44DE0 | 0.01745329238474369 | Degree-to-radian factor loaded on alternate branch |
| 0x32DE3D30 | 0.5 | Half-angle factor in constructor/helper |

The 1.25/1.5 constants and explicit doubling are consistent with the observed
2.5/3-degree difference. The incoming XMM9 multiplier in fragment 0x19BA75BB and
the exact live branch have not been fully traced. Constants are captured values,
not proof of current runtime settings or a universal correction.

## Source record versus sampled output

Routine 0x314AD640 selects source entry
`[owner+0x499D10] + index*0xEA30`, with count at owner+0x499D18 (processed count
is signed and capped at 32). It selects output entry
`[[owner+0x10]+0x8] + index*0xE1E0` and calls 0x316643D0.

The latter copies an input camera into sourceEntry+0x10 through 0x3105DC70.
Copy instructions at 0x3105E0D8 preserve input+0xC0 and input+0x140 at identical
relative offsets. Thus the source entry contains matrices at +0xD0 and +0x150.
At 0x316644E9, sourceEntry+0xD0 is copied to the projection argument ultimately
stored at outputEntry+0x50, the field already sampled by the user.

Important unresolved point: the sampled output sometimes matches the expanded
angles, but this copy path uses the input camera's +0xC0. An upstream variant
selection/update or another writer remains unresolved. Do not equate +0x150
with a guaranteed screen-correct matrix, and do not claim the entire producer
chain is understood. The global root's compatibility with this owner layout
also needs live validation; its contents and pointed-to heap are absent from PE.

## Source comparison completed

The count check returned 3 (4/4 bytes) at module base 0x7FF624130000. Subsequent
source A (+0xD0), source B (+0x150), and existing output (+0x50) each returned
64/64 bytes. Requests 3, 5 and 6 were distinct; all three matrices matched exactly:
sx=0.82727199792861938, sy=1.4707056283950806, with the prior perspective depth
terms. Their effective aspect ratio is 1.7777776017; angles 100.799996/68.427151.
This matches old request 7, not the expanded old requests 8/11.

Samples span 86.623 seconds and have different intermediate allocations. They
support the source/output relationship in the sampled state but do not prove
same-frame coherence, permanent equality, active camera identity, or absence of
the expansion path. Do not repeat these manual samples or apply a fixed correction.
Evidence is recorded in GitHub issue #3 comments 7722445144 and 7722507769.

## Next: 0.5.6 screen alignment

Follow CAMERA-ALIGNMENT.md. A separate diagnostic panel captures the adjacent view
and projection in one 128-byte final read, then projects a fixed test point using
the explicit convention under test. No entity reader or physical input route is
added. Same-range reading reduces skew but is not atomic. Start with turning in
place; an arbitrary ray depth cannot validate landmark depth while walking.

## Tooling checkpoint

0.5.5 adds generic mat4f32 inspection: one 64-byte final read, all sixteen
components preserved in memory order, four components per display line. It
rejects incomplete/non-finite interpretations and retains successful raw bytes
for diagnosis. Saving/recording preserves the type; existing types retain their
numeric enum values. This is an inspection update, not working Marathon ESP.
