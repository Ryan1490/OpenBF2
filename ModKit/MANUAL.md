# OpenBF2: a manual for mods

OpenBF2 runs Battlefield 2 and mends its faults. Everything else it adds only when a mod asks for it. **Without a line of the mod the game is the one of 2005**: its menus, its interface, its bots, its sound, its picture.

## Installing it

**Copy the folder `OpenBF2` into the one of your mod**, beside `Init.con`. That is all: no file of the mod has to be changed. To take it away again, delete the folder.

| In `<mod>\OpenBF2` | What it has |
|---|---|
| `openbf2.con` | The functions, one line for each: pages, HUD, kits, squads, commander, picture, weather |
| `Bots.ai` | The bots, read after `ai\AIDefault.ai` of the mod |
| `Sound.con` | The sound, read after `Settings\Sound.con` |
| `GameLogic.con` | Healing, read after `GameLogicInit.con` |
| `Objects_server.zip` | What commanders have, cameras, visions: what is in the folder `Objects` |
| `Menu_server.zip` | Pages, HUD, accessories and kits: what is in the folder `Menu` |

The original game never opens this folder: one mod serves both. Take a file out, and what it speaks of is gone: without `Bots.ai` the bots stay those of the game. You can add `Objects_client.zip`, `Menu_client.zip`, `Common_server.zip` or `Common_client.zip` for pictures and models of your own. A file that the mod has already goes before the one in these archives.

**To play online, make it a mod of its own rather than changing `bf2`.** A server whose mod has its files `std_archive.md5` and `bst_archive.md5`, as `bf2` has, compares the files of each player with its own and refuses the others: it has been so since 2005. A mod without these files is not checked. It is also what our effects of the picture need: to a mod that has `std_archive_mod.md5`, as `bf2` has, the engine adds none of its own archives. The HUD, the pages and the bots work there; the glass and the visor of the HUD, the ways to see, stunning, the weather and contact shadows stay off, and `OpenBF2` says so when it starts. So copy `bf2` under another name and delete the `.md5` files of the copy.

**If your mod already has one of these lines**, keep yours and take ours out of the folder `OpenBF2`: the last one that is read counts.

**Before there was this folder** the same files lay here and there (`openbf2.con`, `ai\AIDefault_openbf2.ai`...) with a line `run` or `mountArchive` for each. A mod with them works as before. To change over: take out these lines and files, then copy `OpenBF2`. After the first start, `OpenBF2.log` beside `BF2.exe` tells what is in place and what is written wrong.

## No line, 0 or 1

| In the mod | What comes of it |
|---|---|
| No line | The function is not there. On the page of a match its setting is grey and tells which line is missing |
| `0` (`Legacy` for the bots) | Offered, and off at first: whoever makes the match can turn it on |
| `1` or a number (`Advanced` for the bots) | On at first: whoever makes the match can turn it off |

These lines are read in files, not on the console of a running match.

**For one level alone**: the same lines in the `Init.con` of the level. They go over those of the mod and are forgotten with the level.

**Dedicated server**: its file of settings can turn off or change what the mod offers, never add what it does not have.

## openbf2.con

@FUNCTIONS@

**What a line needs.** Most stand by themselves: a mod can take our page of the spawn and keep a menu of its own. The others are seen on a page:

- `pages.squad`, `pages.arsenal`, `pages.command` and the three lines `spawn.` open from `openbf2.pages.spawn`;
- `pages.career` opens from `openbf2.pages.menu`;
- `squads.nameAgain`, `squads.idleLeader`, `squads.cameras` and `squads.records` are seen on `openbf2.pages.squad`;
- `command.plans`, `command.sky` and `command.cameras` are seen on `openbf2.pages.command`;
- `command.linkRange` goes with `openbf2.command.range`;
- `kits.bots` chooses among what `openbf2.kits.mixing` or `openbf2.kits.accessories` give;
- `kits.unlocks 2` goes by the career, and so by `openbf2.pages.career`.

Where one is missing, `OpenBF2.log` tells which.

**The options of the players.** Two more lines, in `openbf2.con` alone:

| Line | What it changes |
|---|---|
| `openbf2.options.start card.grid 1` | What an option is for whoever has not touched it. The player still has the last word |
| `openbf2.options.presets shadows.size 1024 1024 2048 2048 4096` | What Original, Low, Medium, High and Ultra make of this setting in this mod; `-` alone: the presets leave it as it is |

An option has the name that it has in `OpenBF2Graphics.txt`, in the profile of a player; one that there is not is told with those like it. An option with a line of its own, such as `openbf2.hud.fitScreen`, is set by that line.

## The bots

In `OpenBF2\Bots.ai`:

| Line | What it brings |
|---|---|
| `aiSettings.navigationSystem` | Our ways, on a mesh that is made once for each level |
| `aiSettings.squadSystem` | Squads that advance and cover each other |
| `aiSettings.botSystem` | Bot Brain: fighting, cover, five levels |
| `aiSettings.commanderSystem` | A commander who gives orders and uses what he has |
| `aiSettings.flightSystem` | Helicopters and planes: attack runs, heights, the way home |
| `aiSettings.vehicleSystem` | Boats across water, waiting for passengers, turrets |
| `aiSettings.setVehicleSpawnWeight` | How often bots come in at a vehicle: 0 never, 0.1 now and then, 1 as often as at a flag |
| `aiSettings.spawnWaves` | Bots come back in waves, every so many seconds; 0: one by one |

`Legacy` or `Advanced`, as told above.

## What a commander has

It is declared like the artillery of the game: templates in `Objects\Weapons\common\RemoteControlledObjects`. `OpenBF2\Objects_server.zip` has three things:

- `Weapons\ZZ_OpenBF2\Commander.con`: what the commander can set of the five things of the original game (how many shells, how wide, how long the drone flies, how it searches...). For the satellite: once, there and back or a strip, how fast, which way, and who sees what it finds. Folders are read in the order of their names: this one comes after all those that make these objects;
- `Weapons\ZZ_OpenBF2\Bots.ai`: what bots do with charges, mines, grenades that blind, tear gas, glasses, grappling hooks and ziplines, for which the original game has no line. It counts with `aiSettings.botSystem Advanced`. The names are those of the original game and its add-on: put those of your mod in their place. A line about something your mod does not have changes nothing.
- `JammerControlObject`: a drone that jams. The commander chooses: blind (a hole in the maps of the enemy), protect (their missiles find nothing) or deceive (men on their maps who are not there). The circle is violet, orange or sea green by what it does. A missile on its way loses its target as soon as that is in a circle that protects, and flies straight on;
- `ParadropControlObject`: a place to come in by parachute.

Another one takes a `.con` and a `.tweak`:

```
rem MissileControlObject.con
ObjectTemplate.create CommanderAsset MissileControlObject
ObjectTemplate.rcType RCStrike
include MissileControlObject.tweak

rem MissileControlObject.tweak
ObjectTemplate.activeSafe CommanderAsset MissileControlObject
ObjectTemplate.asset.name "Cruise missile"
ObjectTemplate.asset.post RCSatellite
ObjectTemplate.asset.projectile my_missile
ObjectTemplate.asset.reloadTime 300
```

The class `CommanderAsset` is there in OpenBF2 alone. The original game passes over these lines, and a player without your file still agrees with the others about everything else: the asset is the server's.

| `ObjectTemplate.rcType` | What it does |
|---|---|
| `RCStrike` | Lets a projectile of the mod fall |
| `RCDrop` | Lets an object of the mod come down on a parachute |
| `RCRecon` | Another drone that looks |
| `RCJammer` | A drone that jams |
| `RCParadrop` | A place to come in by parachute |
| `RCGunship` | A plane that circles about a place and shoots |

**The building that it needs**: `ObjectTemplate.addTemplate MissileControlObject` in the template of a building, like the artillery; or `ObjectTemplate.asset.post RCUav`, `RCSatellite`, `RCArtillery` for the trailer, the dish and the guns of the game; or `none`. With the building destroyed it is gone.

All lines `ObjectTemplate.asset.*`: `docs/command-assets.md` of the repository.

**Vehicles that are dropped**, for each level, in its `Init.con`: see "Vehicles" there.

## Weather, healing, sound

- **Weather**: `openbf2.weather.mode original` in `openbf2.con` offers it and changes nothing. A level can have its own in `openbf2_weather.con`, beside its `Init.con` (`docs/weather.md`).
- **Healing**: `ObjectTemplate.armor.regenEnabled 1` in the template of a soldier or a vehicle (`docs/armor-regeneration.md`).
- **Sound**: `OpenBF2\Sound.con` turns our mix on; walls and rooms can be taken out one by one.
- **Sounds and music of the deployment**: what a dead player hears while he chooses where to come in. Each map has them in its `Init.con`, or the mod for all of them in `OpenBF2\GameLogic.con`; a map that says what is played has only its own lines (`docs/music.md`):

```
rem                           file, or several with commas               how loud  seconds until the next one
openbf2.deployAmbience.loop   sound/harbour.ogg                          0.6
openbf2.deployAmbience.far    sound/far1.ogg,sound/far2.ogg              0.5       5 14
openbf2.deployAmbience.battle 20

rem                                  music: one after the other, and then the first again
openbf2.deployAmbience.music         sound/waiting1.ogg,sound/waiting2.ogg   0.7
rem                                  seconds: it comes, it goes, one goes into the next
openbf2.deployAmbience.musicFade     3 2 4
openbf2.deployAmbience.musicDelay    1
openbf2.deployAmbience.musicResume   1
openbf2.deployAmbience.musicOrder    list
```

  `loop` goes on all the time (up to 4), `far` comes now and then, from one side or the other (up to 8), `fade 1.5 0.8` is how they come and go, `battle` is how much is left of the noise of the battle, in percent (without this line: nothing beside `loop` and `far`, all of it under music alone), `none`: this map has none. Without any line one hears the battle from afar, as before.
  `music`: up to 8 pieces; a single one goes into itself, without a gap. `musicDelay`: seconds before it comes. `musicResume 1`: it goes on where it was the next time, `0` from the top. `musicOrder`: `list` or `random`. How it is played (`fade`, `musicFade`, `musicDelay`, `musicResume`, `musicOrder`) holds for all maps in `OpenBF2\GameLogic.con`, so that a map needs one `music` line. It is as loud as the player has the music, times his option *Music of the pages*.

## DirectX 12

The player chooses the renderer in the options; your mod has nothing to do, its shaders `.fx` and `.fxh` are translated by themselves.

- **Surfaces on top of each other no longer flicker far away.** A logarithmic depth (`#define LOG_DEPTH` in `SettingsDefines.fxh`) is not written then: it has no use any more and costs a lot. With Direct3D 9 it stays.
- **Two lines** for the `Settings\Usersettings.con` of your mod: `SettingsManager.boolSet GSReversedDepth 0` goes back to the depth of Direct3D 9, should one of your shaders look wrong; `SettingsManager.boolSet GSShadersAtMenu 0` does not prepare the shaders while the player is in the menu.
- To write a shader, or to find out why one looks different: `docs/direct3d-12.md`.

## Effects

Smoke, fire, sparks and dust take new lines, on the same templates as those of 2005: `ObjectTemplate.fx...` on a `SpriteParticleSystem`. `openbf2.effects.lines 1` turns them on. The original game says that it does not know them and goes on, so that one set of files serves both.

| Line | What comes of it |
|---|---|
| `fx.burst 0 45` | 45 at once when the effect begins. Several lines, several bursts; with `emitFrequency 0` nothing else is born |
| `fx.shape cone 38 0.9` | Where they start: `cone`, `ring`, `disc`, `line`, or `camera`, around the eye of the player |
| `fx.perMetre 1.5` | So many for each metre of the way: no gaps behind something fast |
| `fx.fromGround 4` | They begin on the ground under it, up to 4 m high: the dust that a gun raises when it fires, the wash of a rotor |
| `fx.turbulence 8 1.5`, `fx.vortex 0.8 2`, `fx.hugGround 0.9` | Eddies; round and round; low along the ground |
| `fx.walls 8` | Walls stop them, up to 8 m from the source |
| `fx.curve size 0/0.2 0.3/1 1/0` | A curve of up to nine points, `size` or `opacity`, in place of the four numbers of a graph |
| `fx.groundColor 0.7` | Dust of the colour of the ground where it rises: one effect for all maps |
| `fx.stretch 0.03` | As long as the way that it flies in this time, and along it: sparks, drops |
| `fx.temperature 2700 1100` | The colour and the light of something so hot, in degrees |
| `fx.when dry` | Only then something is born: `dry`, `wet`, `rain`, `snow`, `day`, `night`, `water`, `air` |
| `fx.drive count speed 2 15 0 1` | So many by the speed: none at 2 m/s, all of them from 15 on. Also `size`, `opacity`, `speed`, `life`, by `height`, `wind`, `rain`, `wet`, and by what carries the effect: `engine`, `heat` of its barrel, `damage`, `ammo` in its magazine |
| `fx.on hit e_dust 0.3` | Where one lands, another effect begins. Also `birth` and `death`. For the pieces of a `MeshParticleSystem` as well |
| `fx.beam 300 0.05` | One picture, from the source to the first thing there: a laser, the light of a lamp, a wire |
| `fx.fromRay 300` | They begin where such a line ends: the dot of the laser |
| `fx.trail em_smoke` | On a `MeshParticleSystem`: each piece leaves this smoke behind it, by its `fx.perMetre` |
| `fx.mark d_crater 1.5` | On the whole effect: it leaves this `Decal` on the ground, a crater or soot |
| `fx.scale 0.3` | On an effect that has another one in it (`addTemplate e_my_shell`): the same one smaller or larger, with its speeds, times, debris and lamps. A grenade out of a shell |

**With DirectX 12** the graphics card does more, and the other renderers leave these lines out: `fx.decor 1` with `fx.count 20` makes clods and sparks by the thousand, `fx.solid` and `fx.rest` say what they are like; `fx.lit`, `fx.reliefMap`, `fx.motionMap` and `fx.softEdge` give smoke light and shade, movement and soft edges. What hides somebody hides him the same with every renderer: `fx.decor` is not for smoke that covers.

- **A tracer** can take any effect along: `ObjectTemplate.tracer.effect e_my_tracer` on the round. `tracer.visibleFrom 30` shows it from 30 m off the muzzle, `tracer.burn 2.5` puts it out after 2.5 s, `tracer.ricochet 0.3 e_ricochet` lets three out of ten glance off where they strike flat.
- **A tracer that shines**: `ObjectTemplate.activeSafe Particle p_tracer_y`, then `ObjectTemplate.tracer.color 1/0.62/0.22`: every round that names this tracer draws a line of light, from the muzzle
  to where it strikes, and whoever fires sees his own. `tracer.width 6` in centimetres, `tracer.halo 13 0.8`, `tracer.glow 1 1` (its light spills over in the picture; strength, size), `tracer.smoke 1.8 0.5 0.6` (the thread of smoke of a shell), `tracer.light 4` lights the ground that it flies past (Direct3D 12),
  `tracer.glance 0.35 22 0.45 1` lets it glance off. Try them without a weapon: `openbf2.effects.tracer p_tracer_y <x/y/z> <x/y/z> 800 0.3`.
- **A hot barrel smokes**: `openbf2.effects.barrel e_my_smoke 25 8` in `openbf2.con`, after 25 shots in a row and until it has cooled for 8 seconds, for all weapons. For one alone: `ObjectTemplate.fx.play hot e_my_smoke` on it.
- **One effect for another, everywhere**: `openbf2.effects.replace e_old e_new` in `openbf2.con`. No weapon and no vehicle has to be changed, and the sound of the old one stays. With `meshes` at the end its flying parts stay, too.
- **While you make one**: in a match of your own computer, on the console, `openbf2.effects.load "D:/my effects/shell.con"`, then `openbf2.effects.play e_my_shell 25 0 8` plays it 25 metres before you every 8 seconds. Save the file, and the next one is as it says. `openbf2.effects.speed 0.1` is slow motion.
- What is written wrong stands in `OpenBF2.log` with its file and line.

All of it: `docs/effects.md` of the repository.

### Smoke that fills the room

`openbf2.smoke.volume 1` in `openbf2.con`, then some lines on the round of the smoke grenade, after its usual `smoke.` lines:

```
ObjectTemplate.activeSafe GenericProjectile my_smoke_Projectile
ObjectTemplate.smoke.radius 9
ObjectTemplate.smoke.growTime 4
ObjectTemplate.smoke.duration 18
ObjectTemplate.smoke.fadeTime 8
ObjectTemplate.smoke.volume 400
ObjectTemplate.smoke.clear 3.5
ObjectTemplate.smoke.hides 10/40
ObjectTemplate.smoke.blockLaserTarget 1
```

| Line | What it does |
|---|---|
| `smoke.volume 400` | 400 cubic metres of smoke. In the open a dome of 6 m; a small room is full of it, and it leaves by the door |
| `smoke.clear 3.5` | How far one sees into its heart, in metres: a twentieth is left at that distance. One makes out somebody at some 3 m |
| `smoke.heat -0.6` | From -1, cold: it falls out of windows, runs along the ground and down the stairs, to 1, hot: under the ceiling and over the roof |
| `smoke.color 0.8/0.8/0.8` | Its colour in full light |
| `smoke.hides 10/40` | Percent that is left of what is behind it: under 10 hidden, under 40 an outline |
| `smoke.blockNames 1`, `smoke.blockNametags 0` | It hides the names of enemies, those of one's own side |
| `smoke.blockLaserTarget 1`, `smoke.blockHeatTarget 1` | It stops a laser and what is guided by one, missiles that seek heat |
| `smoke.blockThermal 1` | Not even thermal sights see through it |
| `smoke.blockSpotted`, `blockUAV`, `blockScan`, `blockRadar` | Marks of spotted enemies, drone, satellite, radar: read, without effect so far |
| `smoke.holeBlast 4`, `smoke.holeShot 0.4` | Seconds that a hole of an explosion or of a round stays open |
| `smoke.gas 1` | Gas: it works only where it is. `smoke.gasBlur 4` and `smoke.gasHold 2`: seconds of blurred sight; `smoke.gasDamage 2`: health a second |

To try it in a match of this computer: `openbf2.smoke.play my_smoke_Projectile 12` puts it 12 m ahead of you. The walls that count are those of the collision of buildings, the one for rounds; what moves, such as a vehicle, does not stop it.

The old smoke effect of the round plays on: take it out yourself (`rem ObjectTemplate.addTemplate e_my_old_smoke`), or you see both.

**Explosions hide as well.** `openbf2.effects.hide 1` in `openbf2.con`: the dust of an explosion hides who is behind it from bots, and his name from players, as much and as long as its particles do. For one effect, under its `EffectBundle`: `ObjectTemplate.fx.hides 0` (never), `1.5` (half as much again) or `12/3/4` (a ball of 12 m, three seconds, gone after four more).

**Dust that fills a room.** With `openbf2.smoke.volume 1` and `openbf2.effects.lines 1` an explosion can throw up dust that behaves as smoke does: it stops at walls and comes out of the windows. Under its `EffectBundle`:

```
ObjectTemplate.fx.cloud 420 0.7/1.2/6 0.1
ObjectTemplate.fx.cloudColor 0.76/0.68/0.56 0.35
```

420 m³ (a grenade 60, a bomb 1200) that grows for 0.7 s, stays 1.2 s and is gone six seconds later; 0.1: hardly warmer than the air. The second line is its colour, and how much it takes of the colour of the ground. Take out the cards of dust that it replaces, and keep the clods, the sparks and the flash.

## Light

Two lines in `openbf2.con`, for players with Direct3D 12. With Direct3D 9 nothing changes.

| Line | What comes of it |
|---|---|
| `openbf2.lamps.many 1` | Each `LightSource` lights what is about it, as many as there are, and walls hold it back. One with `affectingType 1`, the flash of a gun or of a shell, goes out as fire does instead of after two pictures |
| `openbf2.lamps.bounce 1` | Walls and ground throw back the light that they get, in their colour. An object without a light map is darker inside |

Nothing has to be changed in your lamps: `attenuationRange2`, `color`, `lightType Spot` and `coneAngle1`, `coneAngle2` count as before. A lamp with `isDynamic 0` lights only what moves, for the light maps have it already.

## The menus

Our pages take the place of the menus of the mod if `openbf2.con` says so. All of them can be changed in `Menu\Pages\*.con` (in `OpenBF2\Menu_server.zip` the file `Pages\Mod.con` has examples):

| To change | Command |
|---|---|
| Colours, letters, corners, movements | `pageBuilder.setColor`, `setFont`, `setCorners`, `setMotion` |
| Place, size and background of a block | `placeBlock`, `sizeBlock`, `setBlockTexture`, `showBlock` |
| A text | `setText key "text" english` |
| What is listed, and in which order | `setList`, `addToList`, `removeFromList` |
| A time, a number, an icon, a key | `setValue name value` |

**Help.** The button `?` of the pages Squad and Command explains each order and each asset, with a moving picture and the settings of your server. For assets of your own it takes their name, their picture and their `.hint`;
the rest is changed like any text: `help.asset.strike`, `help.asset.drop`, `help.order.attack`... A picture of your own: `Menu/Pages/help/<name>.rml` and `.rcss`. Without the button: `pageBuilder.showBlock help 0`.

**The flags on the map.** An army of your own has its flag with `Menu/Pages/images/flags/<army>.png`: 128 x 128, transparent, the foot of the staff in the middle of the picture. Without it the map takes the flag of your scoreboard.
How large they are depends on what the place is worth (a base, tickets, tanks and aircraft): `map.flagSize`, `map.flagSmall`, `map.flagLarge`. For the small map of the game: `Ingame\Flags\Icons\Minimap\<army>\miniMap_CP` and `miniMap_CPBase`, as in Battlefield 2.

**The names of your mod.** The map sorts vehicles by `vehicleHud.vehicleType` in their `.tweak`, else by their names: `pageBuilder.addToList vehicles.named buggy=jeep`. An army of your own counts for the awards of the game as one of theirs: `pageBuilder.setValue career.army.ru mec`.

All names are in `ModernMenu\contents.con` beside `BF2.exe`. On the console of the game `pageBuilder.contents spawn` tells everything with "spawn" in its name, `pageBuilder.list` the blocks of the page on the screen, and `pageBuilder.outline 1` puts a frame around them.

**A whole file**: a page, a sheet or a picture of the same name in `Menu\Pages` (`Pages\home.rml`, `Pages\images\order_attack.png`...) takes the place of ours. The texts of `Pages\texts\german.txt` go over ours: a translation need not be complete.

## The HUD

The HUD of your mod stays its own. `hudBuilder` has kept all of its lines and has some sixty more, for the same files `HUD\HudSetup\*.con`: one part at a time, with nothing to do over.

| To | Lines |
|---|---|
| Show a calculation, a condition, words with numbers in them | `setNodeShowIf "WeaponRounds < 8"`, `setNodeValue`, `setTextNodeText "{WeaponRounds} / {WeaponMagazines}"` |
| Make variables, colours and events of your own | `createVariable`, `setVariableFrom`, `createColor`, `createEvent` |
| Hold to the edges on every screen, or stand on a mate, a flag, a target | `setNodeAnchor right bottom`, `setNodeAnchorTo Mate1` |
| Move: coming, going, a hit, reloading, swaying | `createAnimation`, `addAnimationKey`, `playAnimationOn`, `setNodeEase`, `addNodeSway` |
| Who has killed whom, with the shape of the weapon; the small map wherever you want it | `Kills`, `setKillTexts`, `setNodeMask`, `setMapNodePlace` |
| Flags of your own in the world instead of the game's; the vehicle that he can take; points; the key of the player in a text | `setNametagShowIf`, `setNodeAnchorTo Flag1`, `Ride`, `ScoreGain`, `#PIUse#` |
| Draw without a picture: rings, lines, courses; a `.ttf` font that is sharp in every size | `createRingNode`, `createLineNode`, `createGraphNode`, `setTextNodeFont` |
| Write once, use ten times: gauges, seats, mates, weapons, flags, the same HUD for three tanks | `beginModel`, `createModelNode`, `createRepeatNode`, and `addModelValues` where a line has no room for all values |
| Disturb, double, curve a group | `setLayerNodeEffect` |
| Answer when he is hit: a shake, a kick, a crack, blood at the edge, grey | `openbf2.combat.hurts 1`, then `setHitEffect Explosion Shake 1`; and `setNodeFeel <part> 1` for what is to move, with all that is in it: without that line the HUD of the mod stands still |
| Sounds: when a part comes, with an event, for as long as something is true, higher or from one side | `setNodeSound`, `setNodeSoundOn`, `setNodeSoundWhen`, `setNodeSoundPitch`, `setNodeSoundPan` |
| Glass, a glow, drops, dust; other tones by night or in an alarm | `setHudLook glass` and `setHudEffect` (of the parts with `setNodeFeel 1`), `addPalette` |
| Marks of the squad, contacts of the radar, a missile that comes | `openbf2.squads.marks 12`, `openbf2.combat.missiles 1`, then `setNodeAnchorTo Mark1`, `Contact1`, `Missile` |
| Show on a display of the cockpit, or on a part of the hull | `setLayerNodeScreen`, `setLayerNodeZone` |

No picture, no sound and no font is inside the program: all of it comes from the files of your mod. A file that is missing is named in `OpenBF2.log`, and the part is not shown.

**To try it**: `OpenBF2\Menu_server.zip` has `HUD\HudSetup\OpenBF2\HudExamples.con`, fifteen examples with notes. Add at the end of your `HUD\HudSetup\HudSetupMain.con`:
`run "OpenBF2/HudExamples.con"`

Three more files beside it: `HudGlass.con`, a whole HUD on glass, on foot and in a vehicle, without a single picture, to take or to change (a key goes from yours to it); `HudAnimations.con`, some forty movements that are ready; `HudGallery.con`, which shows all of them on one sheet.

**The keys** of these functions have no letter at first. Your mod can propose some, and the player keeps the last word: `openbf2.options.start hud.key.mark H`, `hud.key.turn`, `hud.key.page`, `hud.key.hide`, `vision.key.next`.

**The game of 2005 skips these lines** when they stand between `if v_hud == 1` and `endIf`, as in that example.

**A mistake no longer ends the game**: the line is left out, and `OpenBF2.log` says which one, why, and the name that you probably meant.

**In the console**, while you work: `hudBuilder.help` lists everything, `hudBuilder.variables ammo` the variables and what they are now, `hudBuilder.outline 1` puts a frame with its name around each part, `hudBuilder.record 20 test` keeps twenty seconds of a match and `hudBuilder.replay test` plays them again and again.

All of it: `docs/hud-extended.md` in the repository.

### Cameras, screens, visions

- **Cameras in the world, and screens that show what they see**, on any object or vehicle: `ObjectTemplate.camera.*` and `ObjectTemplate.screen.*`. An example to copy, with a camera that can be destroyed and one at the back of a vehicle: `Objects\Weapons\ZZ_OpenBF2\Cameras.con`. All of it: `docs/screens.md`.
- **Night vision, thermal, both at once**, each on its own key, several for one weapon or seat, with range, battery and transition: `ObjectTemplate.vision.*`. Lasers and beacons that only the night shows: `infrared`. Example: `Objects\Weapons\ZZ_OpenBF2\Visions.con`. All of it: `docs/visions.md`.
- `openbf2.vision.darkness` says how many metres a bot without goggles sees by night; with goggles he sees as by day.

## Shaking of the view

`openbf2.feel.shake 1`, then a component on what shakes and another one on who feels it. An object without a component keeps the shaking of the original; one that has it uses neither that nor the old ringing any more, and `explosionForce` only pushes.

| Component | On | Lines |
|---|---|---|
| `CameraShakeComp` | a weapon (when it is fired), a round or a vehicle (when it bursts) | `cameraShake.power 60`, `.radius 6 45`, `.time 0.25`, `.axes 1 1 0.6`; a vehicle: `.wreck 0.4`, the share of the power when its wreck bursts, too |
| `VehicleShakeComp` | a tank that rolls, a jet that goes by | `vehicleShake.power 6`, `.radius 4 35`, `.speed 1 12`, `.frequency 10` |
| `CameraResponseComp` | a soldier, a vehicle, a seat | `cameraResponse.threshold 40`, `.hitThreshold 15`, `.explosion 1`, `.fire 1`, `.vehicle 1` |

- **Threshold**: what arrives below `threshold` is not felt. With 40 a tank leaves grenades and rockets alone, feels a shell of 60 a little and a bomb of 120 well. `hitThreshold` is for what bursts on it.
- **A switch in each**: `.active 0`, as if the component were not there. For something that shall not shake at all: `.active 1` and `.power 0`.
- **To set them**: `openbf2.feel.workshop 1` on the console, or in `openbf2.con` while you work. In a match on your computer Options, Game then has a heading Workshop: choose what has shaken the view, move the sliders, see it behind the page, and have the lines written to `Documents\Battlefield 2\OpenBF2_shakes.con`. `openbf2.feel.try 120 20` plays one of 120 at 20 m.

The whole of it: `docs/camera-shake.md` of the repository.

### Stunned, hit, pressed

`openbf2.feel.stun 1`, `openbf2.feel.hits 1` and `openbf2.feel.suppression 1`, each for itself, then a component on each object:

| Component | On | Lines |
|---|---|---|
| `ExplosionStunComp` | a round or a vehicle that bursts | `explosionStun.radius 8 30`, `.time 4`, `.trail 0.4`, `.blur 60`, `.sway 2`, `.sprint 0`, `.sound S_Name`, `.muffle 80`, `.soundSpeed 55` |
| `DownStateComp` | a soldier | `downState.sound S_Name` or a file `Common/…/heart.wav` (without the line: the engine's heart; `none`: nothing), `.muffle 100` (highs that are gone), `.far 60` or `.far 15 100` (how weak, at first and at last): what is left of the fight while he lies there |
| `HitReactionComp` | a soldier | `hitReaction.view 5`, `.weapon 11`, `.time 0.08 0.3`, `.fullDamage 30` |
| `ProjectileSuppressionComp` | a round | `suppression.nearMiss 2`, `.nearMissRadius 2`, `.impact 0`, `.explosion 0`, `.explosionHold 3`, `.maxLevel 60` |
| `SuppressionMeterComp` | a kit or a soldier | `suppressionMeter.size 100`, `.lockTime 1`, `.reductionPerSecond 20`, `.sound S_Name` |

- **A stunned** player sees blurred, hears badly and cannot run; a bot sees nothing and keeps down. A closed vehicle keeps it out, a wall takes half of it.
- **Your own sound**: any `Sound` template. A loop (`loopCount 0`) follows the state, `loopCount 1` is played once. Up to three lines sound together, `none` is silence, no line is the sound of the engine.
- **Suppression** counts per round: think of a second of fire. 2 for a rifle, 4 for a machine gun, 12 for one of 12.7 mm. `maxLevel` is what that round alone never goes beyond. Bots fear by the same numbers.
- **To try them** without anybody: `openbf2.feel.tryStun 3` (metres), `openbf2.feel.tryHit 50 0.8` (per cent of his life, side), `openbf2.feel.tryPressed 100`. The workshop has them all, once you have felt them.
- **On a server** `openbf2.feel.wholeBlur 1` keeps players from making the blur less for themselves.

The whole of it: `docs/stun.md` and `docs/suppression.md` of the repository.

### Falling and dying

`openbf2.feel.death 1`, then `DeathCameraComp` on the soldiers, and on vehicles that want numbers of their own. A soldier without the component keeps the original camera.

| `ObjectTemplate.deathCamera.` | Value | Effect |
|---|---|---|
| `kick` | 12 | Degrees that the strongest hit throws his head |
| `fall`, `blast` | 0.8, 0.5 | How much of the turning of his head is seen in the fall; the same when an explosion throws him |
| `look` | 80 | Degrees to each side that he can look while he lies there |
| `fade` | 70 | Per cent of the light that is gone when nobody can help him any more |
| `head` | 0.4 | Seconds of black after a shot into the head |
| `revive` | 0.6 | Seconds to get up |
| `rise` | 1.8 | Seconds to leave the body |
| `distance` | 7 | Metres above him at the end; on a vehicle, in sizes of the vehicle (2) |

The whole of it: `docs/death-camera.md` of the repository.

## The page of a match

A setting that the mod does not declare is grey, folded away at the bottom of its tab, with the line that it takes. A setting that the player leaves alone keeps the value of the mod.

The mod chooses the tabs, the lines and the values, and can add its own:

```
pageBuilder.addToList match.rules night
pageBuilder.setList match.night.values 0 1 2
pageBuilder.setValue match.night.line "run scripts/night.con #"
pageBuilder.setText rule.night "Night" english
```

The console is told that line once the level is there; `#` becomes the value that was chosen.

## When something does not work

- **Open `OpenBF2.log`**, beside `BF2.exe` (in `Documents\Battlefield 2` if that folder is protected; `OpenBF2_server.log` for a dedicated server). It tells what the mod declares, what it does not, and after a `!` what is written wrong, with the file, the line and what was probably meant: `Scripts: openbf2.con(12): openbf2.combat.damageNumber: there is no such line; did you mean openbf2.combat.damageNumbers?` Each start begins a new one. Nothing stops for a letter too many.
- On the console: `openbf2.functions` lists what there is and who has said it, `openbf2.command.assets` what the commander has.
- Accessories of weapons (`Menu\Accessories`), kits to put together (`Menu\KitBuilder`) and music (`Menu\Music.con`) need no line: their file is enough.
