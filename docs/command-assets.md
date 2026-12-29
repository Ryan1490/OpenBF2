# Assets of the commander, as a mod writes them

`[CHOSEN, not recovered]` as a whole. The original game has five: scan, drone, artillery, supply crate, vehicle, with numbers that no file can change. A mod can change them, let its commander set them
before he uses them, take one away, and add its own, where the artillery of the game is declared: as templates in `Weapons/common/RemoteControlledObjects`, a `.con` and its `.tweak`. A level can do the same in its own `Objects`.
**Nothing written: the original, to the second, and nothing goes over the network for it.**

[ModKit](../ModKit/Objects/Weapons/common/RemoteControlledObjects) has the files that a mod begins with: dials for the five of the game, a drone that jams, and men out of the sky.
Two whole sets to read: [a modern mod](examples/commander/modern.con) and [one of the forties](examples/commander/ww2.con).

## Change one of the five

The lines go into the template that the game has for it already:

```
ObjectTemplate.activeSafe RemoteControlledObject UAVControlObject
ObjectTemplate.asset.duration 45
ObjectTemplate.asset.reloadTime 60
ObjectTemplate.asset.radius 120
```

| Of the game | Its template |
|---|---|
| Scan | `RemoteControlledObject SatelliteControlObject` |
| Drone | `RemoteControlledObject UAVControlObject` |
| Artillery | `RemoteControlledObject ArtilleryControlObjectUS`, `ArtilleryControlObjectMEC`: one of them is enough, both sides share it |
| Supply crate | `SupplyObject supply_crate` |
| Vehicle | `DropVehicle dropVehicle`: see *Vehicles* |

A mod need not touch the files of the game for that. The engine reads everything below `Objects` in the order of the names, folders called `common` first, so a folder of the mod's own such as `Weapons/ZZ_Mine` comes last and adds its lines.
A line about an object that is not there yet changes nothing; `OpenBF2.log` tells it ([mod-functions.md](mod-functions.md#openbf2log)).

## Let the commander choose

The five have dials when the mod gives them some; [Commander.con](../ModKit/Objects/Weapons/ZZ_OpenBF2/Commander.con) has those that suit most mods. The guns: how many shells, how wide, how fast one after
the other. The drone: how it searches, how wide, for how long, for whom. The scan: how its line goes over the map, how fast, which way, for whom. One, two or three crates; one or two vehicles, as long as the side has some left. Where they stand at first, it is the original to the second.
`ObjectTemplate.asset.noChoice radius` takes one away in a level, `ObjectTemplate.asset.noChoice` all of them.

**A dial is a number that goes, or a few notches.** One that goes is set with the wheel over it, or with its two buttons; the radius with the wheel over the map as well, where the circle grows or shrinks
under the pointer (with Ctrl the wheel moves the map closer, as it always does).

```
ObjectTemplate.activeSafe RemoteControlledObject ArtilleryControlObjectUS
ObjectTemplate.asset.range radius 15 150 5 x1.4 x1
```

From 15 to 150 metres by 5. At 15 it takes 1.4 times as long until the guns are ready again, at 150 as long as ever, and in between as much as lies between: where the asset stands by itself (`ObjectTemplate.asset.radius`,
or what the guns, the drone and the scan of the mod do) it costs nothing. `ObjectTemplate.asset.start radius 60` has it stand somewhere else at first. Up to 400 steps.

```
ObjectTemplate.activeSafe RemoteControlledObject ArtilleryControlObjectUS
ObjectTemplate.asset.reloadTime 60
ObjectTemplate.asset.choice shells 6 x0.6
ObjectTemplate.asset.choice shells 15 x1
ObjectTemplate.asset.choice shells 30 x1.8
ObjectTemplate.asset.choice radius 25 x1.3
ObjectTemplate.asset.choice radius 50 x1
ObjectTemplate.asset.choice radius 90 x1.1
ObjectTemplate.asset.start shells 15
ObjectTemplate.asset.start radius 50
```

`x2` as a notch means twice what the asset has by itself. Up to six dials, of eight notches at most. A dial has the name of a line, and its notch is the value of that line for this one use; the factor is how much longer it takes until it is ready again. The page shows
that time before he fires. `start` is where the dial stands at first, and what the AI or a client of the original game gets.

## Add one

A template of the class `CommanderAsset`, beside those of the game's artillery and drone, with a type that says what it does:

```
rem Weapons/common/RemoteControlledObjects/MissileControlObject.con
ObjectTemplate.create CommanderAsset MissileControlObject
ObjectTemplate.rcType RCStrike
include MissileControlObject.tweak

rem Weapons/common/RemoteControlledObjects/MissileControlObject.tweak
ObjectTemplate.activeSafe CommanderAsset MissileControlObject
ObjectTemplate.asset.name "Cruise missile"
ObjectTemplate.asset.post RCSatellite
ObjectTemplate.asset.projectile my_cruise_missile
ObjectTemplate.asset.speed 70
ObjectTemplate.asset.delay 6
ObjectTemplate.asset.reloadTime 300
ObjectTemplate.asset.safe 120
```

**Why a class of its own.** Battlefield 2 numbers its templates in the order in which it reads them, and a server speaks of them by these numbers. `CommanderAsset` is a class that only OpenBF2 has: the original game makes nothing of it, and
OpenBF2 counts it apart. So one player with this file, one without it and one with the original game still mean the same by every other number, and the asset is the server's: it tells each commander what he has. A type of the table below on
a `RemoteControlledObject` is refused, and `OpenBF2.log` tells it. Whatever the asset throws or drops is a template of the mod like all others, which every player needs.

**It needs a building**, like the drone its trailer: destroyed, the asset is gone until somebody repairs it. Which one, there are three ways to say:

- `ObjectTemplate.addTemplate MissileControlObject` in the template of a building or of a gun, as `usart_lw155` has `ArtilleryControlObjectUS`. Whatever carries it is its post. A map or a side without one does not have the asset at all.
- `ObjectTemplate.asset.post RCUav`, `RCSatellite` or `RCArtillery`: the trailer, the dish, the guns of the game; or the name of any template.
- `ObjectTemplate.asset.post none`: it needs nothing.

A side that shall not have it: `ObjectTemplate.asset.team 1`, or two templates, each on the building of its army.

| `rcType` | What it does |
|---|---|
| `RCStrike` | Lets a projectile of the mod fall, once or several times. It must be one that the network carries (`ObjectTemplate.setNetworkableInfo`), as those of the guns are in the original game: then every player sees it, also one who has the original |
| `RCDrop` | Lets an object of the mod come down on a parachute: a vehicle, a gun, a crate. It must be on the network as well |
| `RCRecon` | Another drone that looks, with a sensor of its own: see *Drones* |
| `RCJammer` | A drone that jams a place: see *The jammer* |
| `RCParadrop` | A place where men of the side come to life for a while, by parachute or on the ground: see *Men out of the sky* |
| `RCGunship` | What flies about a place and shoots: see *The gunship* |

## Drones

What the drone of the game sees is measured by the server (`docs/ability-radar.md`, *Missions*): whoever has a client of OpenBF2 gets measurements, not the enemies themselves, and the circle is where the
server says. A client of the original game still gets the enemies in it, as before. `ObjectTemplate.asset.measure original` for the `drone` keeps the old way for everybody.

- **Along with a squad.** `.follow 1.5`: the drone can go along with a squad instead of staying over a place, and needs that much longer until the next one. It follows whoever leads it, some metres behind,
  22 m/s at most. The `drone` has 1.5 as delivered; a line with another number changes it.
- **Along a way.** `.path once`, `back` or `loop`: it flies along a way that the commander draws on the map, from place to place, up to twelve of them, and around the corners in a curve. At the end it stays there, turns back, or goes on
  to the first place and around again. `.path still`, as delivered, is one place. A dial of the `drone` and of the jammer: `ObjectTemplate.asset.choice path back x1.3`; one that flies along a way takes 1.3 times as long until
  the next one, and nobody pays for a way that he has not drawn. `.speed 22`: metres a second, 3 to 200, along a way and behind a squad. A cone looks where it goes.
- **How fast it searches.** `.pace 100`, 10 to 400: how fast the beam goes round, a cone swings or one pulse comes after the other, in percent of the usual. Whom it finds is told when the beam, or the wave of the
  pulse, comes to him, so a slow one tells later again where he is. A dial: `ObjectTemplate.asset.range pace 25 200 25 x1 x1`. `steady` has none.
- **How it searches.** `.mode sweep`, a beam that goes round, as in the original; `cone`, 70 degrees ahead of the place and twice as far, which the commander turns with a second click, or which looks where the
  squad does that it goes along with; `pulse`, a wave from the middle to the edge every four seconds, that finds each when it comes to him, and nobody in between; `steady`, everybody all the time. A dial of the `drone` as delivered; `steady` takes twice as
  long until the next one. A `.radar` line goes before it.
- **What it looks for.** `.targets all`, or some of `foot`, `ground`, `air`, `sea`; `.share team`, `squad` (the one that it goes along with) or `commander`. Both can be dials.
- **What is heard** when it finds somebody new: `ObjectTemplate.asset.radar radarSound <name>`, a sound of `GameSounds.con`, at most every `radarSoundCooldown` seconds (0.5). Without a line it is
  `HUD_Satellite_target`, as in retail; `none` is silent. Everybody hears it whose map shows it.
- **Its sensor.** `.radar <key> <value>` takes any line of `docs/ability-radar.md` that says how something is measured: `ObjectTemplate.asset.radar radarDetectProne 0`.
- **One in the air.** `.group <word>`: no more than one asset of a group flies for a side at a time. `drone` and `jammer` are both of the group `uav`, for there is one trailer: one looks or one blinds.
- **Its craft.** That of `UAVControlObject` in the mod, or `.object <side 1> [<side 2>]`, a `UAVVehicle`; `none`: nothing that one could see. Whoever shoots it down ends it, also for the server, which in
  the original game went on until its time was up.

```
ObjectTemplate.create CommanderAsset HighDroneControlObject
ObjectTemplate.rcType RCRecon
ObjectTemplate.asset.name "High altitude"
ObjectTemplate.asset.post RCUav
ObjectTemplate.asset.group uav
ObjectTemplate.asset.object my_high_drone
ObjectTemplate.asset.radius 200
ObjectTemplate.asset.duration 40
ObjectTemplate.asset.reloadTime 150
ObjectTemplate.asset.targets ground air
ObjectTemplate.asset.radar radarSweepTime 4
```

## The scan

The satellite of the original goes over the map once, from the west to the east, and whom its line passes is on the map of the commander for a few seconds. A mod can let him set it, on `SatelliteControlObject`:

```
ObjectTemplate.activeSafe RemoteControlledObject SatelliteControlObject
ObjectTemplate.asset.choice mode pass x1
ObjectTemplate.asset.choice mode back x1.5
ObjectTemplate.asset.choice mode strip x0.6
ObjectTemplate.asset.range radius 50 500 25 x0.7 x1.6
```

| Line | |
|---|---|
| `.mode pass` \| `back` \| `strip` | Once over the map; there and back, in twice the time, which shows who has moved in between; over a strip of it alone, in half the time, where he clicks |
| `.radius` | Of a strip: half its width. The wheel over the map sets it. It costs nothing where the mode has no width |
| `.pace` | How fast, in percent of the original. Slower than 100 its marks stay longer by as much |
| `.lying` | At more than this pace it misses men who lie on the ground. 100 without the line; 400, the fastest there is, and it never does |
| `.direction east` \| `south` | From the west to the east, or from the north to the south |
| `.share commander` \| `squad` \| `team` | Who sees whom it finds: the commander alone as in the original, the squad that he has chosen as well, or his whole side |

- Once, to the east, at 100, for the commander alone: that is the scan of the original to the last second, and it is done by the code of the original.
- Anything else is measured by the server, as a drone is: it says where the line stands and whom it has just passed, and nobody else is told. A circle that blinds hides from it whoever stands inside.
- What the line finds is a dot at the place where he was then, without an arrow: it does not follow him.
- What is measured goes to whoever is in the game: a commander who has fallen is told to spawn first, and nothing is spent. The scan of the original can be asked for all the same.
- A client of the original game that is told of it sees the line of the original, and none of the marks that the server measures.

`Game/Command/ScanLine.h` says where the line is after so many seconds and whom it has passed (`Code/Tests/scan_line.cpp`), `Scans` does it on the server, `Menu/MapContacts` and `Bf2MenuMapNode::drawScanLine` show it.

## The jammer

[JammerControlObject.con and .tweak](../ModKit/Objects/Weapons/common/RemoteControlledObjects/JammerControlObject.tweak) of ModKit. Whoever makes a match can switch it off, like everything that a commander has: *Commander* of *Create a match*.

| `.effect` | What |
|---|---|
| `blind` | The circle is a hole in the maps of the enemy: neither his own people nor vehicles, contacts, flags or marks. What stands in it is not seen by his drones, scans and radars, and nobody tells his side of it. Whoever of his side stands in it has nothing left of his map but his own arrow, and the cameras of men in it are snow |
| `shield` | No missile of the enemy finds a target in the circle, nor out of it |
| `both` | `blind` and `shield` |
| `decoys` | The maps of the enemy show five men who walk about in the circle and are not there |

Older files say `map` for `blind`, `lock` or `cover` for `shield`; those words still work. Two notches of a dial that mean the same are one, with the price of the later one.

- The circle reaches from the ground to `.top` metres (300). `.targets` says whom it touches, `.radius` and `.duration` how far and how long, `.follow` as above. Nearer than `.burn` metres (40) everything works.
- **A missile that is already on its way loses its target as well** as soon as that is in the circle, and flies straight on: what stands still in front of it can still be hit. Those 40 metres are counted from whoever has fired, not from the
  missile: it does not find the target again in its last metres. If he is dead or gone by then he is not near.
- **Never touched**: orders, the spawn, the chat, what a player or a bot sees with his eyes, missiles that somebody steers himself (wire, camera) and those that a commander sends to a place.
- **Ways out**: leave the circle, shoot the craft down, destroy the trailer, go near.
- The whole side that is blinded has the hole in all of its maps, where it is and as wide as it is. Where missiles find nothing is on no map of the enemy: whoever aims there reads *lock jammed*. Of decoys nobody tells them.
- The page never says how many it touches. The server refuses the target only after it has tested everything else, so that a refusal tells nothing about what stands behind a hill.
- How long still is told to the side that jams alone. The other side reads *Enemy jamming* where its map or its camera is gone.
- It cannot be ready again before it has been away for 15 seconds, whatever its notches cost.
- The page of the commander has three things to set: what it does, how far (the wheel), how long; and he clicks a place or a squad. `command.quiet` of `contents.con` hides the others that a mod may have, `jam:path jam:targets`: the kind of the asset, a colon and the dial.

### How it looks

The circle of a drone and of a jammer on the maps of the pages is the mod's to say, in the file of that asset (`JammerControlObject.tweak`, `UAVControlObject.con`):

```
ObjectTemplate.asset.look beam lost
ObjectTemplate.asset.lookColor #b28cff #ff5048
```

Without these lines the circle of a jammer has a colour for each thing that it does, on the maps of its own side: violet blinds, orange shields, sea green deceives (`map.jammer.own.colour`, `.shield.colour`, `.decoys.colour` of
`contents.con`). It is on the small map of the match as well.

The first word is for its own side, the second one for the enemy. One word alone leaves the enemy's as it is; the enemy is told nothing of a drone. Colours are `#rrggbb` or `178/140/255`.

Whatever the look, where the enemy is blind there is a hole in his map, with *enemy jamming* as far as there is room for it, and its own side sees all that goes on there: `lost`, `snow`, `glitch` and `dead` are a plain
circle for that side.

| Look | |
|---|---|
| `lost` | Short lines that jump: of a hole, as delivered |
| `snow` | It crackles like the map of whoever stands in it; a hole is as with `lost`, for that is what older files mean |
| `waves` | Waves in pieces go out from the craft |
| `glitch` | The map itself jumps about in stripes |
| `dead` | The map goes out: dark, with a torn edge that moves |
| `beam` | A plain circle whose edge empties with its time: of a drone and of a jammer for its own side, as delivered. The beam of a drone goes round over any look, in the colour given here |
| `rings` | Rings of dashes with a label, as before December 2026 |
| `images/my_jam.png` | A picture of the mod in `Menu/Pages`, over the whole circle, in that colour (`#ffffff`: as it is). `ObjectTemplate.asset.lookFrames 8 12`: eight frames side by side, twelve a second |

Where the asset says nothing the pages have a look for each: `map.jammer.own`, `map.jammer.enemy`, `map.drone` and their `.colour` in [`contents.con`](pages.md). The server reads the lines and tells each side its own
(`l=` at the end of a `zone` line), so everybody in a match sees the same. All of it is drawn by one element, `Jam` in `Menu/Modern/ModernMenuArc.cpp`, fourteen times a second.
The small map in the match has the same hole, over all that it draws, in the colours above (`Menu/MapHoles.h`, `Code/Tests/map_holes.cpp`); of the other circles it has none.

### What a client takes

A server tells which pictures to draw: `.icon` of an asset, and its look. A client takes only pictures of its own copy of the mod: a name in `Menu/Pages`, or `game:` and a path in the archives. A name with `..`, a drive, another
computer or a quote in it is left out, and the asset is drawn with the picture of the engine. The pages refuse a drive in any name that they open, wherever it comes from. Checked by `Code/Tests/asset_book.cpp`.

The server does not send what his side would find of the enemy in a circle that blinds. The hole over his own people, over the flags and over the marks is drawn by the client, and so are the words *enemy jamming* and *lock jammed*. The small map has the word in the letters
that the mod has for the names of its flags; both words are texts of the pages (`jam.told.map`, `jam.told.lock`). A client of the original game has neither hole nor snow. It is told that the drone is gone as long as it
stands in the circle, and its missiles find nothing; enemies near enough to be in its world anyway may still show on its map.

What it does to a player is heard: a click, a loop of noise for as long as it lasts, and its end (`sounds.jamOn`, `sounds.jam`, `sounds.jamOff` of `contents.con`, [pages.md](pages.md#what-is-heard); `shaders/openbf2_jam*` of the engine).

## Men out of the sky

[ParadropControlObject.con and .tweak](../ModKit/Objects/Weapons/common/RemoteControlledObjects/ParadropControlObject.tweak) of ModKit:

```
ObjectTemplate.create CommanderAsset ParadropControlObject
ObjectTemplate.rcType RCParadrop
ObjectTemplate.asset.post none
ObjectTemplate.asset.height 200
ObjectTemplate.asset.places 6
ObjectTemplate.asset.duration 45
ObjectTemplate.asset.who squad
ObjectTemplate.asset.clear 80
ObjectTemplate.asset.safe 150
ObjectTemplate.asset.first 60
ObjectTemplate.asset.reloadTime 180
```

- The commander presses a place on his map. With `.who squad` it is for the squad that he has chosen, and for the whole side if he has chosen none; with `team` always for the side. Its leader may use it like the others.
- It is a spawn group like that of a squad leader. Whoever waits to come in chooses it on his page or on the map, where the place, how many can still come and for how long is told. A client of the original game sees
  it on its map as well, but there a leader cannot choose that of his own squad: the original keeps him out of it.
- Everybody jumps on the way from his own base and comes down in the circle (`.radius`, 25) if he does not steer: the server lets him begin so far before it that the parachute carries him there. `.glide` is how many
  metres that one goes ahead for each metre down: 1.5, as that of the original does without a hand on it. With `OPENBF2_MENU_TRACE` the log says what it has been for each of them, for a mod with another parachute.
- The parachute opens by itself after a second. Whoever has none in his kit, and everybody with `.height 0`, begins on the ground there.
- **Refused**: with an enemy within `.clear` metres (80). The plane has turned back then, and there is no other one for 20 seconds, so that nobody looks for enemies in this way. Without open sky: something stands on every
  one of twelve ways in, from the full height, half and a quarter of it. Beyond the map, or within `.safe` metres of a base that cannot be taken.
- No model and no sound of a plane: the original has none.

## The gunship

Nothing of the kind in the original, so there is none before a mod writes one:

```
ObjectTemplate.create CommanderAsset GunshipControlObject
ObjectTemplate.rcType RCGunship
ObjectTemplate.asset.name "AC-130"
ObjectTemplate.asset.body my_ac130
ObjectTemplate.asset.orbit 250 600
ObjectTemplate.asset.speed 70
ObjectTemplate.asset.duration 60
ObjectTemplate.asset.health 1500
ObjectTemplate.asset.gun my_shell_105 1 6
ObjectTemplate.asset.gun my_shell_40 4 2.5 450
ObjectTemplate.asset.gunner commander
ObjectTemplate.asset.post RCUav
ObjectTemplate.asset.safe 150
ObjectTemplate.asset.reloadTime 420
```

- It turns to the left about the place, `.orbit` metres above the ground there and away from it, at `.speed` metres a second. Nobody sits in it.
- `.gun <projectile> <shells> <seconds> [<speed>]`, up to three: a projectile of the mod that the network carries, how many shells in one burst, seconds between two bursts, metres a second (300). A level that wants others
  begins with `.nogun`. `.radius` is how far from the aim they fall (4), `.delay` the seconds until the first one (3).
- `.gunner commander`: he looks from up there, without colours, and presses a place in the picture: the guns shoot there for 15 seconds, or until he presses another one. They reach 0.7 of the way out to its circle.
  `auto`: it looks for itself, once a second, and shoots at the enemy whom it sees nearest to its last aim: nobody behind something, nobody whom a drone hides, nobody within 25 metres of one of its own. `none`: at the place where it was sent.
- `.body` is optional: an object of the class `UAVVehicle` with a geometry of its own, the only one that the network moves without anybody in it. Without a body nobody sees it, and it cannot be shot down. `.health` is what it
  takes, whatever hit points the armour of the object has; without that line it is those. For bots at a gun against aircraft it needs an `aiTemplate`, like any other object.
- It leaves when its time is up, when it has been shot down, or with the installation that it needs.

## Vehicles

The original game lets one vehicle fall for a side, `gameLogic.setTeamDropVehicle`. A map can give a commander several to choose from, and say of each how often. The lines stand in its `Init.con`, or in a
script that this one runs:

```
gameLogic.setTeamDropVehicle 2 usjep_hmmwv          rem as before: the one that falls when nobody says which
gameLogic.addTeamDropVehicle 2 usapc_lav25
gameLogic.addTeamDropVehicle 2 ustnk_m1a2
gameLogic.setDropVehicleReload 2 ustnk_m1a2 180     rem seconds until the next one of it
gameLogic.setDropVehicleLimit 2 ustnk_m1a2 1        rem in a round
gameLogic.setDropVehicleAtOnce 2 ustnk_m1a2 1       rem on the map at the same time
gameLogic.setDropVehicleFirst 2 ustnk_m1a2 120      rem not in the first two minutes of a round
gameLogic.setDropVehiclePlayers 2 ustnk_m1a2 16     rem only with so many players, bots included
gameLogic.setDropVehicleName 2 ustnk_m1a2 "Abrams"  rem a text or a key of the texts; without it as the game calls it
gameLogic.clearTeamDropVehicles 2                   rem and begin anew
```

- The side is 1, 2, or 0 for both. Up to twelve vehicles for a side; the order is that of the page. Any vehicle of the mod will do, also one that does not stand on the map.
- What is not said has no end. A map without these lines is as it was in the original.
- **How many of all of them may stand there at once** is `gameLogic.setNumDropVehiclesForTeam`, and whoever writes that line means it. Without it the original has two, which are two falls of one. Where the dial *Number*
  lets several fall at once it is still two falls, so two of two make four (`drops::most`). When fewer are left than he has chosen, the page says how many it will be, and why.
- **They are heard only while the map is being loaded.** Later a console, that of a server or of a player, changes nothing. `gameLogic.setTeamDropVehicle` and `gameLogic.setNumDropVehiclesForTeam` (how many of all of
  them may stand on the map, 2 without the line) are those of the original and work as they always have.
- The asset has its own time, a minute: nothing falls again before that. A vehicle with a time of its own is ready again after it, while the others already are.
- The game of the original does not know these lines and goes on: its commander has the first one of the list that is ready.
- For a match on one's own computer the page *Create a match* changes all of it, for that match alone (`docs/match-rules.md`).

The commander unfolds the list below *Vehicle*, presses one and then the map. On the wheel of the orders (`docs/orders.md`) the wheel of the mouse goes through them. A leader who asks for one there says which; the
commander reads it in the request, and *Send* sends that one. A commander who is a bot sends what was asked for if it is ready, else what serves the squad best: something in which all of them sit, a tank where
tanks of the enemy are known, and the last one of a round only then (`fallWorth` in `CommandRules.h`).

`Game/Command/DropList.h` has the rules, without the engine (`Code/Tests/drop_list.cpp`); `DropVehicles` keeps what a round has used and tells the players of the side (`kRidesBlock`, `drop` and `wish` lines of the
state). An order names the vehicle, `asset vehicle 120/14/-300 v=ustnk_m1a2`, and the server judges it like any other. For trials of the engine `OPENBF2_CONSOLE_LINES=1` lets the console speak these lines during a match.

## All lines

| Line | For | Meaning |
|---|---|---|
| `ObjectTemplate.rcType <type>` | | What a template of the mod is, one of the six above; up to 24 with the five |
| `.enabled 0` | all | A level does without it, or a mod without one of the five |
| `.name`, `.hint`, `.icon` | all | A key of `ModernMenu/texts/<language>.txt` or the text itself, a line of explanation, a picture |
| `.order` | all | 0 to 99: its place on the page, 50 without the line |
| `.post RCUav` \| `RCSatellite` \| `RCArtillery` \| `<template>` \| `none` | all | The building that has to stand; without this line, whatever carries the template by `addTemplate` |
| `.from post` \| `link` \| `anywhere` | all | Where the commander has to be, if the match has such a rule (`docs/commander.md`) |
| `.reloadTime` | all | Seconds from the end of one use to the next, 5 to 3600 |
| `.first` | all | Seconds at the beginning of a round without it |
| `.charges` | all | How often in a round |
| `.minPlayers` | all | Players in the match, bots included |
| `.team 0` \| `1` \| `2` | all | One side alone; 0: both |
| `.choice`, `.range`, `.start`, `.noChoice` | all | Dials, as above |
| `.safe` | not the scan, not the drone | Metres around a base of the enemy that cannot be taken, where our page does not let it be used |
| `.duration` | scan, drone, recon, jam, reinforce, aircraft | Seconds that it runs |
| `.mode`, `.direction`, `.lying` | scan | See *The scan* |
| `.radius` | drone, artillery, strike, recon, jam, reinforce, aircraft, and a scan that goes over a strip | Metres |
| `.targets`, `.follow`, `.group` | drone, recon, jam (`.group`: all) | Whom it looks for or jams; along with a squad; one of a group at a time |
| `.path`, `.speed` | drone, recon, jam | Along a way, and how fast. See *Drones* |
| `.pace` | scan, drone, recon | How fast it searches, in percent |
| `.share` | scan, drone, recon | Who is told whom it finds |
| `.measure`, `.radar` | drone, recon | See *Drones* |
| `.effect`, `.burn`, `.top` | jam | See *The jammer* |
| `.look`, `.lookColor`, `.lookFrames` | drone, recon, jam | See *How it looks* |
| `.height`, `.places`, `.who`, `.clear`, `.glide` | reinforce | See *Men out of the sky* |
| `.body`, `.orbit`, `.speed`, `.health`, `.gun`, `.nogun`, `.gunner` | aircraft | See *The gunship* |
| `.shells` | artillery, strike | How many, of all guns together; a gun that is destroyed takes its share with it. With fewer shells than guns only so many guns fire |
| `.rhythm` | artillery, strike | Seconds from one shell to the next, of each gun |
| `.delay` | artillery, strike, aircraft | Seconds until the first one |
| `.projectile`, `.speed`, `.angle`, `.height`, `.rhythm` | strike | What falls, metres a second (150), degrees against the ground (75), from how high (400), seconds between two (0.4) |
| `.object <side 1> [<side 2>]`, `.count`, `.height`, `.life` | drop | What comes down, how many, from how high, seconds until it is taken away again |

Each is written `ObjectTemplate.asset.<line>` after the template has been made or made active. One that makes no sense changes nothing and is said in the log with its file, its line and what it should have been. An asset whose object or projectile does not exist, or that the network does not
carry, is left out, and the others stay. `openbf2.command.assets` in the console lists what there is.

## How it works

The server alone decides. A page sends the name of the asset, the place and the numbers of the notches; the server takes its own values, checks who asks, the installation, the distance, the time, the
charges and the enemy bases, and answers why not. Everything is counted for a side, not for a player, so another commander does not make it ready again. A player who joins is told the list once
(`kBookBlock`); what is left of each goes with the state of the command (`own` lines, `docs/bot-commander.md`).

`Game/Command/AssetBook` reads the lines and has the rules, without the engine (`Code/Tests/asset_book.cpp`); `AssetEngine` does it in the game; `CommandServer` asks both. The numbers of the original are
in `GameLogic` (30 and 5 s, 100 m, 11 and 16 s), `SupplyDropManager` and `CommanderToolsManager` (59.9 s) and `ArtilleryHandler` (2 s, and `minTimeBetweenActivation` of the guns).

What flies is in `Game/Command/Flights`: its craft, its mission, its zone, whom it goes along with and when it ends. `Route.h` says where on its way it is, what of it it has the time for and what remains of
a line drawn by hand, for the server and for the page (`Code/Tests/flight_route.cpp`). An order has the way as one word, `w120/-40/300/-20`, whole metres; the server takes it only from who commands, and only on the map. `JamField.h` has the rules of a zone, without the engine (`Code/Tests/jam_field.cpp`).
`Landings` opens and closes a place for men out of the sky, `DropPlan.h` says where they jump (`Code/Tests/drop_plan.cpp`); `ServerGameLogic::uPlayingSpawning` asks it where somebody begins. `Ships` leads what flies about
a place and shoots, `Orbit.h` where it is, for the server and for the picture of whoever aims (`Code/Tests/ship_orbit.cpp`).

## Bots

A commander who is a bot uses whatever his side has, those of a mod among them. A strike goes where the artillery would, never where the last one is still coming down, and in place of the guns when a squad asks while they
are not ready. A crate or a vehicle of the mod stands in for that of the game in the same way; a gun that is dropped goes to a squad that holds something against several. Of his drones he takes one that looks where
little is known of the place that a squad is about to attack, and one that jams maps where he knows enough. While a squad is still well ahead of its goal the drone flies on from that squad to it, and looks at what lies between; when two squads are on their way to places not
far from each other it goes to and fro between the two; and where somebody fights it stays (`lookWay` in `CommandRules.h`). He covers one of ours whom a missile has just found, and now and then he lays false tracks far from the attack.
He opens a paradrop for the squad of whom most wait to come back, when every flag of his is far from what it is on: beside that place, on his own side of it, away from the enemies he knows of. The bots of that squad come back
there. A gunship goes where the artillery would, and from then on he aims it at whatever he has seen in the last seconds.
His scan is for his whole side where the mod has a notch for that and a player is in one of his squads: what he alone sees is of no use to them.
He is touched like a player: his drone and his scan do not see into a circle, decoys are enemies to him, his men get no lock.

## Between two messages

A server tells twice a second where a drone and its circle are. For what flies it says how fast and which way as well (`goes` line), and a client goes on by that, and makes up for the difference in eight tenths of a second
instead of jumping (`ZoneMotion.h`, `Code/Tests/zone_motion.cpp`). The beam turns with every picture.

## Not yet

- A client of the original game keeps its own countdowns on its screen, whatever the server counts.
- A jammer that is carried by a vehicle or by a soldier.
- The sound of a plane that a mod could give to a paradrop, or to a gunship without a body.
