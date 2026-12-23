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

## All lines

| Line | For | Meaning |
|---|---|---|
| `commandAsset.edit <name>` | | What follows is about this one: `scan`, `drone`, `artillery`, `crate`, `vehicle`, or one of the mod |
| `commandAsset.create <name> <kind>` | | A new one, `strike` or `drop`; up to 24 with the five |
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
| `.duration` | scan, drone | Seconds that it runs |
| `.radius` | drone, artillery, strike | Metres |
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

## Not yet

- Bots use the five as before; they do not choose notches and do not touch the assets of a mod.
- A client of the original game keeps its own countdowns on its screen, whatever the server counts.
- The circle and the time of a drone belong to the original way of showing enemies; a dial for its radius does not reach the clients.
