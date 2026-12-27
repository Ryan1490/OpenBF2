# OpenBF2Enhanced

Battlefield 2 on a rebuilt engine, with smarter bots, sun shadows, weather, a new menu and many fixes.
[Version française](README.fr.md)

This is my fork of [B2BF/OpenBF2](https://github.com/B2BF/OpenBF2), built on [kr4uzi's version](https://github.com/kr4uzi/OpenBF2),
which brought the 64-bit client. It is developed with the AIX_Extended mod in mind. You need your own copy of Battlefield 2 1.50:
no game or mod file is stored here.

**See my work:** [all my commits](https://github.com/Ryan1490/OpenBF2/commits/OpenBF2Enhanced-test/?author=Ryan1490) ·
[everything that changed](https://github.com/Ryan1490/OpenBF2/compare/main...OpenBF2Enhanced-test) ·
[my pull requests](https://github.com/pulls?q=is%3Apr+author%3ARyan1490) ·
[technical details](../ENHANCED.md)

> `OpenBF2Enhanced-test` is the branch under test, shown by default. New features are still being played and corrected.

## Bots

- New brain for soldiers and squads: cover, positions held, crews, lifts on request (off by default) ([guide](../docs/bot-brain.md))
- Navigation mesh made by the engine for soldiers and vehicles, stored with each map, with tools in the editor (off by default) ([guide](../docs/navmesh.md))
- Combat: aim lead, fire gates, ground-attack runs, flares, spawning in vehicles ([commit](https://github.com/Ryan1490/OpenBF2/commit/0f22807549))
- Helicopters: flight controller that anticipates the ground, roles, landings, repairs ([commit](https://github.com/Ryan1490/OpenBF2/commit/87408e4262))
- Bots say the automatic voice messages ([guide](../docs/bot-auto-voices.md))
- Automatic turrets from Battlefield 2142 (autoControllers) ([commit](https://github.com/Ryan1490/OpenBF2/commit/ad327f2d8d))
- Automatic turrets that shoot projectiles down ([commit](https://github.com/Ryan1490/OpenBF2/commit/12110cf294))

## Graphics

- Sun shadows for the whole map, trees and buildings included ([guide](../docs/sun-shadows.md))
- Weather during a match: rain, snow, storms, clouds and wind ([guide](../docs/weather.md))
- The engine's own shaders for buildings, vehicles, soldiers and the ground ([guide](../docs/engine-shaders.md))
- Steadier image: less shimmering, softer changes of detail ([guide](../docs/steady-image.md))
- Graphics settings in game, with presets from Original to Ultra ([guide](../docs/graphics-settings.md))
- Fast aircraft and steep tracers drawn smoothly ([commit](https://github.com/Ryan1490/OpenBF2/commit/318b779a71))

## Menu and interface

- New main menu, pause, loading and end-of-round pages in place of Flash ([guide](../docs/modern-menu.md))
- Match rules: number and level of bots, vehicles, regeneration, list of maps ([guide](../docs/match-rules.md))
- Solo and Multiplayer on pages of their own, from 1024 x 768 to 32:9 ([commit](https://github.com/Ryan1490/OpenBF2/commit/eb82ce0575))
- Spawn page: put a kit together, see the place or a squad mate before coming in; bots choose their guns too ([guide](../docs/kits.md))
- Map card, pictures and minimap made by the game ([guide](../docs/maps.md))
- Controls: hold to aim, toggles, raw mouse, parachute on the jump key ([guide](../docs/controls.md))
- HUD pointer drawn at every frame ([guide](../docs/hud-pointer.md))
- A HUD laid out for one shape of screen fits the one in use ([commit](https://github.com/Ryan1490/OpenBF2/commit/7c89b237be))
- Capture zones of their own for vehicles and bots, and box-shaped zones ([guide](../docs/capture-zones.md))

## Sound and radio

- When a mod enables the mix, nearby fighting quiets wildlife and shelter softens the wind ([commit](https://github.com/Ryan1490/OpenBF2/commit/eed5cb065e))
- Sound templates can have their own place in the mix; reports of enemies have a volume and repeat less ([guide](../docs/sound-controls.md))
- Soldiers can gesture in third person when they speak ([guide](../docs/radio-emotes.md))
- From a closed vehicle, soldiers outside are heard over the radio (optional) ([guide](../docs/closed-vehicle-radio.md))
- The Doppler shift is back ([commit](https://github.com/Ryan1490/OpenBF2/commit/4ea2051a62))
- The wind fades out instead of being cut ([commit](https://github.com/Ryan1490/OpenBF2/commit/a4f2d6b400))
- The enemy's radio messages are no longer heard ([commit](https://github.com/Ryan1490/OpenBF2/commit/078fda2738))
- The player hears their own voice without the radio effect ([commit](https://github.com/Ryan1490/OpenBF2/commit/ee709eaaa9))
- Landing gears play their sound ([commit](https://github.com/Ryan1490/OpenBF2/commit/648288a2fb))

## Vehicles and projectiles

- Optional regeneration for soldiers and vehicles ([guide](../docs/armor-regeneration.md))
- Wrecks with physics of their own, and debris that keeps the vehicle's motion ([commit](https://github.com/Ryan1490/OpenBF2/commit/66ab9413ba))
- Projectiles that can be destroyed ([commit](https://github.com/Ryan1490/OpenBF2/commit/1090437d6b))
- Reworked grenade contact ([commit](https://github.com/Ryan1490/OpenBF2/commit/a6ff32b169))
- Explosions also sound like the vehicle or ground beside them ([guide](../docs/secondary-material-effect.md))
- Turrets that keep their heading while the hull turns (Battlefield 2142) ([commit](https://github.com/Ryan1490/OpenBF2/commit/09456b537d))
- Destruction effects no longer skipped by a big hit ([commit](https://github.com/Ryan1490/OpenBF2/commit/2b508dc6ce))
- Soldiers in some open seats can be hit ([commit](https://github.com/Ryan1490/OpenBF2/commit/769870310c))
- Wheels and tracks no longer spin too fast ([commit](https://github.com/Ryan1490/OpenBF2/commit/93d8f12e87))

## Performance and loading

- Faster map loading, shaders and textures prepared ahead ([guide](../docs/loading.md))
- The shader of the terrain is compiled once, no longer at every load ([commit](https://github.com/Ryan1490/OpenBF2/commit/c5fc0bee54))
- Local games: the simulation step is spread over several frames, against stutter ([guide](../docs/split-step.md))
- Soldier poses and line-of-sight tests shared between processor cores ([guide](../docs/jobs.md))
- Gas clouds: one scan a frame for all players ([commit](https://github.com/Ryan1490/OpenBF2/commit/483608ce18))
- Faster lookup of material pairs ([commit](https://github.com/Ryan1490/OpenBF2/commit/127856f7ad))
- Cheaper armor regeneration checks ([commit](https://github.com/Ryan1490/OpenBF2/commit/8c33bbd74a))

## Stability and security

- A client can no longer stop the server with a forged game event ([commit](https://github.com/Ryan1490/OpenBF2/commit/47b06fb8ba))
- The server checks weapon unlocks itself ([commit](https://github.com/Ryan1490/OpenBF2/commit/a0594ff281))
- The game closes without an error ([commit](https://github.com/Ryan1490/OpenBF2/commit/c40f07071c))
- Guards against bot crashes ([commit](https://github.com/Ryan1490/OpenBF2/commit/c7b030f54c))
- Restarting a round with automatic turrets no longer crashes ([commit](https://github.com/Ryan1490/OpenBF2/commit/2956238a77))
- An invalid boat position no longer crashes the game ([commit](https://github.com/Ryan1490/OpenBF2/commit/82f9ebecfe))
- Network writer that never reads past its source ([commit](https://github.com/Ryan1490/OpenBF2/commit/63c6f8eb27))
- Two players with the same name no longer crash the client ([commit](https://github.com/Ryan1490/OpenBF2/commit/9a3abc9c52))
- Reviving a body without a player no longer crashes ([commit](https://github.com/Ryan1490/OpenBF2/commit/f2d5ea5fe5))
- Weapon switches the client cannot follow are skipped ([commit](https://github.com/Ryan1490/OpenBF2/commit/7f2c5e1732))
- A carried kit is no longer cleared as a wreck ([commit](https://github.com/Ryan1490/OpenBF2/commit/5d6d79fa3f))
- Python scripts no longer receive destroyed objects ([commit](https://github.com/Ryan1490/OpenBF2/commit/a1c9a9a4f0))
- Leaving a match while a vehicle's sound still plays no longer crashes ([commit](https://github.com/Ryan1490/OpenBF2/commit/7880620b1e))
- The wait for the graphics card has a limit ([commit](https://github.com/Ryan1490/OpenBF2/commit/15c3e0c0ee))
- A shader that does not compile is tried once ([commit](https://github.com/Ryan1490/OpenBF2/commit/ba730d66a8))
- A texture that cannot be opened counts as missing ([commit](https://github.com/Ryan1490/OpenBF2/commit/1e4802a514))
- A display that goes to sleep no longer stops the game ([commit](https://github.com/Ryan1490/OpenBF2/commit/13a0e80080))
- Missing DirectX files are reported at startup ([commit](https://github.com/Ryan1490/OpenBF2/commit/57a7c5d21f))

## Other fixes

- A map's own bot strategies replace the default ones, as in the original game ([commit](https://github.com/Ryan1490/OpenBF2/commit/4760dbc105))
- The AI commander's artillery, UAV and supplies arrive in local games ([commit](https://github.com/Ryan1490/OpenBF2/commit/98ea3d9224))
- Commander, score and spawn states stay right on the client ([commit](https://github.com/Ryan1490/OpenBF2/commit/b5043fe53e))
- Creating a kit no longer crashes a 32-bit server ([commit](https://github.com/Ryan1490/OpenBF2/commit/9778ec6781))
- HUD compass drawn as in the original game ([commit](https://github.com/Ryan1490/OpenBF2/commit/392af109af))
- Bots no longer act on values nobody set ([commit](https://github.com/Ryan1490/OpenBF2/commit/38f83750f2))
- Bot aircraft fire the gun only when it points at the target ([commit](https://github.com/Ryan1490/OpenBF2/commit/086ec40e42))
- Bots walk to the fixed weapon they repair ([commit](https://github.com/Ryan1490/OpenBF2/commit/54596914e8))
- Bots no longer walk on a destroyed bridge ([commit](https://github.com/Ryan1490/OpenBF2/commit/fd7cd14b83))
- The bots' paths end at the combat area ([commit](https://github.com/Ryan1490/OpenBF2/commit/39e6a94aa7))
- A distance fuse removes its projectile ([commit](https://github.com/Ryan1490/OpenBF2/commit/f7a7eb68b6))
- Squad spawn at the right height ([commit](https://github.com/Ryan1490/OpenBF2/commit/4b6c837258))
- Turning in place follows the mouse ([commit](https://github.com/Ryan1490/OpenBF2/commit/02d727aea9))
- The hit direction stays right while it fades ([commit](https://github.com/Ryan1490/OpenBF2/commit/8c65157898))
- The low-health warning stops at respawn ([commit](https://github.com/Ryan1490/OpenBF2/commit/ed3a95666a))
- Damage effects are cleared at respawn ([commit](https://github.com/Ryan1490/OpenBF2/commit/935db50d98))
- A map's shadow settings end with the map ([commit](https://github.com/Ryan1490/OpenBF2/commit/f2668b6887))
- Grass is lit only by the lights that reach it ([commit](https://github.com/Ryan1490/OpenBF2/commit/dcf344fb23))
- Focus of the window after a click ([commit](https://github.com/Ryan1490/OpenBF2/commit/c56cc83b7a))
- A window that Windows makes smaller is drawn whole ([commit](https://github.com/Ryan1490/OpenBF2/commit/7d55966f69))

## Tools

- Capture monitor in game (F10) ([commit](https://github.com/Ryan1490/OpenBF2/commit/9ef3ed7c50))
- Sound captures ([commit](https://github.com/Ryan1490/OpenBF2/commit/560b42a9dd))
- Log of every shot fired by a bot ([commit](https://github.com/Ryan1490/OpenBF2/commit/d711de192b))
- Test bench for bots on a dedicated server ([commit](https://github.com/Ryan1490/OpenBF2/commit/3443b97e33))
- Measures of the time of a frame ([guide](../docs/render-measure.md))

## Build and run

[Getting started](../docs/getting-started.md) · [Building](../docs/building.md) · [Documentation](../docs/README.md) ·
[original OpenBF2 README](../README.md)

## Credits

[B2BF/OpenBF2](https://github.com/B2BF/OpenBF2) and its contributors, [kr4uzi](https://github.com/kr4uzi/OpenBF2) for the 64-bit
client and the plugins, [AndreasLauvhjell](https://github.com/AndreasLauvhjell/OpenBF2CE) and
[emilekm](https://github.com/emilekm/OpenBF2) for fixes taken over here with their names kept on the commits.

Licence: [GPL-3.0](../LICENSE).
