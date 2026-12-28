# Navigation mesh

[CHOSEN, not recovered] The engine makes the bots' navigation mesh itself, from what really stops a soldier or a vehicle. The mesh
is made once, beforehand, and lies with its level ("Levels with a mesh of their own"); a game only reads it. All of it is off by
default: without the first line below nothing is read or made, no file is written, no thread is started, and the shipped meshes
serve as they always did.

```text
rem ai\AIDefault.ai: the whole mod
aiSettings.navigationSystem Advanced
aiSettings.squadSystem Advanced
aiSettings.botSystem Advanced
```

Soldiers, vehicles and boats go by it when `navigationSystem` and `botSystem` (docs/bot-brain.md) are both `Advanced` and the
brain leads them (`Arbiter.active`, `Arbiter.side`). Aircraft and the shipped bots still use the shipped meshes, and vehicles do
with `setNavmesh Drive 0`. Only the server loads the AI; a client knows nothing of all this, and a shipped client can join.

## Levels with a mesh of their own

A level has its mesh in its `server.zip`, as `AIPathFinding/Navmesh.bin`, with the meshes of the original game. The editor puts it beside the archives,
`Levels/<level>/AIPathFinding/Navmesh.bin`, until the level is packed; one there counts before one inside, for it has been made since. `AI/Navmesh.bin`, where it
was at first, beside the archives or in them, is still read. A level without one goes by the shipped mesh, and `Navmesh.log` says so. There are
three ways to make one, and all of them make the same, with the settings of that very level and its changes by hand:

- **The server**, for a whole mod, with the game closed: `tools/navmesh_cartes.cmd [<mod>] [<level> ...]`, which finds the game and runs
  `bf2_w64ded +modPath mods/<mod> +prepareNavmeshes all` in its folder, or names of levels with commas between them. The server starts
  itself once for each level, so that one that cannot be loaded, or crashes, stops nothing but itself; it listens to its own machine
  alone, on a port of its own, and ends when all is done.
- **The editor**: "Save the mesh" for the level that is open, "All levels of the mod" for the others.

No match makes one, and there is nothing about it in the menu: who plays cannot change what a maker of maps has done.

The editor starts that same server, so `bf2_w64ded.exe` has to lie beside it, or in a folder `server` beside or in
its own; one that is too old to know the option is passed over. Only one of the two can be at work at a time.

**In the level's archive.** The server puts the mesh it has made into `server.zip`, and with it one that it finds beside the archives, which takes no
time: `all` is enough for a mod whose meshes were made before. The archive is written anew beside the old one, every other entry with the bytes, the
time and the place it had (`IO/File/ArchivePut.h`, `Code/Tests/archive_put.cpp`), read back and compared, and takes the place of the old one only then. When that
fails, because a game has the level open for instance, the level keeps its archive and has the mesh beside it. No check of the original game looks at `server.zip`.

`all` leaves alone a level that has a mesh; one that is named gets another, in place of the one in the archive. One that lies beside the archives is kept there as
`Navmesh.bin.<date>.bak`. A mesh of another format counts as none. Every file is read back and opened the way the game does it before
it takes its place. What is told of each level: how long it took, how large the file is, and which flags and vehicles nobody gets to.
Levels without a co-operative game or without `AI/AI.ai` are left out, as those of another mod are. The server returns 0, or 1 when a
level failed. All of it is also in `NavmeshPreparation.log` in the folder of the game, with what `Navmesh.log` says of a level in a game. The logs of
the last game stay as they are.

```text
[2/7] Dalian_plant...
  Dalian_plant: written, 55.4 MB in 11 s; flags nobody gets to: 0, vehicles: 1
    vehicle ch_apc_wz551 or us_apc_lav25 at 732/144/-429: on a place apart of 15766 m2
```

**Settings of a level.** `setNavmesh` lines in its `AI/AI.ai` are for that level alone. The engine's own values come first, then
`ai/AIDefault.ai`, then the level's `AI/AI.ai`, then its `AI/Navmesh.ai`; the next level begins with the engine's again. The mesh
keeps the values that shape it, so changing one afterwards does nothing until the mesh is made again: the log says which differ.

```text
rem Levels/<level>/AI/AI.ai: this level has no boats and no light armour, and its tanks are wide
aiSettings.setNavmesh Layers soldier+jeep+tank
aiSettings.setNavmesh TankRadius 2.2
```

A vehicle whose body the level leaves out goes by the next wider one, and by the shipped mesh when there is none; a boat without its
body keeps to the shipped mesh. Soldiers always have theirs.

`setNavmesh Generate` and `Keep` are for the tools: they work in the editor and in the server that prepares levels (`+prepareNavmeshes`), and a match leaves them out and says so in `Navmesh.log`. A bench that plays levels without a mesh sets
`OPENBF2_MAKE_NAVMESH=1` in the environment of its server.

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
| Threads | `NavmeshJobs`, `NavmeshMemory` | all squares of a level on every core, below the thread that draws the loading screen; the squares of a game on one thread of its own |
| Store | `NavmeshStore` | one Detour mesh for each body, the rooms and zones above it, the ways between (ladders) |
| File | `NavmeshFile`, `NavmeshOwn` | what is kept on disk; what a level brings along |
| Changes | `NavmeshEdits` | the lines of a level's `AI/Navmesh.ai` |
| Level | `NavmeshModel` | settings, the scene, making it, changes by hand, what comes and goes, the report: the game's and the editor's |
| Game | `NavmeshSystem` | loading, the running layer, `Navmesh.log`, the view |
| Ways | `NavmeshWays` | the searches, on threads |
| Driving | `NavmeshDrive`, `NavmeshPilot` | how a vehicle gets along its way, and who sits at its wheel |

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

1. **The level**: ground, scenery, trees, ladders, and the changes by hand. Made once, kept with the level.
2. **The running layer**: flag poles, artillery, guns and everything else that was put down by `GamePlayObjects.con` and
   stays where it is, and the combat area. The squares they touch are made again at each loading. Outside the combat area
   the mesh stays, marked: no way leads there, but whoever is there finds back in. Areas for aircraft alone do not count.
3. **The running game**: once a second (`LookEvery`) the world is looked at. What has been destroyed, has come back or has been
   left standing has its squares made again on a thread of its own, and put in place between two frames: the first one 0.3 s
   later, then one every 20 ms, on the clock of the game and not when the thread happens to be done, so that a game played again
   stays the same. The zones are worked out again only when that parts something or joins it: a car parked in the open does
   neither. Each kind of thing has a setting of its own: `Flags`, `Guns`, `Destructibles`, `Things`, `Parked`, `Wrecks`.
4. **Moving frames**: each point of a way says what carries it (`WayPoint::frame`) and how it is reached
   (`WayPoint::crossing`: walk, jump, fall, ladder, swim, door, lift, board, rope, zipline, leap). Today the world is the only
   frame, and walk, fall, ladder, swim and leap are the only crossings there are; jump, where a line by hand says so; and rope
   and zipline, as long as one hangs there.

## Ways

A search goes over the rooms first, which says which squares the way goes through, then over the polygons of those squares.
Searches run on `SearchThreads` threads. Whoever asks is answered two frames later, never sooner: the same game played
again with the same seed stays the same game. `SearchesPerFrame` bounds what one frame hands out.

Costs: a metre crouched counts for two, one along a drop or on slippery ground for three, one swum for four; a ladder is
climbed at a quarter of his pace; a rope is quicker than a ladder of that height, a zipline counts for its length and 8 m.
Ways keep 25 cm wider round corners where there is room.

An end of a ladder that nobody gets onto four times running is left out for a minute, the next time for two, up to eight:
what stands in the way may be gone by then.

He swims only where no dry way leads to within 2 m of the place, or from the water he is in already; and to a boat, or to
whatever else floats where he wants to go. The shipped meshes led soldiers across water too.

Somebody who stands outside the combat area or on something that leads nowhere (a crate, a lorry) is led back first.

Who is refused a way and asks for the same again within two seconds, from where he stood, gets the same answer without a
search.

With `Drive 0`, and for whatever has no mesh of its size, **vehicles** go by the shipped search. One that finds no way has gone
through every cluster of the level, and the shipped plans ask again on the next frame: six tanks ordered to the other side of
the sea took a third of the AI's time on Dalian Plant. With `navigationSystem` and `botSystem Advanced` a refusal from one
cluster to another holds for three seconds, for every vehicle of that kind. `Legacy`, of either, searches as it always did.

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
- **Ropes and ziplines**: one that somebody hangs during the game is a way from its one end to the other until it is gone, up a
  rope and down a line, never the other way round, for the men of both sides who know of it. Nothing of it is kept with the
  level. Who hangs one, and who goes after whom: [bot-soldiers.md](bot-soldiers.md).
- **Corners**: `NavmeshStore::corners` gives the ends of walls round a point, with the side that is hidden: the brain weighs them
  as places to lean out from. Nothing of it is kept either.
- **Off the edge**: where no stairs and no ladder lead down from a place, a roof he came down on by parachute say, his way
  goes on over its edge (`NavmeshLeaps.cpp`). When the level is loaded the edges of all such places are looked at, which
  takes 0.1 to 0.2 s: a run of up to 3 m, over a wall of 0.9 m at most, then the fall itself, step by step, with nothing in
  the way of his body, and the parachute, which opens at 10 m/s, 3.4 m down, and wants 5.6 m of room across. Whatever is more
  than 0.1 m high on his way he jumps over, a kerb the mesh takes for a step as well: 0.21 m of concrete (friction 0.7)
  stopped two runners in three. Up to six edges are kept for each place, 10 m apart. Where the parachute has no room he falls
  10 m at most, and never where another edge hurts him less. A place under 30 m2 has edges only where they are 6.5 m high or
  more: off anything lower he steps where he likes, onto the ground or onto the roof it stands on. He walks to the edge,
  turns to where he will come down, runs and jumps, and jumps again when something holds him all the same; no tank and no
  bullet makes him turn back there. Nothing asks for his way while he is in the air: `BotNavigation::watchLeap` sees him down
  every frame, and he looks ahead all the while. The parachute is a vehicle of its own, which no bot steers: it goes on the
  way he looked when it opened. Once down he asks for his way again. An edge that two running did not get off is left out for
  a minute, then for two, like a ladder. `Navmesh.log` says all that:

  ```text
  soldier: 314 edges to jump off, from 167 places nothing else leads away from
  edges: 3 times somebody jumped off one, 0 times not
  ```
- **Legs** (docs/bot-brain.md, "What stands in the way"): where the mesh leads straight on, neither scenery nor slope is
  held against the way. With his feet off the ground at the head of some stairs he goes on towards his next corner.
- **Others**: he sees them in time and keeps to the side he has room on, both to their right when they meet face to face.
  A crowd on some stairs is not remembered as a trap.
- **Traps**: a ledge half way down a cliff, a roof with a handrail all around, a pool between rocks. Where no home (a flag,
  a spawn point, the place of an aircraft or a boat) lies on the same coast, no edge and no step down leads to one and no way has
  led to where he should go for the last 30 s, he starts again after 20 s, as the shipped `BotManager` has those start again who are
  stuck. Who swims is on the coast of that water, however far from the shore; outside the combat area nobody is trapped.
- **Spawn points in a trap**: some levels have them on roofs nothing leads down from, for who jumps with his parachute. Where
  the flag has another one from where the flags can be reached, such a point is nobody's home, and bots leave it to humans
  (`ShutSpawns`): a group of nothing else is not one they may choose (`BFGame::isEligibleSpawnpoint`), of a mixed one they get
  another point (`SpawnGroup::getSpawnPoint`). The points of a flag make up a group for each number `setGroup` gives them.
  Never shut are those a level keeps for bots (`setOnlyForAI`) and those where they come up in a vehicle or at a gun
  (`setEnterOnSpawn`, `setAIEnterOnSpawn`). `Navmesh.log` names the others ("on a place apart") and says how many there are;
  that is settled when the level is loaded, and anew when a ladder or an edge is left out for a while. An edge he can jump off opens
  one again, or a way down laid by hand.

### Vehicles

`BotNavigationRoad.cpp` is the glue between the shipped drive plans and the mesh.

- **Whose mesh**: a vehicle's collision is measured once for each template, wheels and all, as it stands: up to 2.4 m wide it goes
  by the jeep's mesh, up to 3.2 m by the armour's, else by the tank's; a ship by the boat's. Nothing is asked of the mod. Its
  length, its rear axle and its tightest bend come from the same place.
- **Said by the mod**: `aiTemplatePlugIn.navmesh Jeep|Armour|Tank|Boat` under the `Mobile` plug-in of a vehicle's `.ai` file puts it on that mesh whatever its
  width (`NavmeshSystem::bodyOf`). It is driven at its own size all the same. `Navmesh.log` says so, or that there is no such mesh.
- **The way there** is a search over its mesh like any other. A place that its mesh does not reach is approached as near as that
  goes; it waits there, and whoever is on board gets off.
- **The next 30 m**, and what it needs to stop on top of that, are driven out beforehand on a search thread (`NavmeshDriver`): a
  search over poses with the bends that vehicle can drive, forwards and backwards, round the others that stand there, with what is
  free on both sides as a price. So it swings out for a corner it could not take otherwise, and turns round in three moves where
  there is no room for one. Tracks turn on the spot. The answer is due 0.12 s later by the clock of the game, whichever thread
  finds it.
- **Keeping to it** (`DriveFollower`): speed goes by the bend ahead, by the room beside it, and by what its brakes can do; the
  lag of its steering is made up for. Off it by 0.7 m, he asks for another one from where he is.
- **Others** (`NavmeshPilot`): he slows down behind who goes the same way and goes round who stands. Where two would meet within
  three seconds the one with the higher player number waits. When he presses for 2.2 s in vain, what is in front of him is kept in
  mind for 12 s as a thing to go round.
- **Where he does not get through**: the mesh knows the width of a vehicle, not its length, and nothing of a wreck in a lane. A
  stretch that leads nowhere is looked for again after half a second at first, then less and less often, every 4 s at most: each of
  those searches goes through all it may, and costs what twenty others do. After 6 s of that he stays clear of the place in front of
  him for two minutes and asks for another way; when another driver stands there as well the one with the higher number does, the
  other after 14 s. With no other way he gives up after 26 s, or after a minute when somebody at the wheel is in front of him; and
  at the fifth such place one soon after the other with nobody there. With 60 m or less left he is there, and gets off; with more
  the vehicle counts as stuck, which the shipped code answers as ever: he gets out, and no bot takes it again before a player has.
  Sent somewhere else meanwhile he begins afresh, unless that leads through the same place. After a minute within the same 15 m he
  gives up whatever he has been told.
- **Beside the mesh**: up to 12 m beside it, or outside the combat area, he drives the shortest way back; out there any floor will do.
- **Facing infantry** (`Brain/DriverBody`): the shipped plan turns a driver towards every target of his gun, every few seconds, which
  is the going back and forth one sees. One who has orders drives on while his gunner shoots, and stops only for what can hurt
  him: another vehicle, for at least 3 s and no more than 12. Standing there, or where his orders end, he does not count as stuck,
  however long it takes. `HoldCourse 0` gives the shipped plan back.

#### Changing the engines, or the driving

- **The engines.** All that this code knows of them is one table, `DriveFeel` in `NavmeshDrive.h`, with a row for wheels and one for
  tracks. Change how an engine, a brake or a steering answers, and these figures have to be measured again: on flat ground, one
  control at a time, speed and heading written down every tenth of a second.

  | Field | Measured as |
  |---|---|
  | `bends`, `holds` | speed squared over the radius of the bend: what is comfortable, and where it begins to slide |
  | `stops`, `brakes` | speed lost each second with the throttle the other way: gently, and fully |
  | `shifts` | seconds from rolling forwards at walking pace to rolling backwards |
  | `pivots` | radians a second on the spot, tracks |
  | `steers`, `lags` | seconds the wheels take from the middle to one side, and until the vehicle turns as they stand |
  | `rolls`, `idles`, `gains` | the throttle that holds a speed, the most that takes, and what is added to get faster |
  | `runs`, `reverses` | the least throttle that turns tracks, and that engages the reverse gear |
  | `creeps`, `presses` | the speed under which brakes hold it only without throttle; seconds it may take to get under way |

  The vehicles the checks drive with have the same figures in `kMachines` (`Code/Tests/navmesh_checks.cpp`): with new ones there,
  they say at once which course takes longer or touches something.
- **The driving.** The mesh of each size, the ways over it and the stretches (`NavmeshBuilder`, `NavmeshWays`, `NavmeshDriver`) know of
  nothing else. `DriveFollower` (which throttle and which steering keep a vehicle on a stretch), `NavmeshPilot` (when to look for
  one, who waits for whom) and `DriverBody` (what to do about a target) can each be replaced alone. `BotNavigationRoad.cpp` is the one
  place where they meet the engine: it says where the vehicle is and presses what they answer. With `Drive 0` nothing of it runs.

## Changes by hand

A level can correct its mesh in `AI/Navmesh.ai`, beside its `AI.ai`. The lines are run at each loading, before anything is made; the
editor writes them (docs/editor-console.md, "Navigation mesh"), and they can be typed as well.

| Line | |
|---|---|
| `aiSettings.closeNavmesh <x/y/z> <radius> [<bodies>]` | nobody goes there |
| `aiSettings.openNavmesh <x/y/z> <radius> [<bodies>]` | they may: on what is too steep, and under what a line before has closed |
| `aiSettings.avoidNavmesh <x/y/z> <radius> [<2\|4\|8>] [<bodies>]` | a metre there counts for that many |
| `aiSettings.layNavmesh <x/y/z> <x/y/z> [<width>] [<bodies>]` | a floor from here to there, 2 m wide, 0.6 at least, no steeper than 45 degrees. Where a little of the ground sticks out of it that is as good. It is on the mesh alone: nobody stands on it where the game has nothing to stand on |
| `aiSettings.joinNavmesh <x/y/z> <x/y/z> [<walk\|jump\|fall>] [<0\|1>] [<bodies>]` | a way between two places, both ways with 1, up to 16 m long: Detour joins a square to the eight around it alone. For soldiers when nothing is said. A jump or a fall one way round, down more than 6.5 m, is a leap with the parachute |
| `aiSettings.ignoreNavmesh <template> [<bodies>]` | no object of that template stops them. What is left out for one kind of vehicle is for all three |

`<bodies>` is `soldier`, `jeep`, `armour`, `tank`, `boat`, `vehicles` (the three on land), `all`, or several as in `jeep+armour`.
Centimetres count, less does not; 20000 lines at most.
A line that is wrong is left out, and `Navmesh.log` says which and why; it also names each way added that leads nowhere.
Where two dabs overlap the later one counts. What is closed, opened or laid for one kind of vehicle changes nothing for the others.
The file `Keep 1` leaves on disk is made without them: at each loading the squares they touch are made again, as those of the running layer
are, so a line can come and go without the level being made anew.

**A level's own mesh.** `Navmesh.bin` holds a finished mesh, the changes by hand that are in it, the settings that shape it,
and what the level looked like. When a level has one the game makes no other. It looks which lines of `AI/Navmesh.ai` are not in it
yet, and what has been moved, added or taken away since, and makes the squares of the former again, in memory; those of the latter
with `Generate 1` alone. Loading a level never writes to either file, whatever it finds: only the three ways above and
`aiSettings.prepareNavmeshes` do. `Navmesh.log` says which mesh serves:

```text
the level's own mesh, AI/Navmesh.bin: 41.2 MB, 3 changes by hand in it
2 objects and pieces of ground are not what they were when it was saved: it stays what it is (setNavmesh Generate 0)
```

What counts as changed: an object that has moved by 5 cm, is new, is gone or has another collision mesh; ground that is 3 cm higher
or lower, holds better or worse, or has another water level over it.

That file comes from whoever made the level. Every square of it is checked before anything goes over it, it has to lie on the
ground there is, and one that is wrong in any way is left out, which the log says as well: the level is then one without. A square may have 8192 polygons at most and 32768 of each of their parts, over twenty times what the fullest
squares of real levels have, and joining them all may take no more than 300 million looks from one edge to another, a hundred times
what those levels take: no file can hold up a loading.

**What is made all the same.** With `Generate 0`, as the engine has it, squares are still made again, in memory, where the combat
area of the running layer ends, for the lines of `AI/Navmesh.ai` that are not in that mesh yet, and for what comes and goes;
`Follow 0` ends the last of these. That is a few hundred squares, in a fraction of a second.

## Commands

All of them are `aiSettings` commands for the `.ai` files of a mod, or for the console.

| Command | |
|---|---|
| `navigationSystem Legacy\|Advanced` | `Legacy` is the default. Said in the middle of a level, `Advanced` begins with the next one |
| `setNavmesh <name> <value>` | one of the settings below, for the mod or for one level |
| `prepareNavmeshes [<level> ...]` | a running server loads each level of its rotation that has no mesh of its own, or those named whatever they have, gives it one, then starts the first level. In an `.ai` file of the mod it does so once, after the first level. For a whole mod `+prepareNavmeshes` is the better way: it goes by no rotation, and nothing stops it halfway |
| `showNavmesh <metres> [<body>]` | draws the mesh around the player of this machine, 0 to stop: `soldier`, `jeep`, `armour`, `tank`, `boat`. Listen server or single player |
| `closeNavmesh`, `openNavmesh` ... | "Changes by hand" above |

| Setting | Default | |
|---|---|---|
| `Layers` | all | the bodies the level has a mesh for: `soldier`, `jeep`, `armour`, `tank`, `boat`, `vehicles`, `all`, or several as in `jeep+tank` |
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
| `Generate` | 0 | 1: a mesh is made while the game loads a level that has none, and around what has changed in one that has |
| `Drive` | 1 | 0: vehicles and boats keep to the shipped mesh and its driver |
| `HoldCourse` | 1 | 0: a driver turns to every target of his gun, as shipped |
| `Leaps` | 1 | 0: nobody jumps off the edge of a place nothing else leads away from |
| `ShutSpawns` | 1 | 0: bots also come up where nothing leads away from, no edge either, as shipped |
| `Threads` | 0 | to make it; 0: as many as the processor runs |
| `SearchThreads`, `SearchesPerFrame` | 2, 16 | 0 threads: the game searches itself |
| `Keep` | 0 | 1: keeps what `Generate 1` makes on disk ("The file") |
| `Follow` | 1 | goes round what the layer adds and what changes: 0 switches off all six below, also in the middle of a game |
| `Flags` | 2 | flag poles. For each of these, 0: as if it were not there, 1: as it stood when the game began, 2: kept in step |
| `Guns` | 2 | artillery, radar, anti-aircraft and machine guns that stay where they are |
| `Destructibles` | 2 | what can be destroyed and repaired: bridges, barrels, fences |
| `Things` | 2 | whatever else the running layer puts there |
| `Parked` | 2 | vehicles with nobody at the wheel, 0 or 2 |
| `Wrecks` | 2 | 0 or 2 |
| `StillFor` | 6 | seconds a vehicle or a wreck keeps its place before it counts |
| `LookEvery` | 1 | seconds between two looks at what stands there |
| `Log` | 1 | `Navmesh.log`: 0 nothing, 1 each loading and a summary, 2 every change |
| `Dump` | 0 | also writes the scene and the running mesh, for a look at them outside the game |
| `Folder` | | of the files, in place of the mod's cache |

## The file

With `Keep 1`, `@HOME@/mods/<mod>/cache/navmesh/<level>_<key>.navmesh`, 18 to 69 MB. The key is made from the scene, the
settings and the version of the format (`kNavmeshVersion`: to be raised whenever the builder makes something else out of the
same scene). A file that is cut short, damaged or of another version is made again. Where nothing can be written the mesh
is made at each loading.

A square that could not be made is tried once more when all the others are done, one after the other. If one is still missing
the mesh serves that game, and is not kept; with one in twenty missing the level goes on with the shipped one. A square that
finds no memory left fails by itself, which a 32-bit server may come to see. `Navmesh.log` says all that.

What the running layer puts down comes in the first seconds of a game. The log counts it when the level is loaded, and once more
when all of it is there:

```text
put there by the running layer: 4 flags, 0 weapons, 0 destructibles, 12 vehicles, 0 wrecks, 3 other things
put there by the running layer, now that all of it is there: 4 flags, 17 weapons, 39 destructibles, 12 vehicles, 0 wrecks, 3 other things
```

Every 30 seconds it says what drivers have asked for. Many stretches that lead nowhere, time after time, are a vehicle in front of a
place its mesh takes it through and its length does not:

```text
stretches driven by the tanks: 61 looked for, 2 of them lead nowhere; 1.42 ms each, 18.30 at worst
```

## Not done yet

- Jumps, falls off ledges where another way leads down as well, edges over water (a quay, a rig), lifts and doors as parts of a
  way; ladders that begin above his head (the tank lorries of Road Rage).
- What the danger of a place adds to its cost.
- Meshes carried by something that moves.
- Getting a vehicle out that stands across a lane hardly wider than itself: to the mesh a steep bank is as good as a wall, and it
  finds no move that does not stick deeper into it. It is left after some twenty seconds (seven times in 102 games of ten minutes).
- A vehicle that stands in the only lane wide enough for another size cuts the mesh of that size in two. Navmesh.log says "no way to",
  the shipped driver has the wheel for 20 s and pushes through or not; if not, the vehicle is left (twice in those games).
  `Parked 0` keeps vehicles that stand somewhere out of the mesh.

DetourTileCache is not used: a square is made again from the scene in a few milliseconds.

## Tests

`Code/Tests/navmesh_checks.cmd [x64]` builds the files above without the engine and checks them on small scenes: slopes and
grip, doors, kerbs, sills, banks, drops, floors above each other, postures, the combat area, what comes and goes, ladders,
edges to jump off, water, the file, the level's own file and its lines, squares somebody has tampered with, the ways, the threads and their memory,
and that two makings of a scene give the same bytes. It also drives: vehicles with the engine's throttle, brakes and lag of the steering through streets, gates,
turns and each other, at several sizes.
