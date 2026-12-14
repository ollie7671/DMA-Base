# Controlled two-PC DMA test — GojiWare 0.5.3

This test uses GojiTest.exe, a program we own. It does not interact with Marathon,
other games, input devices or other processes. It publishes its own data only.
The second PC reads that data through the existing DMA backend. It is not a
method of discovering Marathon offsets or a statement about anti-cheat safety.
Keep games closed throughout this test. Do not change firmware or security settings.

## Main PC

1. Extract the complete ZIP into a writable folder. Run only **GojiTest.exe** here.
2. Leave its console open. It starts PAUSED with three entities: X=-4,0,4;
   Y=10; Z=0; HP=100,80,60. The console shows PID, module base and root RVA.
3. It creates **goji-test-profile.json** and **goji-test-session.json** next to its
   executable. Copy the profile to the second PC's extracted GojiWare folder.
   The session JSON is useful diagnostic evidence but is not needed by the reader.
4. Run only one GojiTest instance. Use keys while its console has focus.

## Second PC

Close any old GojiWare, standalone MemProcFS and speed-test application first.
Open Command Prompt in the new extracted folder containing GojiWare.exe, then:

```bat
GojiWare.exe --live "goji-test-profile.json" "C:\Users\ollie\Downloads\MemProcFS_files_and_binaries-win_x64-latest (1)"
```

That runtime path is the user's confirmed folder. Other users must supply their
own matching runtime folder. No separate MemProcFS mount is needed.

Open **Connection** and check for LIVE flat-record adapter / flat-records-v1.
Then open **Visuals > Adapter snapshot**. Players, AI, World and Virtual aim lab
remain independent local fixtures and are NOT evidence of DMA success.
Expected: three boxes with labels Entity 0/1/2 and HP 100/80/60.

## Cross-PC checks

| Key on main PC | Expected second-PC behavior |
|---|---|
| H | Entity 0 HP toggles 100 / 25 |
| P | Positions move; press again to pause |
| 1 | Only Entity 0 remains |
| 0 | No entities; world remains valid |
| 3 | Three entities return |
| C | Camera mirrors horizontally; left/right positions swap |
| R | Paused original positions, normal camera, three entities and original HP |
| Q | Target exits; disconnect GojiWare afterward |

Start with paused R and H checks. Send a screenshot of Adapter snapshot and
Performance > Copy report. Test movement after the basic checks succeed. Timings
measure this controlled pipeline; they do not predict performance in a game.

Before restarting the target, disconnect GojiWare. After restart, reconnect to
resolve the new PID/base. The profile uses a module-relative root, so ASLR does
not require manual address editing when the EXE is unchanged. Regenerate/copy
the profile after replacing or rebuilding GojiTest.exe. Do not rename the EXE.

## Implementation and limitations

The generated profile derives offsets from compiled offsetof/sizeof and uses
flat-records-v1. Root and record layout assertions and decoder tests guard the
contract. The root pointer is exported as GojiTestRoot; no game signature scan
or secret offsets are used. Records contain position and health; the existing
adapter estimates a head point using a 1.8-unit height. This phase does not test
DMA-read bones, shield or loot, nor physical mouse output.

Camera is a simple orthographic test matrix, Z-up; it tests projection conventions
and camera updates, not perspective/ADS behavior. A paused scene is deterministic.
Moving updates are not an atomic multi-read snapshot; external readers can see
intermediate values. A production adapter needs an explicit coherence strategy.

The console is a data publisher, not a 3D renderer. It updates around 16 ms and
prints state about every 200 ms. Keys are local console input only. Errors remain
visible. No drivers, network services, system input injection or remote writes
are installed or performed by GojiTest.exe.
