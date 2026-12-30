# What OpenBF2 adds, and how a mod turns it on

**Status: [CHOSEN, not recovered].** Not in Battlefield 2 1.50.

Without a line of the mod the game is the one of 2005 with its faults mended ([retail-fixes.md](retail-fixes.md)): its own menus, HUD, bots, sound and picture. Everything that OpenBF2 adds waits for the mod to
declare it, in the files where a mod declares everything else. The folder [ModKit](../ModKit) has all of these lines, ready to be taken over.

| What | Where the mod declares it |
|---|---|
| Pages, HUD, kits, combat, squads, what a commander can do | `openbf2.con`, the table below |
| Bots: navigation, squads, fighting, commander, aircraft, boats | `ai/AIDefault.ai`: `aiSettings.navigationSystem`, `squadSystem`, `botSystem`, `commanderSystem`, `flightSystem`, `vehicleSystem` ([bot-brain.md](bot-brain.md)) |
| What a commander has beside the five things of the game | templates in `Weapons/common/RemoteControlledObjects` ([command-assets.md](command-assets.md)) |
| Weather | `openbf2.weather.mode` in `openbf2.con`, or `openbf2_weather.con` of a level ([weather.md](weather.md)) |
| Healing | `gameLogic.regenEnabled` in `GameLogicInit.con`, and the templates of soldiers and vehicles ([armor-regeneration.md](armor-regeneration.md)) |
| Local audio mix, obstacle filtering, ambience and radio levels | `openbf2.audio.mix 1` in `OpenBF2/openbf2.con`. The previous `sound.setProperty "sound-rework" 1` in `Settings/Sound.con` or `OpenBF2/Sound.con` still declares the mix if the book has no entry. Either explicit zero disables it. A remote client waits for an OpenBF2 welcome. No new packets. |
| Accessories, kits to put together, music of the pages | their own files: `Menu/Accessories`, `Menu/KitBuilder`, `Menu/Music.con`. A file that is there is a declaration |
| How the pages look and what they list | `Menu/Pages` ([pages.md](pages.md)) |

Battlefield 2 1.50 never opens `openbf2.con`, `openbf2_weather.con` or the folders of `Menu` above, so one mod serves both games.

## The folder OpenBF2

All of it can stand in one folder of the mod, `<mod>/OpenBF2`, and then no file of the mod needs a line for it. The engine looks for these, and each may be missing:

| File | Read |
|---|---|
| `openbf2.con` | When the mod is started. One beside `Init.con`, from before there was this folder, is read after it and has the last word: `OpenBF2.log` tells of the two |
| `GameLogic.con` | Right after `GameLogicInit.con`, with each level |
| `Bots.ai` | Right after `AI/AIDefault.ai`, with each level that has bots |
| `Sound.con` | Right after `Settings/Sound.con` |
| `Objects_server.zip`, `Objects_client.zip`, and the same of `Menu`, `Common` and `Fonts` | Mounted there after the archives of the mod: a file that the mod has already goes before theirs. Those with `_client` not by a dedicated server |

Being read later, they have the last word. The folder is that of the mod which is played: one in `bf2` is not for the mods that fall back on `bf2`. `ModKit/make_kit.py` makes the folder.
(`Game/Functions/ModFolder.cpp`)

## No line, 0, 1

- **No line**: the function is not there. Nothing of it is seen, nothing is counted or sent, and whoever makes a match cannot turn it on; on the page of a match its line is grey and says which line the mod would need.
- **A line with 0** (`Legacy` for the bots): the mod offers it, and it is off until whoever makes the match turns it on.
- **A line with 1** or another number (`Advanced`): it is on from the start, and whoever makes the match can turn it off.

**One that needs another one.** Most lines stand by themselves: a mod can have our page of the spawn and keep a main menu of its own, or have the numbers of a hit and nothing else. These do not:

| Line | Without this one nobody gets to see it |
|---|---|
| `pages.squad`, `pages.arsenal`, `pages.command`, `spawn.placeView`, `spawn.flyIn`, `spawn.weaponView` | `pages.spawn`, from where they open |
| `pages.career` | `pages.menu` |
| `pages.arrange` | `pages.menu` or `pages.spawn` |
| `squads.nameAgain`, `squads.idleLeader`, `squads.cameras` | `pages.squad` |
| `squads.records` | `pages.squad` or `pages.command` |
| `command.plans`, `command.sky`, `command.cameras` | `pages.command` |
| `command.linkRange` | `command.range` |
| `kits.bots` | `kits.mixing` or `kits.accessories` |
| `kits.unlocks 2` | `pages.career` |

`OpenBF2.log` tells each line that waits for another one (`needs` in `FunctionBook.cpp`).

## openbf2.con

In the folder of the mod, beside `Init.con`; not in an archive. The game reads it when it starts, and a dedicated server as well. `rem`, `if` and `include` work as in any `.con`. The same lines count in
`GameLogicInit.con`, and in the `Init.con` of a level: there for that level alone, over what the mod says.

They count in files, and not on the console of a running game: what a mod is does not change while it is played. The settings of a dedicated server are a file too; they change what the mod has, and cannot add to it.

A line that is written wrong stops nothing and is told in `OpenBF2.log`, below. `openbf2.functions` on the console lists what there is now, and who has said it.

| Line | From, to | What it is |
|---|---|---|
| `openbf2.pages.menu` | 0, 1 | Our main menu, options, loading screen, pause and end of a round, in place of those of the mod |
| `openbf2.pages.options` | 0, 1 | A button on the main menu of the mod that opens our options |
| `openbf2.pages.spawn` | 0, 1 | Our page of the spawn, in place of the one of the mod |
| `openbf2.pages.squad` | 0, 1 | Beside that page, the one of his squad: who is in it and how they are |
| `openbf2.pages.arsenal` | 0, 1 | Beside that page, the one of the weapons: what goes on them and what it changes |
| `openbf2.pages.command` | 0, 1 | The page of the commander, in place of the screen that the mod has for him |
| `openbf2.pages.career` | 0, 1 | The career of the player and its page: ranks, weapons that open, badges and medals |
| `openbf2.pages.arrange` | 0, 1 | Players arrange the pages for themselves: they move, size and hide blocks |
| `openbf2.hud.squadList` | 0, 1 | While he plays, his squad at the side of the screen: who is hurt comes first |
| `openbf2.hud.downScreen` | 0, 1 | Who lies there sees how long a medic can still help him, and how to give up |
| `openbf2.hud.healthLoss` | 0, 1 | On the bar of his life, what he has just lost of it |
| `openbf2.hud.sharpIcons` | 0, 1 | The small icons of the map are made four times as large when they are read, with clean edges: the files stay as they are. An icon with more than 64 dots from edge to edge is left alone |
| `openbf2.hud.mapShells` | 0, 1 | For shells and missiles that a mod puts on the map by a strategic object. The map of the HUD shows each one of his own side where it is, with a ring where it comes down, and none of the enemy. Without it there is one sign for all those of one name, in their middle, and either side sees those of both |
| `openbf2.hud.turnToContact` | 0, 1 | A key turns the gun of his seat to the contact of the radar that he looks at, as fast as it turns and without a shot |
| `openbf2.hud.orderWheel` | 0, 1 | A leader and a commander hold the key of the rose: a wheel of orders opens in its place |
| `openbf2.hud.radioList` | 0, 1 | What waits for the answer of a leader or a commander is a list, with a key for yes and one for no |
| `openbf2.hud.orderLine` | 0, 1 | A leader and a commander can write an order: two letters of a squad and of a place |
| `openbf2.spawn.placeView` | 0, 1 | Behind the page of the spawn, the place where he is going to come in |
| `openbf2.spawn.flyIn` | 0, 1 | From there into the soldier, when he comes in |
| `openbf2.spawn.weaponView` | 0, 1 | On that page, the thing of the kit that he has pressed stands before him in three dimensions |
| `openbf2.combat.damageNumbers` | 0, 1 | Over whom he hits, how much it was; never without sv.hitIndicator |
| `openbf2.combat.killerPanel` | 0, 1 | Who is killed reads who did it, with what, from how far, and how much life that one has left |
| `openbf2.combat.killerView` | -1, 60 | Seconds that the dead may look at the one who has killed him; -1: until he is back |
| `openbf2.combat.hurts` | 0, 1 | Who is hit is told how, by a bullet, a blast or in the head: for `hudBuilder.setHitEffect` |
| `openbf2.combat.missiles` | 0, 1 | Who sits in a vehicle that a missile follows is told where the missile is: for the `Missile...` variables of a HUD |
| `openbf2.kits.mixing` | 0, 3 | What may be exchanged in a kit that has no file in Menu/KitBuilder: 1 things of the same class of both armies, 2 of the same army, 3 of both |
| `openbf2.kits.accessories` | 0, 1 | Sights, silencers and paint of Menu/Accessories on the weapons; a file there says so by itself |
| `openbf2.kits.bots` | 0, 1 | Bots choose among the guns that may go into their kits |
| `openbf2.kits.unlocks` | 0, 2 | Who has the weapons that the mod unlocks: 0 who has earned them, 1 everybody, 2 the player by his career |
| `openbf2.kits.waitAfterDown` | 0, 1 | The wait for the next life begins with the death, not when he fell |
| `openbf2.kits.staysOn` | 0, 1 | Who has fallen is still seen with his kit on, until somebody takes it or the body is gone |
| `openbf2.squads.nameAgain` | 0, 3600 | A leader can name the next one, no sooner than so many seconds after the last time |
| `openbf2.squads.idleLeader` | 0, 3600 | Members can replace a leader who has done nothing for so many seconds |
| `openbf2.squads.spawnAfter` | 0, 600 | So many seconds nobody comes in at a leader who has just been named |
| `openbf2.squads.cameras` | 0, 1, 2 | Who waits to come in, and a leader, look through the eyes of a mate. 2: everybody of the squad does, while he fights as well |
| `openbf2.squads.records` | 0, 1 | A leader reads what each of his men has done in this round, and a commander what each of his side has |
| `openbf2.squads.marks` | 0, 60 | A member points at something with a key, and his squad, bots as well, knows of it for so many seconds |
| `openbf2.feel.shake` | 0, 1 | The view shakes by the components of a weapon, a round or a vehicle, and by who feels it ([shaking of the view](camera-shake.md)) |
| `openbf2.feel.stun` | 0, 1 | A bomb stuns who is close, bots as well, and who lies there has a sound of his own ([stunned and hit](stun.md)) |
| `openbf2.feel.hits` | 0, 1 | A hit throws the view and the weapon of a soldier ([stunned and hit](stun.md)) |
| `openbf2.radar.system` | Legacy, Advanced | Legacy: every radar is that of the original game, by its `radarRadius` alone. Advanced: the lines `ObjectTemplate.Ability.radar...` of the mod count. Without this line they count as soon as there is one ([ability-radar](ability-radar.md)) |
| `openbf2.feel.suppression` | 0, 1 | Rounds that pass close narrow the view of an enemy, and bots keep their heads down by the same numbers ([suppression](suppression.md)) |
| `openbf2.feel.death` | 0, 1 | Who falls sees it through his own eyes, looks about while he lies there, and leaves his body when he dies ([camera of the dead](death-camera.md)) |
| `openbf2.effects.lines` | 0, 1 | The lines `ObjectTemplate.fx...` of its effects count: bursts, shapes, curves, eddies, an effect where another one lands; with Direct3D 12 clods and sparks by the thousand, and smoke with light and shade ([effects](effects.md)) |
| `openbf2.effects.hide` | 0, 1 | The dust of an explosion hides who is behind it from bots, and his name from players, as much and as long as its particles say. `ObjectTemplate.fx.hides` of an effect says it otherwise: 0 never, 1.5 so many times as much, 12/3/4 a ball of 12 m for three seconds, gone after four more ([effects](effects.md), "What hides") |
| `openbf2.smoke.volume` | 0, 1 | Smoke of a round (`ObjectTemplate.smoke...`) fills the room it is in, stops at the walls, leaves by the door and hides the same from everybody, bots as well ([smoke that fills rooms](smoke-volume.md)). So does the dust of an explosion with `ObjectTemplate.fx.cloud` ([effects](effects.md), "Dust that fills a place") |
| `openbf2.lamps.many` | 0, 1 | With Direct3D 12 every lamp, flash and fire of a level lights what is about it, as many as there are, and walls hold the light back ([lamps](lamps.md)) |
| `openbf2.lamps.bounce` | 0, 1 | With Direct3D 12 walls and ground throw back the light that they get, in their colour, and a house without a light map is darker inside ([lamps](lamps.md)) |
| `openbf2.vision.darkness` | 0, 5000 | For the `Init.con` of a dark level: metres that a bot sees without a device for the night ([visions](visions.md#a-dark-level-for-bots)) |
| `openbf2.vision.bodies` | 0, 1 | How warm a soldier is for who sees by warmth ([visions](visions.md)), unless his template says so itself |
| `openbf2.vision.vehicles` | 0, 1 | The same of a vehicle that has been running, and of a wreck |
| `openbf2.command.plans` | 0, 1 | An order of the commander can wait until the squad is done with the one before (Shift), and the server gives it then |
| `openbf2.command.sky` | 0, 1 | His map goes over into the level itself, seen from above |
| `openbf2.command.cameras` | 0, 2 | He looks through the eyes of a soldier of his side: 1 while his satellite dish stands, 2 always |
| `openbf2.command.range` | 0, 5000 | So many metres he can be away from his posts and still command; 0: everywhere |
| `openbf2.command.linkRange` | 0, 5000 | And so many until his radio is gone for good; 0: two and a half times as far |
| `openbf2.command.postsNeedFlag` | 0, 1 | A post beside a flag serves nobody as long as the other side holds that flag |
| `openbf2.image.presets` | 0, 1 | What OpenBF2 adds to the picture is set by what the computer can do, for a player who has chosen nothing |
| `openbf2.image.grass` | 0, 1 | The grass of a level grows here and there, and not in the rows of the original game. As much of it, as high on the whole, and in the same places for everybody; on a server of the original game it stands where that has it |

0 is off for each of them. A few lines set what the player can still change for himself, and count as his own standard value: `openbf2.controls.parachuteOnJump`, `openbf2.controls.windowsKey`,
`openbf2.hud.pointer.perFrame`.

## OpenBF2.log

The console of Battlefield 2 throws away what is wrong with a line of a script. `OpenBF2.log` tells whoever makes a mod what it has said to OpenBF2 and what of it could not be used. It lies beside `BF2.exe`, or in
`Documents\Battlefield 2` where that folder cannot be written; a dedicated server writes `OpenBF2_server.log`. Each start begins a new one, each level has its heading, and the same line is told once.

```
== mods/mymod, functions of openbf2.con: 34 are there
openbf2.pages.menu 1 // openbf2.con(9)
...
Without a line, and so as in Battlefield 2 1.50: hud.orderLine, spawn.flyIn
! Scripts: openbf2.con(12): openbf2.combat.damageNumber: there is no such line; did you mean openbf2.combat.damageNumbers?

== Levels/Dalian_plant/
! Scripts: Objects/Weapons/common/RemoteControlledObjects/JammerControlObject.tweak(7): ObjectTemplate.asset.reloadTme: there is no such line; did you mean ObjectTemplate.asset.reloadTime?
```

It tells of lines that are only OpenBF2's: `openbf2.*`, `pageBuilder.*`, `ObjectTemplate.asset.*`, `aiSettings.*` and the like, of pages, accessories, kits, music, weather and the career, and of maps whose `.desc` promises what their
archive does not have. What else the scripts of a mod say in vain is as it has always been. In the code: `modlog::wrong` for what a mod has written and could not be used, never for what happens in a match.

## On the network

The server decides what counts in the match, each player's own mod what he sees. Both have the same mod, so both know the same. A client of Battlefield 2 1.50 on a server of OpenBF2 is told nothing that it does not know. A
client of OpenBF2 on a server of Battlefield 2 1.50 has the pages and the marks of its own mod, and nothing that needs an answer of the server.

## In the code

`Game/Functions/FunctionBook.*` holds the lines and has no engine in it (`Code/Tests/function_book.cpp`); `FunctionEngine.*` reads the files. Whoever adds a function gives it a line in `BF2_FUNCTIONS`, asks
`functions::has` or `functions::on` before anything of it happens, and adds the line to `ModKit/openbf2.con` and to this table.
