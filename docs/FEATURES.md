# GojiWare feature baseline

The requested feature list is now represented in the framework. The new Players,
AI and World pages use **synthetic data only**. The separate Adapter snapshot tab
retains the existing acquisition preview. It does not gain live game support from
these mock fields. No Marathon offsets, game-specific shell definitions or live
server information were added.

| Requested feature | Testable now | Live dependency |
|---|---|---|
| Players/AI boxes; Full/Corner | Independent category controls and styling | Adapter actor positions/camera |
| Player shell icons/names | Letter icon placeholders and mock names | Shell IDs, names and permitted icon assets |
| Player/AI name and distance | Synthetic labels and scene-unit distance | Names, local position and unit conversion |
| Player/AI health and shield | Independent labels/bars, 0-100 fixture scale | Current/max health and shield semantics |
| Player/AI skeleton | Explicit fixture line segments | Bone transforms, hierarchy and coordinate conversion |
| Backpack rarity | Synthetic rarity labels/colors | Inventory/rarity fields and decoding |
| Visibility | Coming-soon placeholder on visual pages; fixture flags in aim lab | Validated visibility data source |
| Loot and rarity/type filter | Synthetic loot, minimum rarity and type selectors | Loot registry, IDs and classification |
| Server list | Labeled mock table | Authorized server metadata source; no discovery implemented |
| Radar | Synthetic player/AI points relative to origin, fixed axes and range | Local position, orientation and normalized actor positions |
| Head/Neck/Chest/Shoulders/Closest bone | Virtual controller with exact selection or nearest eligible projected bone | Correct bone data from a game adapter |
| Aimbot speed X/Y | Independent angular speed limits in the virtual controller | Game sensitivity calibration and a separately implemented output path |
| Smoothing X/Y | Independent exponential half-lives | Same |
| Snaplines and FOV circle | Optional lab preview guides | No hardware dependency |
| Input passthrough | Bounded virtual report relay, arrow-key/dot test on Misc page | Physical input report source, buttons and device routing; not connected |

Pelvis selection remains available as well. Closest considers all six supplied
bone points (Head, Neck, Chest, Pelvis, Right Shoulder, Left Shoulder). The virtual
lab changes only its own camera. Its counts are not sent to ABCurves or MAKCU.

## New module boundaries

- `visuals/model.hpp`: normalized optional actor fields, skeleton segments, loot,
  server rows, radar origin, fixtures, filtering and bounded virtual report relay.
- `visuals/settings.hpp`: independent Players/AI settings and world filters with
  strict validation. Named presets are in LocalAppData/DMA-Base/feature-presets.
- `ui/visual_panel.hpp`: synthetic controls/previews and virtual passthrough page.
  A game adapter should supply this model explicitly; never fill unknown fields
  with fixture data. Optional shield, shell, backpack and skeleton fields start
  absent on a default actor.

The expanded feature scene is not the acquisition snapshot and is not captured
by the existing recording tool. Recording/replay continues to describe the
separate Adapter snapshot. This keeps synthetic feature data clearly identified.

## User acceptance

Open Visuals > Players, AI and World. Toggle each category's fields; check Full
versus Corner, thickness, loot rarity/type filtering, radar range and mock server
rows. Save/reload a feature preset. In Virtual aim lab, test every bone plus
Closest, independent speed/smoothing axes, snaplines and FOV guides. In Misc,
verify the virtual dot stops responding when relay is disabled or focus is lost.
A real device passthrough session remains future work.
