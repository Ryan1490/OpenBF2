# Assets of the commander, as a mod writes them

`[CHOSEN, not recovered]` as a whole. The original game has five: scan, drone, artillery, supply crate, vehicle, with numbers that no file can change. A mod can change them, let its commander set them
before he uses them, take one away, and add its own, in `Command/*.con`: a folder of that name in the mod, or one in its `Menu_server.zip`. A level has its own in `Command/*.con` of its `server.zip`, read
after those of the mod. The original engine
never reads that folder, so the same mod still runs on it. **Nothing written: the original, to the second, and nothing goes over the network for it.**

## Change one of the five

```
commandAsset.edit drone
commandAsset.duration 45
commandAsset.reloadTime 60
commandAsset.radius 120
```

## Let the commander choose

The guns and the drone have dials without a line of the mod: half, whole or double the shells, a tight, normal or wide salvo; a small, normal or large circle of the drone, for a short, normal or long time. In
the middle, where they stand, it is the original to the second. `x2` as a notch means twice what the asset has by itself. A line of the mod for one of these dials takes its place;
`commandAsset.noChoice radius` takes one away, `commandAsset.noChoice` all of them.

```
commandAsset.edit artillery
commandAsset.reloadTime 60
commandAsset.choice shells 6 x0.6
commandAsset.choice shells 15 x1
commandAsset.choice shells 30 x1.8
commandAsset.choice radius 25 x1.3
commandAsset.choice radius 50 x1
commandAsset.choice radius 90 x1.1
commandAsset.start shells 15
commandAsset.start radius 50
```

Up to four dials of eight notches. A dial has the name of a line, and its notch is the value of that line for this one use; the factor is how much longer it takes until it is ready again. The page shows
that time before he fires. `start` is where the dial stands at first, and what the AI or a client of the original game gets.

## Add one

```
commandAsset.create missile strike
commandAsset.name "Cruise missile"
commandAsset.needs satellite
commandAsset.projectile my_cruise_missile
commandAsset.speed 70
commandAsset.delay 6
commandAsset.reloadTime 300
commandAsset.safe 120

commandAsset.create truck drop
commandAsset.name "Truck"
commandAsset.object us_truck ch_truck
commandAsset.reloadTime 120
commandAsset.charges 3
```

| Kind | What it does |
|---|---|
| `strike` | Lets a projectile of the mod fall, once or several times. It must be one that the network carries (`ObjectTemplate.setNetworkableInfo`), as those of the guns are in the original game: then every player sees it, also one who has the original |
| `drop` | Lets an object of the mod come down on a parachute: a vehicle, a gun, a crate. It must be on the network as well |
| `recon` | Another drone that looks, with a sensor of its own: see *Drones* |
| `jam` | A drone that jams a place: see *The jammer* |

## Drones

What the drone of the game sees is measured by the server (`docs/ability-radar.md`, *Missions*): whoever has a client of OpenBF2 gets measurements, not the enemies themselves, and the circle is where the
server says. A client of the original game still gets the enemies in it, as before. `commandAsset.measure original` for the `drone` keeps the old way for everybody.

- **Along with a squad.** `.follow 1.5`: the drone can go along with a squad instead of staying over a place, and needs that much longer until the next one. It follows whoever leads it, some metres behind,
  22 m/s at most. The `drone` has 1.5 as delivered; a line with another number changes it.
- **What it looks for.** `.targets all`, or some of `foot`, `ground`, `air`, `sea`; `.share team`, `squad` (the one that it goes along with) or `commander`. Both can be dials.
- **Its sensor.** `.radar <key> <value>` takes any line of `docs/ability-radar.md` that says how something is measured: `commandAsset.radar radarDetectProne 0`.
- **One in the air.** `.group <word>`: no more than one asset of a group flies for a side at a time. `drone` and `jammer` are both of the group `uav`, for there is one trailer: one looks or one blinds.
- **Its craft.** That of `UAVControlObject` in the mod, or `.object <side 1> [<side 2>]`, a `UAVVehicle`; `none`: nothing that one could see. Whoever shoots it down ends it, also for the server, which in
  the original game went on until its time was up.

```
commandAsset.create high recon
commandAsset.name "High altitude"
commandAsset.needs uav
commandAsset.group uav
commandAsset.object my_high_drone
commandAsset.radius 200
commandAsset.duration 40
commandAsset.reloadTime 150
commandAsset.targets ground air
commandAsset.radar radarSweepTime 4
```

## The jammer

There without a line of the mod where the match allows it: *Jamming drone* on the tab *Commander* of *Create a match*, or `openbf2.command.jammer` on a server. -1, as delivered: in a match on one's own computer,
not on a dedicated server; 0: no; 1: yes. A mod changes it with `commandAsset.edit jammer`, or takes it out with `commandAsset.remove jammer`.

| `.effect` | For whom | What |
|---|---|---|
| `map` | the enemy in the circle | Nobody tells him where ours are: not the drone, not the scan, no radar of his side, nobody by voice. What stands in the circle is not seen by their drones, scans and radars either |
| `lock` | the enemy in the circle | His missiles find no target |
| `both` | the enemy in the circle | Map and missiles |
| `cover` | ours in the circle | No missile of the enemy finds them, from wherever it comes |
| `decoys` | the other side | Its maps show five men who walk about in the circle and are not there |

- The circle reaches from the ground to `.top` metres (300). `.targets` says whom it touches, `.radius` and `.duration` how far and how long, `.follow` as above. Nearer than `.burn` metres (40) everything works.
- **Never touched**: orders, the spawn, the chat, what a player or a bot sees with his eyes, missiles that somebody steers himself (wire, camera) and those that a commander sends to a place.
- **Ways out**: leave the circle, shoot the craft down, destroy the trailer, go near.
- The commander of the other side sees that something jams: a wide circle beside the true one, that closes in on it within ten seconds. Decoys do not tell on themselves. His view from above and the cameras of men in the circle are snow.
- The page never says how many it touches. The server refuses the target only after it has tested everything else, so that a refusal tells nothing about what stands behind a hill.
- It cannot be ready again before it has been away for 15 seconds, whatever its notches cost.

Snow over the maps and the words *jammed* and *lock jammed* are for the eye alone: the server has not sent what they hide. The small map has the word in the letters
that the mod has for the names of its flags; both words are texts of the pages (`jam.told.map`, `jam.told.lock`). A client of the original game has no snow. It is told that the drone is gone as long as it
stands in the circle, and its missiles find nothing; enemies near enough to be in its world anyway may still show on its map.

## All lines

| Line | For | Meaning |
|---|---|---|
| `commandAsset.edit <name>` | | What follows is about this one: `scan`, `drone`, `artillery`, `crate`, `vehicle`, or one of the mod |
| `commandAsset.create <name> <kind>` | | A new one, `strike`, `drop`, `recon` or `jam`; up to 24 with the five |
| `commandAsset.remove <name>` | | Takes it away |
| `.name`, `.hint`, `.icon` | all | A key of `ModernMenu/texts/<language>.txt` or the text itself, a line of explanation, a picture |
| `.order` | all | 0 to 99: its place on the page, 50 without the line |
| `.needs satellite` \| `uav` \| `guns` \| `none` | all | The installation that has to stand. A map or a side without it does not have the asset at all |
| `.from post` \| `link` \| `anywhere` | all | Where the commander has to be, if the match has such a rule (`docs/commander.md`) |
| `.reloadTime` | all | Seconds from the end of one use to the next, 5 to 3600 |
| `.first` | all | Seconds at the beginning of a round without it |
| `.charges` | all | How often in a round |
| `.minPlayers` | all | Players in the match, bots included |
| `.team 0` \| `1` \| `2` | all | One side alone; 0: both |
| `.choice`, `.start` | all | Dials, as above |
| `.safe` | not the scan, not the drone | Metres around a base of the enemy that cannot be taken, where our page does not let it be used |
| `.duration` | scan, drone, recon, jam | Seconds that it runs |
| `.radius` | drone, artillery, strike, recon, jam | Metres |
| `.targets`, `.follow`, `.group` | drone, recon, jam (`.group`: all) | Whom it looks for or jams; along with a squad; one of a group at a time |
| `.share`, `.measure`, `.radar` | drone, recon | See *Drones* |
| `.effect`, `.burn`, `.top` | jam | See *The jammer* |
| `.shells` | artillery, strike | How many, of all guns together; a gun that is destroyed takes its share with it |
| `.delay` | artillery, strike | Seconds until the first one |
| `.projectile`, `.speed`, `.angle`, `.height`, `.rhythm` | strike | What falls, metres a second (150), degrees against the ground (75), from how high (400), seconds between two (0.4) |
| `.object <side 1> [<side 2>]`, `.count`, `.height`, `.life` | drop | What comes down, how many, from how high, seconds until it is taken away again |

A line that makes no sense changes nothing and is said in the log with its file, its line and what it should have been. An asset whose object or projectile does not exist, or that the network does not
carry, is left out, and the others stay. `openbf2.command.assets` in the console lists what there is, `openbf2.command.readAssets` reads the files again in a match of one's own.

## How it works

The server alone decides. A page sends the name of the asset, the place and the numbers of the notches; the server takes its own values, checks who asks, the installation, the distance, the time, the
charges and the enemy bases, and answers why not. Everything is counted for a side, not for a player, so another commander does not make it ready again. A player who joins is told the list once
(`kBookBlock`); what is left of each goes with the state of the command (`own` lines, `docs/bot-commander.md`).

`Game/Command/AssetBook` reads the lines and has the rules, without the engine (`Code/Tests/asset_book.cpp`); `AssetEngine` does it in the game; `CommandServer` asks both. The numbers of the original are
in `GameLogic` (30 and 5 s, 100 m, 11 and 16 s), `SupplyDropManager` and `CommanderToolsManager` (59.9 s) and `ArtilleryHandler` (2 s, and `minTimeBetweenActivation` of the guns).

What flies is in `Game/Command/Flights`: its craft, its mission, its zone, whom it goes along with and when it ends. `JamField.h` has the rules of a zone, without the engine (`Code/Tests/jam_field.cpp`).

## Bots

A commander who is a bot uses whatever his side has, those of a mod among them. A strike goes where the artillery would, never where the last one is still coming down, and in place of the guns when a squad asks while they
are not ready. A crate or a vehicle of the mod stands in for that of the game in the same way; a gun that is dropped goes to a squad that holds something against several. Of his drones he takes one that looks where
little is known of the place that a squad is about to attack, and one that jams maps where he knows enough. He covers one of ours whom a missile has just found, and now and then he lays false tracks far from the attack.
He is touched like a player: his drone and his scan do not see into a circle, decoys are enemies to him, his men get no lock.

## Not yet

- A client of the original game keeps its own countdowns on its screen, whatever the server counts.
- A jammer that is carried by a vehicle or by a soldier.
