# Navigation mesh

[CHOSEN, not recovered] The engine makes the bots' navigation mesh itself, when a level is loaded for the first time, from
what really stops a soldier or a vehicle. It is off by default: without the first line below nothing is made, no file is
written, no thread is started, and the shipped meshes serve as they always did.

```text
rem ai\AIDefault.ai
aiSettings.navigationSystem Advanced
aiSettings.squadSystem Advanced
aiSettings.botSystem Advanced
```

Soldiers go by it when `navigationSystem` and `botSystem` (docs/bot-brain.md) are both `Advanced` and the brain leads them
(`Arbiter.active`, `Arbiter.side`). Vehicles and the shipped bots still use the shipped meshes. Only the server loads the AI; a
client knows nothing of all this, and a shipped client can join.

## Why

The shipped meshes were made by hand from collision meshes drawn for the purpose (type 3), one for soldiers and one for
every vehicle, in hours per level. What was not drawn is not on them: flag poles, guns and other things a layer adds, the
carriers of the shipped levels, most ladders, the combat area. A jeep and a tank share one mesh.

## How it is made

| Step | File (`Code/BF2`) | |
|---|---|---|
| Survey | `AI/AIInterface/BFKnowledge/BFNavmeshWorld` | the executable reads its own world and hands plain data to the AI library |
| Scene | `AI/AIDLL/AI/Navmesh/NavmeshScene` | the copy the threads work on |
| Squares | `NavmeshBuilder` | one square from the scene to the bytes of Detour, with Recast |
| Threads | `NavmeshJobs`, `NavmeshMemory` | all squares of a level on every core; the squares of a game on one thread of its own |
| Store | `NavmeshStore` | one Detour mesh for each body, the rooms and zones above it, the ways between (ladders) |
| File | `NavmeshFile` | what is kept on disk |
| Level | `NavmeshSystem` | settings, loading, the running layer, what changes, the report |
| Ways | `NavmeshWays` | the searches, on threads |

**What counts.** The collision rules of the engine: a soldier meets lod 2 of an object, or lod 1 without one, a vehicle
lod 1; never lod 0 and never lod 3. The shape is geometry 0, else geometry 1. A face stops what comes from its front side
alone. Trees and their trunks count like any object. Water that a level lays as objects (material `Water_deep`) is baked
into the water of the ground first, as the engine does a moment later.

**Where one can walk.** A soldier keeps his footing while `friction * up^5 / sqrt(1 - up^2)` is at least what it is at a
slope of `SoldierSlope` on friction 1; half of the friction is his soles'. Material 7001 holds nobody. What holds nobody but
is lower than a step is crossed all the same when a floor begins again within `SillWidth`: the doors of ships have such
sills. From the nearest floor to the next one that is one step in all, not one up to the sill and one more from there: a
pipe, a rock or a bank half a metre high is no stair. A kerb of 25 cm is within his step, one of 26 cm holds him for good:
heights are rounded so that nothing above `SoldierStep` ever counts as within it. What lifts him over an edge is the grip of
his soles on it, and bare steel and ice (friction 0) give none: there he gets up 10 cm, not a step.

**Water.** Up to `WadeDepth` he wades. Deeper water is swum: it is on the mesh, a metre under its surface where his feet are,
marked, and nobody is given a place to stand in it.

**Slopes the makers of a level set.** `aiPathfinding.map.maxSlope` of its `AI.ai`, in degrees, once for the map `Infantry` and
once for `Vehicle`, is what the shipped generator went by. The one of `Vehicle` is taken over where it is less than
`VehicleSlope`: nothing better is known of what a vehicle climbs. The one of `Infantry` is not. A soldier's slopes follow from
the grip of what is under him, 36 degrees on earth, 39 on a ground of friction 1, 53 on stairs; the 43 degrees some levels ask
for were there for the sake of stairs of 42, and would open banks he slides back on.

**Posture.** Each polygon says how much room there is above it: upright, crouched, prone.

**Drops.** Half a metre beside a drop is marked as well: the edge of a roof, a bank nobody stands on, whatever goes down by
0.9 m a metre further on, with neither a wall nor a rail before it; and ground that goes down by 0.65 m for each metre and
does so for two, a bank just too steep for him, on which he would slide to its foot. Who runs there slides off at the first
turn. Bare steel that slopes by more than 14 degrees is marked too, as the foot of a heap of sandbags is: it holds him and
carries him aside. Ways, short cuts and places to stand keep off all that where there is room beside it; a board with a drop
on both sides is gone over all the same.

**Bodies.** Soldier, jeep, armour, tank and boat each have a mesh of their own, cut to their width and height. The soldier
has cells of 12.5 cm, the others of 30 cm. 25 cm would close doors, 15 cm closes the head of some ladders.

**The main zone.** Rooms are the polygons of a square that touch each other, zones what is joined both ways. The zone most
flags touch is the level's own; the report names every flag, spawn point and vehicle that is not joined to it, and what
may be the reason. Zones that water joins share a coast: the report says where they swim.

### The four layers

1. **The level**: ground, scenery, trees, ladders. Made once, kept on disk.
2. **The running layer**: flag poles, artillery, guns and everything else that was put down by `GamePlayObjects.con` and
   stays where it is, and the combat area. The squares they touch are made again at each loading. Outside the combat area
   the mesh stays, marked: no way leads there, but whoever is there finds back in. Areas for aircraft alone do not count.
3. **The running game**: once a second the world is looked at. What has been destroyed, has come back or has been left
   standing has its squares made again on a thread of its own, and put in place between two frames: the first one 0.3 s later,
   then one every 20 ms, on the clock of the game and not when the thread happens to be done, so that a game played again stays
   the same. The zones are worked out again only when that parts something or joins it: a car parked in the open does neither.
4. **Moving frames**: each point of a way says what carries it (`WayPoint::frame`) and how it is reached
   (`WayPoint::crossing`: walk, jump, fall, ladder, swim, door, lift, board, rope, zipline). Today the world is the only
   frame, and walk, fall, ladder and swim are the only crossings there are.

## Ways

A search goes over the rooms first, which says which squares the way goes through, then over the polygons of those squares.
Searches run on `SearchThreads` threads. Whoever asks is answered two frames later, never sooner: the same game played
again with the same seed stays the same game. `SearchesPerFrame` bounds what one frame hands out.

Costs: a metre crouched counts for two, one along a drop or on slippery ground for three, one swum for four; a ladder is
climbed at a quarter of his pace. Ways keep 25 cm wider round corners where there is room.

An end of a ladder that nobody gets onto four times running is left out for a minute, the next time for two, up to eight:
what stands in the way may be gone by then.

He swims only where no dry way leads to within 2 m of the place, or from the water he is in already; and to a boat, or to
whatever else floats where he wants to go. The shipped meshes led soldiers across water too.

Somebody who stands outside the combat area or on something that leads nowhere (a crate, a lorry) is led back first.

Who is refused a way and asks for the same again within two seconds, from where he stood, gets the same answer without a
search.

**Vehicles** still go by the shipped search. One that finds no way has gone through every cluster of the level, and the shipped
plans ask again on the next frame: six tanks ordered to the other side of the sea took a third of the AI's time on Dalian
Plant. With `navigationSystem` and `botSystem Advanced` a refusal from one cluster to another holds for three seconds, for every
vehicle of that kind. `Legacy`, of either, searches as it always did.

### Soldiers

`BotNavigationMesh.cpp` fills the same points as the shipped search, so whoever reads a bot's way sees no difference.
`MeshNavigator` is the brain's `INavigator` over it: the squad's route, cover, straight lines, places to stand.

- **His way**: up to 60 m he goes straight if the mesh is open between. Every 0.3 s he looks whether he still sees the next
  corner, cuts those he need not go round, and asks again when he has been off his way for 0.6 s, or when the mesh has
  changed on the next 80 m. Who steps back from a target measures the room behind him on the mesh as well.
- **Ladders**: the two ends of one are floors of the mesh where the engine lets go of him; at the top that is the first thing
  under him there, so that a ladder onto a post or a valve leads nowhere. He walks to the side one gets on from, looks along
  it, up or 35 degrees down, and walks into it; who stops to shoot at somebody does so in front of it. After 8 s there, behind
  others or with his eyes on something else, he takes another place. On it he is steered until the engine lets him off. Who
  brushed against a ladder gets off again. One whose foot is in the water leads out of it, and into it. Those a level has put
  down by themselves count like those of its buildings, those it has switched off (`Object.disableChildren`) do not.
- **Legs** (docs/bot-brain.md, "What stands in the way"): where the mesh leads straight on, neither scenery nor slope is
  held against the way. With his feet off the ground at the head of some stairs he goes on towards his next corner.
- **Others**: he sees them in time and keeps to the side he has room on, both to their right when they meet face to face.
  A crowd on some stairs is not remembered as a trap.
- **Traps**: a ledge half way down a cliff, a roof he came down on by parachute, a pool between rocks. Where neither a flag
  nor a spawn point lies on the same coast, no step down leads to one of theirs and no way has led to where he should go for
  the last 30 s, he starts again after 20 s, as the shipped `BotManager` has those start again who are stuck. Who swims is on
  the coast of that water, however far from the shore; outside the combat area nobody is trapped.

## Commands

All of them are `aiSettings` commands for the `.ai` files of a mod, or for the console.

| Command | |
|---|---|
| `navigationSystem Legacy\|Advanced` | `Legacy` is the default. Said in the middle of a level, `Advanced` begins with the next one |
| `setNavmesh <name> <value>` | one of the settings below |
| `prepareNavmeshes` | the server loads each level of its rotation that it has not loaded yet, which leaves their meshes on disk, then starts the first one. In an `.ai` file of the mod it does so once, after the first level |
| `showNavmesh <metres> [<body>]` | draws the mesh around the player of this machine, 0 to stop: `soldier`, `jeep`, `armour`, `tank`, `boat`. Listen server or single player |
| `closeNavmesh <x/y/z> <radius>` | closes a place |
| `joinNavmesh <x/y/z> <x/y/z> [<walk\|jump\|fall>] [<0\|1>]` | lays a way between two places, both ways with 1, up to 16 m long: Detour joins a square to the eight around it alone |

The last two belong in the level's own file, `AI/Navmesh.ai`, which is run at each loading when there is one. `Navmesh.log`
names each way added that leads nowhere, and why.

| Setting | Default | |
|---|---|---|
| `SoldierCell`, `SoldierCellHeight` | 0.125, 0.025 | metres |
| `SoldierRadius` | 0.25 | |
| `SoldierStanding`, `SoldierCrouched`, `SoldierLying` | 1.7, 1.4, 0.8 | the headroom he needs |
| `SoldierStep`, `SoldierSlope` | 0.25, 0.8 | a kerb in metres, rise over run |
| `WadeDepth`, `SillWidth` | 1.0, 1.2 | |
| `VehicleCell`, `VehicleCellHeight` | 0.3, 0.1 | |
| `VehicleStep`, `VehicleSlope`, `VehicleDepth` | 0.5, 1.0, 1.0 | the slope of the level, when that is less |
| `JeepRadius`, `JeepHeight` | 1.2, 2.4 | half its width, its height |
| `ArmourRadius`, `ArmourHeight` | 1.6, 2.6 | |
| `TankRadius`, `TankHeight` | 2.0, 3.0 | |
| `BoatRadius`, `BoatHeight`, `BoatDepth` | 1.5, 2.5, 1.0 | |
| `Threads` | 0 | to make it; 0: as many as the processor runs |
| `SearchThreads`, `SearchesPerFrame` | 2, 16 | 0 threads: the game searches itself |
| `Keep` | 1 | keeps the mesh of a level on disk |
| `Follow` | 1 | goes round what the layer adds and what changes |
| `Log` | 1 | `Navmesh.log`: 0 nothing, 1 each loading and a summary, 2 every change |
| `Dump` | 0 | also writes the scene and the running mesh, for a look at them outside the game |
| `Folder` | | of the files, in place of the mod's cache |

## The file

`@HOME@/mods/<mod>/cache/navmesh/<level>_<key>.navmesh`, 18 to 69 MB. The key is made from the scene, the
settings and the version of the format (`kNavmeshVersion`: to be raised whenever the builder makes something else out of the
same scene). A file that is cut short, damaged or of another version is made again. Where nothing can be written the mesh
is made at each loading.

A square that could not be made is tried once more when all the others are done, one after the other. If one is still missing
the mesh serves that game, and is not kept; with one in twenty missing the level goes on with the shipped one. A square that
finds no memory left fails by itself, which a 32-bit server may come to see. `Navmesh.log` says all that.

## Not done yet

- Vehicles do not use their meshes; their class is not read from their collision yet.
- Jumps, falls off ledges (off a quay into the water too), lifts and doors as parts of a way; ladders that begin above his
  head (the tank lorries of Road Rage).
- What the danger of a place adds to its cost.
- Meshes carried by something that moves.
- Ropes and ziplines: they have their place in the format, nobody goes there.

DetourTileCache is not used: a square is made again from the scene in a few milliseconds.

## Tests

`Code/Tests/navmesh_checks.cmd [x64]` builds the files above without the engine and checks them on small scenes: slopes and
grip, doors, kerbs, sills, banks, drops, floors above each other, postures, the combat area, what comes and goes, ladders,
water, the file, the ways, the threads and their memory, and that two makings of a scene give the same bytes.
