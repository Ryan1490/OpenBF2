# OpenBF2Enhanced

The list of all the changes, by theme, is on the [home page](.github/README.md); this page gives details on some of them.

The code is based on [kr4uzi/OpenBF2](https://github.com/kr4uzi/OpenBF2), for its native x64 client, and adds the changes needed
to play the AIX_Extended mod (with bots), plus deliberate gameplay and presentation changes. Pull requests go to
[B2BF/OpenBF2](https://github.com/B2BF/OpenBF2). Everything else is upstream unchanged; read [README.md](README.md) and [docs/building.md](docs/building.md) first.

## Branches

| Branch | Content |
| --- | --- |
| `main` | Mirror of `upstream/main`. Never modified here. |
| `fix/<topic>` | A correction of a reconstruction difference from retail BF2 1.50, based on `upstream/main`, with PE evidence. Candidate for a pull request. |
| `b2bf/<topic>` | One correction, based on the `main` of B2BF/OpenBF2, ready for a pull request there. |
| `feat/<topic>` | A deliberate non-retail change, marked `[CHOSEN, not recovered]` in the source. Not proposed upstream without an issue discussion. |
| `OpenBF2Enhanced` | The playable build: `upstream/main` plus every `fix/` and `feat/` branch, merged without fast-forward. |
| `OpenBF2Enhanced-test` | `OpenBF2Enhanced` plus the changes still being play-tested. |

Release packages are tagged `enhanced-<n>` on `OpenBF2Enhanced`. Each lists its changes and SHA-256 sums; the tagged commit is the
corresponding source. No game content (EA) and no mod content is stored in this repository.

## Changes from upstream

| Branch | Kind | Effect |
| --- | --- | --- |
| `fix/level-strategies-either-or` | Reconstruction fix | The level's `AI/Strategies.ai` replaces `AI/AIDefaultStrategies.ai` and `AIDefaultStrategiesAdd.ai`, as in retail (`BF2.exe` 0x4F441B / 0x4F44E1, `bf2_w32ded.exe` 0x46A55D / 0x46A62C). Upstream ran both, which executed shared strategy cores such as ESAI's twice and ended bot games at load. |
| `fix/client-commander-byte-compare` | Reconstruction fix | The client compares the low bytes of the commander slot and the sender for artillery, UAV and supply requests (`BF2.exe` 0x5404A8 / 0x54024D / 0x5423BE `cmp al,cl`), so the AI commander's local requests (sender -1) are accepted while no human commands. The dedicated server keeps its whole-id comparison. Upstream used the server comparison everywhere and the AI commander never delivered anything. |
| `feat/interp-teleport-guard-100` | Feature | Frame interpolation keeps blending objects that moved up to 100 units vertically in one tick (retail: 4), so steep tracers and fast aircraft are drawn smoothly instead of at 30 Hz. |
| `feat/landinggear-rotation-sound` | Feature | Landing gears play their `RotationRpm` sound. Retail creates it but never starts it for `CID_LandingGearTemplate`. |
| `feat/ignore-parent-rotation` | Feature | `ObjectTemplate.ignoreParentRotation <yaw>/<pitch>/<roll>` (from BF2142) on a RotationalBundle: the fraction of the vehicle's rotation the bundle cancels, so a turret keeps its world heading while the hull turns. Roll is accepted but not applied. |
| `feat/auto-controllers` | Feature | BF2142 autoControllers: `autoControllerTemplate.create <name>` plus its properties (BF2142 names, so its `AutoControllers.ai` loads as is) and `ObjectTemplate.setAutoControllerTemplateName <name>` on a PlayerControlObject. An unoccupied seat then scans, acquires the nearest visible enemy, aims through its own rotational bundles and fires. `operatesAlone 1` = standalone turret; `operatesAlone 0` = helper weapon that works only while someone occupies another seat. Siren, warnings, cloak and flip-out are accepted but not acted on yet. |
| `feat/bot-combat` | Feature + retail AI fixes | Bot combat: aim lead, indirect and air-target fire gates, high-arc restart, fire correction, complete lock before guided fire, flares on launch, aircraft return point and height-map bounds, rearm of small magazines (all in [docs/retail-fixes.md](docs/retail-fixes.md#bot-combat-aix-build-feataix-bot-combat)); jet ground-attack runs (terrain-aware axis, combat-area bounded, `weaponTemplate.bombingAltitude`), afterburner, gun during bomb dives, missiles fired on lock alongside the gun, bots spawning in vehicles (`aiSettings.setVehicleSpawnWeight`, 0.1 by default). Based on `aix` + `feat/auto-controllers`; still writes the `AutoController.log` diagnostics. |
| `feat/sound-impact` | Feature | Sound engine rework: fire loops change pitch and volume exactly at each shot, cut explosions resume in place, the listener follows every drawn frame, sounds no longer jump between speakers, and explosions get room in the mix, a generated low layer and distance effects. Tuned with `sound.setProperty` in `Sound.con`; see `docs/retail-fixes.md`. |
| `feat/bot-helicopters` | Feature | Bot helicopters (`aiSettings.setFlightSystem Advanced`, the default; `Legacy` = retail): a flight controller that anticipates terrain and statics, brakes to its points, keeps clear of other aircraft, evades missiles and learns each airframe in flight (top speed, braking, climb, tilt response, hover collective); roles from the pilot's `equipmentTypeName`; attack helicopters fire from a standoff point (`weaponTemplate.standoffRange`), rise until the target is in sight, fire nose-on and break away from the anti-air; transports land near the goal, drop their passengers and wait at their pad; every helicopter goes home to be repaired below `aiSettings.setHeliRetreatHealth` (or `aiTemplatePlugIn.heliRetreatHealth`); cruise heights `aiSettings.setHeliCruiseHeight` (or `aiTemplatePlugIn.heliCruiseHeight`). Log: `HeliFlight.log`. |
| `fix/bot-unset-stack-values` | Reconstruction fix (defect of the shipped images) | Drivers no longer ignore a free-space ray, nor do bots see through a soldier, because of a local nobody had written ([docs/retail-fixes.md](docs/retail-fixes.md)). |
| `feat/bot-brain` | Feature | A new brain for bots on foot and their squads, off by default (`aiSettings.squadSystem Advanced`, `aiSettings.botSystem Advanced`, `aiSettings.botDifficulty <level>`): bounds from cover to cover, down under shells and heavy fire, positions taken and held, out of a tank's line of fire, round vehicles, wrecks, walls and slopes that the mesh does not know. Settings in the mod's `ai\Brain\*.ai`, every one with a default; logs `BotBrain.log` and `Squad.log`. See [docs/bot-brain.md](docs/bot-brain.md). |
| `feat/bot-bench` | Feature | Simulated clock for AI measurements on the dedicated server; the console of the player who hosts the round reaches `aiSettings`. |
| `feat/navmesh-in-level` | Feature | Each level brings its own navigation mesh for bots, `Levels/<level>/AI/Navmesh.bin`, with settings of its own in its `AI/AI.ai`, and none is made while the game loads unless asked for. `tools/navmesh_cartes.cmd`, the editor and the new menu make them, for a whole mod or one level. For mods with `aiSettings.navigationSystem Advanced`. See [docs/navmesh.md](docs/navmesh.md). |

## Building and running

Build the x64 client as described in [docs/building.md](docs/building.md#native-x64-client) (`msvc-x64` preset,
`bf2_client` target). Run it from a Battlefield 2 1.50 installation root with the mod selected, for example:

```
BF2.exe +modPath mods/Aix_Extended +fullscreen 0
```

The client needs the 64-bit `d3dx9_24.dll` and `d3dx9_25.dll` (DirectX End-User Runtime) and a 64-bit
`BF2OpenAL.dll` for sound.

## Licence

GPL-3.0, as upstream ([LICENSE](LICENSE)).
