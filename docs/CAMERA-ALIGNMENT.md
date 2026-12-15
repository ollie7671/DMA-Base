# Camera alignment diagnostic — GojiWare 0.5.6

This checks a suspected camera using a fixed diagnostic marker. It does not read
players, AI, health or bones. It does not send input or write to game memory.
Use the existing two-PC/fuser arrangement. No changes to the main PC are required.

## Start

1. Extract the complete new Windows ZIP into its own folder on the second PC.
   Keep your existing MemProcFS runtime folder. Close the older GojiWare,
   standalone MemProcFS and DMA speed-test programs first.
2. On the main PC, use the same controllable area and apply 105 FoV. The preset is
   for user-reported build 249529; if the installed build changed, stop and report
   that rather than treating a readable matrix as proof of compatibility.
3. In a command prompt in the extracted GojiWare folder, run:

```bat
GojiWare.exe --inspect Marathon.exe Marathon.exe "C:\Users\ollie\Downloads\MemProcFS_files_and_binaries-win_x64-latest (1)"
```

GojiWare connects directly; no M: drive is needed. If connection fails, use the
existing startup log paths. Do not start another DMA application concurrently.

## First check: turn in place

1. Open **Diagnostics > Camera alignment**. The candidate preset is root RVA
   `0x36AE5348`, offsets `0x10 0x8 0x10` (read pointer, then add each offset).
   These are suspected fields, not a validated game profile.
2. Click **Start camera check**. Expect **128 / 128 bytes**, a finite camera
   origin, and a successful pair status. If invalid/stale/error appears, copy the
   camera report and stop; don't substitute offsets or change matrix conventions.
3. On the main PC, stand still and aim at a distinctive stationary landmark.
   On the second PC, leave Ray depth at 10 and click **Pin ray marker**.
4. In GojiWare Settings, select the fuser display matching the game's resolution
   and aspect ratio. Use **F11** for fullscreen and **Insert** to hide the menu.
   These keys require focus on GojiWare on the second PC. The window is opaque
   black for the existing fuser setup; it is not an injected transparent overlay.
5. Turn gently left/right, then up/down, without walking. The cyan marker should
   remain over the selected landmark if the camera convention and screen mapping
   align. At the instant of pinning it is expected at center; that fact alone
   proves nothing. Watch its behavior after turning.
6. Press Insert on the second PC to return to the panel. Click **Copy camera
   report** and send it with a short observation (stays aligned, drifts, moves the
   wrong way, disappears, or never appears). A photo/screenshot of the fused view
   with the mismatch is useful if available.

The ray marker has a chosen depth, not a measured landmark position. Walking,
camera bob, third-person camera offsets or camera translation during turning can
cause parallax against a landmark at a different depth. Do not interpret that as
proof of incorrect offsets. This initial check is strongest for rotation.

## Optional movement check, after rotation agrees

**Pin camera origin** stores the current camera's world position. Step back and
look toward the old location at approximately camera/eye height. The point starts
at the near plane and is initially hidden; it is not a ground marker. A precisely
known world point can instead be entered into **Known world point**. These checks
can test translation, but an approximate visual landmark is not exact ground truth.

Clear/re-pin after respawns, scene changes, camera switches or settings changes.
Do not walk during the initial ray-marker check just to force it to line up.

## Acquisition, interpretation and limits

- A dedicated request channel uses the same acquisition worker/Backend. There are
  three dependent pointer reads followed by one contiguous 128-byte value read:
  view at entry+0x10, projection immediately following at +0x50.
- Requests are scheduled no faster than every 33 ms. Renderer consumes completed
  samples; no DMA work happens in the render loop. Actual rate depends on hardware
  and worker availability; no 120 Hz camera-rate claim is made.
- One range reduces cross-sample skew, but is NOT an atomic game snapshot. Page
  transfers, moving roots or engine updates can still yield inconsistent contents.
- Convention under test: memory-order row vectors, world * view * projection,
  rigid affine view, camera looking down -Z, perspective depth 0..1. Invalid
  affine/orthonormal/perspective data is rejected. No FoV correction is applied.
- Draw nothing for failed/non-finite samples, points behind the camera, clipped
  points or samples aged 250 ms or more. A failed sample clears the pinned marker;
  Stop, disconnect/reconnect and source reconfiguration also clear it.
- Current field guesses cannot establish active slot or world generation. Root
  chains are re-resolved each time. The user must clear/re-pin after a scene change.
- The Copy camera report includes raw bytes, addresses, source metadata, both
  matrices, derived origin, pinned point, viewport, freshness and read timing.
  It does not mark any offset validated. Reports are copied only when requested.
- A new generic `camera_pair_f32` inspector type preserves all 32 float32 values.
  Its existing candidate/recording serialization remains available. The camera
  panel's dedicated channel is not automatically added to the recorder; use its
  Copy camera report for this test.

Portable tests cover read layout, short/non-finite failures, transform order,
rotated/translated cameras, off-axis projection, clipping, freshness and recording
compatibility. Windows cross-compilation is not Windows visual or hardware testing.
