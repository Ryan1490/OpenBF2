# Bot brain

[CHOSEN, not recovered] A second decision system for the bots, next to the shipped one. It is off by
default: without the lines below a mod behaves as it always did.

```text
rem ai\AIDefault.ai
aiSettings.squadSystem Advanced
aiSettings.botSystem Advanced
rem optional: Debutant, Normal, Veteran, Elite, Impitoyable; a team number limits it to that team
aiSettings.botDifficulty Veteran
aiSettings.botDifficulty Impitoyable 2
```

`aiSettings.commanderSystem Legacy|Advanced` adds the commander of a side and the orders of a player:
[bot-commander.md](bot-commander.md).

## Why

The shipped bot lets 29 behaviours compete on urgencies, each with its own modifiers. Nothing in that
competition knows that a soldier is under fire in the open, so he walks on, upright. The brain keeps the body
(senses, path finding, steering, aiming, weapon handling) and replaces who decides.

## Layers

| Layer | Files (`Code/BF2/AI/AIDLL/AI/Brain`) | Job |
|---|---|---|
| Commander | `CommanderBrain`, `CommandRules.h`, `WorkBrain` | who goes where and why, the assets, orders of players ([bot-commander.md](bot-commander.md)) |
| Squad | `SquadBrain` | turns the strategic order into tasks: travel, bounds, capture, hold |
| Objectives | `Objectives` | what there is to do, whatever the mode |
| Crews | `CrewBrain`, `CrewRules.h` | who rides in what on the ground, whom the driver waits for, where it stops |
| Soldier | `SoldierBrain` | an arbiter with levels: survive > task > opportunity > rest |
| Body | `BrainBody` | the statements that walk, look and hold the gun as the soldier layer says |
| Shared | `BrainWorld`, `CoverMap` | contacts told by voice, danger of fire, places that hide from known threats |
| Way | `Detour`, `WaySearch.h` | round what really stands there, over it, or back out of it |
| Mesh | `MeshNavigator` | routes, places and straight lines over the engine's own mesh, when there is one ([navmesh.md](navmesh.md)) |
| Rules | `BrainRules.h`, `BrainContracts.h` | pure functions and the contracts; tested by `Code/Tests/bot_brain_rules.cpp` |
| Settings | `BrainSettings` | `aiSettings.setBrain`, difficulty, personalities, logs |
| Measures | `BrainObserver` | `BotStats.log`, the same figures under either system |

### What the round is about

A squad reads a list of objectives (`Objective` in `BrainContracts.h`): what to do there, where, for which side, whether it
is locked, open, armed or over, in which sector. No layer of the brain asks which mode is played. `Objectives.cpp` is the
one place that fills the list. Today that is every flag of conquest, for both sides; a mode without a word of its own gets
the same. The commander reads roles, sectors and `Stake` (tickets and time left); `ObjectiveDestroy` is there for modes that need it.

The arbiter takes the highest level that has an option worth doing, then the best score in that level; what runs
already gets a bonus (`Arbiter.inertia`). Where a shipped behaviour does the job (firing, healing, boarding), the
choice names it and it builds its own plan. Everything else is one plan of the brain that runs as long as the
brain has the bot.

A soldier in a vehicle is left to the shipped system, but for who sits where and where it goes: see *Crews*.

### Legs, eyes and hands

- **Legs**: `WalkAsTold` is the shipped walk along the mesh, but it asks `walksTo(bot)` every frame and never ends,
  so a new decision does not stop him. The shipped fire plans get the same statement: he shoots on the way to his
  place (`Fight.walking`), or stops for a few shots (`Fight.stop`, `Fight.burst`).
- **What the mod says of a weapon** (over the engine's own mesh): `weaponTemplate.setFiringPose` `Crouching` makes him kneel from half as far and lie down later, `Lying` both
  sooner; `Standing` says nothing, being the default. `weaponTemplate.optimalRangePercentage` is how far from an enemy he likes to be: on his way he stops for a few shots only within 1.2 times
  that, and of two places to hold or to shoot from the better one is at that distance.
- **Eyes**: without a plan that aims, `SensingAgent` asks `gaze(bot)`. The shipped input merger splits the walk into
  forward and sideways by where the body faces, so a bot that looks at a threat beside him walks like a crab. The
  gaze stays within `Eyes.aside` degrees of the way.
- **Running**: `drives(bot)` says when (`Pace.*`), never while he shoots, and puts the shipped sprint focus on the
  end of his way; the shipped one is the next corner of the path, 4 m before which he stops running. From
  `Pace.turns` metres before a turn of more than 45 degrees he does not run: he would go round the point and round it.
  Nor on a way round something, unless its next corner is 1 m further off than that.
- **Path**: the shipped path is searched two clusters of the mesh at a time, each time to the middle of a portal that
  may lie off the way, so it has hairpins. One search spans `Pace.span` clusters for the brain's bots, and
  `BotNavigation::cutCorners` drops the points he can reach past in a straight walk, up to `Pace.corners` metres
  ahead. The trace is flat: the polygon it ends in has to be on the point's floor, or one below counts as reached. While
  the path is searched he sets out straight towards his goal if that is free, else goes on as he went.
- **Start of the path**: the polygon the engine keeps for the soldier (`getLastValidInfantryPos`), not one looked up
  by his position: under a roof or a bridge the lookup may answer with another floor, and then there is no way.
- **Thinking**: `BotMain::decisionMaking` takes the bots in turns, about once a second each with 32 of them.
  `BotMain::brainThinks` runs every frame and the brain decides every `Arbiter.interval` seconds.

### Crews

Only over the engine's own mesh ([navmesh.md](navmesh.md)) and with both layers on; `Crew.active 0` turns it off. Aircraft, boats and mounted guns
are picked as shipped, and so is everything with a human aboard or for a squad that a human leads.

- **A ride belongs to a vehicle.** `CrewBrain.cpp` looks at all of them every 0.4 s. A free vehicle goes to the man it serves best (`worth`); the seats are
  promised by name, guns first, to his squad and to whoever goes the same way (`refusal` says why not, and the same words are in `Squad.log`). Each has to get there in
  time by the way he really walks: the straight line leads through walls.
- **Stages** (`advance` in `CrewRules.h`, tested): *gather* until the driver is in, *load* while somebody with a seat is under way, *roll*, *unload*, and *post* for what
  has a gun at the wheel: it lets its passengers off, whoever sits at a firing port too, a gun that turns through less than 115 degrees (`keepsSeat`), goes on to cover the place, and makes the round of our flags when there is
  nothing to take.
- **Where it stops** is settled before it starts (`stopAlong`, `parks`): `Crew.dismount` metres before a flag to take, beside the way, where it is `Crew.room` metres wide from
  wall to wall there and seven metres before and after; else wherever a tank still gets past. The goal is the nearest place the vehicle's mesh reaches: a flag may be on
  a wall. An enemy in sight near the way stops what has no armour in front of him.
- **When armour has taken much** (`fallsBack`): below `Crew.mends` (0.35) of its health it goes back to where the fewest of the enemies whom its crew knows see it, at most 125 metres away, stands there until it has 35 points
  more, for a minute at most, and goes on. Whoever sits in it with a wrench and does not drive gets off and mends it, and so does anybody else with one within 40 metres (`WorkBrain.cpp`); what heals by itself does so there.
  Nobody gets out of armour that drives and does not burn above `Crew.stays` (0.08), whatever the line of the mod says (`aiTemplatePlugIn.bailOutHealth`); once it burns (`armor.criticalDamage`), is stuck or lies on its side,
  that line counts. 0 for either: as before.
- **What stands is not stuck.** The shipped test (`BotNavigation::checkProgress`, twenty seconds without four metres) counted a tank that stood still to shoot, since its plan of fire turns the hull a little all the time. Its crew
  got out of it whole, and `setIsAllowedByBots(false)` kept every bot off it for the rest of the round. Now only somebody whose pilot presses a key (`Road::pressed`) can be stuck, and that mark ends after 90 seconds (`caughtWith`).
- **What is caught works itself free** (`worksFree`, `freeKeys` in `CrewRules.h`, tested): back the way it came for five seconds, then back to either side, then to and fro, four times at most; after each it goes back along its
  trail and looks for its way from there. Armour with an enemy within 150 metres stays as a gun for a minute more. Only then does the crew get out. So does what has slid off the ground of its mesh.
- **What it cannot hit** (`aimsInVain`): eight seconds before somebody in sight without a shot, because he is at its feet or below the edge of its mound. On its way it drives on, at its post it shoots from another place 30 to 45
  metres away that has a clear line to him (`shifts`). At its post ten seconds with a target that something hides from it are enough for that: measured on Dalian, a quarter of the time that armour stood it aimed at
  somebody behind a wall and waited.
- **Orders that come late**: the plan of fire asked once, when it was made, whether its driver had been sent somewhere, and a plan lasts as long as its target lives. Whoever got his orders a second later stood for forty.
  Now whoever drives a ride has a plan that asks again (`leadsWheels`).
- **An order for one man alone** goes before that of his squad for what he drives, too: armour that covered those who had got off it went on to them, whatever its driver had been told. A passenger who has been told to
  be somewhere else gets off.
- **Boats**: whoever swims within 60 metres of a boat of his side that has room and is slow swims to it and gets in (`boatFor`), whether a player steers it, a bot, or nobody; before he looks for the shore.
  He looks once a second for as long as he swims, on his way to another place too (`toBoat`): with a place to go to he used to swim past.
  A seat that he was promised in a boat far away he gives back for it (`takesNearer`), and nobody gives him another as long as he swims to this one.
  Whom a boat has just put off does not get back in there (`justLanded`: a minute, 45 metres); anywhere else he does.
  A boat is what `water::isBoat` says, as in [retail-fixes.md](retail-fixes.md): many mods leave `ITNaval` out, since the shipped bots never go to such a vehicle by themselves.
- **Who stays at the gun**: what has no gun at the wheel but one elsewhere stops where that gun has the flag in sight (`viewsGoal`), if there is such a place. Whoever sits
  at it covers the others (`guardOf`, `cover`); alone in it, with others of his side there already, the driver moves over to the gun. The ride keeps the goal of those it
  brought. When that is done it calls them back from up to 90 m (`isCalled`, `comeBack`): one of them takes the wheel and the gunner stays where he is; after `Crew.wait`
  seconds, or when nobody can come, he drives on by himself. He gets off once he has covered nobody for 15 s.
- **Getting in and off** go through the shipped `BBChange`, which asks `seatFor` first and then does as told at a fixed urgency: the mod's modifiers (`Change 0.01`) keep a
  bot in his seat whatever he is told. `refusesVehicle` keeps those on foot from picking a vehicle by themselves, and from the one they left less than 20 s ago (the idea is
  BF2CE's, commit 3d6396a95 of their repository). What he left is remembered as an object: the handle of what a side knows about a vehicle changes when somebody
  gets in or out, and a gun that stands there was never recognized. `setsOutFor` keeps a bot to the gun, the boat or the aircraft he has set out for: shipped, he changes his mind at each look.
- **At a gun that stands there** he stays `Fight.gunStay` seconds after he sat down or last saw an enemy from it (`keepsGun`), unless he is shot at by somebody he
  does not see. Shipped, the seat is worth nothing with nobody in its field, and on foot it is worth what the gun could do: he got out at the next decision, and back in
  at the one after, up to eight times in a row. The commander at his post gets into nothing: `bailsOut` had him out again at once, fifteen times in a row.
- **Driving** is not decided here. `SquadMember::update` takes the driver's waypoint from `wheelsTo`, and `BotNavigation::drives` stands still while `holdsWheels` says so.
- **What stops a passage up** (`WayBlocks.cpp`): a wreck or an empty vehicle that stands still is looked at once. It stops the way up for a body of the mesh when the ground
  beside it falls into parts and no short way leads from one to the other. A ride on its way there takes another way, inside the combat area as all of the mesh; it
  gets that thing out of the way only when there is none, or one longer by more than `Crew.detour` metres (`clearsBy`, the rule of the workshop): somebody gets in and drives off what is whole and empty; a lighter wreck is pushed, and shot at once four seconds of pushing have moved nothing;
  a heavier one is shot, not with a friend on foot within 14 m; without a cannon the ride goes round, or on foot. In practice a wreck burns until it is gone, ten to
  fourteen seconds later as a rule; those of tanks last (`armor.hpLostWhileCriticalDamage 0`).
- **What it has taken**: below `aiTemplatePlugIn.bailOutHealth` of the vehicle's health he gets out, whichever brain he has. It is a line of the `Unit` plug-in in the mod's
  `Objects.ai`, 0 to 1, 0 for never. The driver's holds for every seat, one of another seat for that one only, a little earlier or later from man to man. The behaviour
  modifiers (`Change 0.01`) do not touch it. Without it the original's 9 % at the wheel and 30 % elsewhere stand. Nobody takes a seat of a vehicle that has less than
  40 % left, or less than that line and nine points more. Above his limit its health makes no difference. Each time somebody gets out for it the log has a
  line with its health and his limit; a type without a `setVehicleBehaviour` line for `Change` keeps everybody in, as ever, and `BotBrain.log` says so. Aircraft ignore it for now.
- **What a human says**: of the drivers a human on foot looks towards when he asks for a lift, the nearest one within 70 m who has a free seat says "roger", goes to him and
  waits; when none has, the nearest says "negative". "Go go go" sends off whoever waits within 40 m.
- **In the air**: nobody jumps out of a helicopter while what lies below leads to no flag, a roof or a yard without a way out (`keepsAboard`), unless the flag he is sent for is
  taken from there or a human says "bail out".
  Over a roof with a way off it he waits ten seconds at most; where nothing leads away, the one who flies it gives up after thirty. Whoever has jumped does not get back in
  for twenty seconds, unless he is called, and nobody boards an unarmed helicopter so near a flag to take that its pilot would get straight out again (`refusesVehicle`).
- **On his way to a vehicle** he gives up after six seconds without getting nearer; as long as he walks and it stands there, a second more for each three metres, thirty at
  most: the way round a building leads away from it at first (`patienceOf`).
- **Coming back to life**: `BotSpawner` asks `spawnsAt` for the group of spawn points where he is of use the soonest with his squad (`spawnCost`): near those of it who are on
  foot or come to life there too, near a free vehicle when the goal is far, away from an enemy. `Squad.together 0` leaves the choice to the original.
- **Missions**: the strategy sends a squad to another flag every few seconds at times. `missionOf` in `SquadBrain.cpp` keeps the one it is on until that is done, lost, or
  another has stood for `Squad.settles` seconds.

### Over the water

`Cross.*` (`CrossingRules.h`, `CrewBrain.cpp`, `SquadBrain.cpp`). A ship, an islet, the other shore: the way of a squad on foot tells how much of
it is swum. Up to `Cross.swims` metres at a stretch it swims. Before more than that the way ends on the shore, and the squad waits there for a boat, as
long as one lies within `Cross.reach` metres or has lain there before in the round; without that, or after `Cross.patience` seconds, it swims up to
`Cross.most` metres, and says that there is no way when it is more.

A boat is a ride like a car: seats are promised, whoever is at the wheel waits up to `Cross.wait` seconds for those who are on their way, and
nobody of the squad is too far off for a seat. Nobody swims to the other shore for the boat that is to take him there. It puts them ashore where a
swimmer beside the goal would come out of the water: at the foot of the ladder of a carrier, on the nearest beach. The place of an order is brought
down to the ground first, as for a squad on foot. It goes there by the boats' own mesh (docs/navmesh.md), which nothing had used so far: that mesh has
no main zone, for no flag is afloat. Everybody gets off, and none of them gets back into it for a minute. Out at sea nobody gets off because there is no way on: it looks for
another shore. A player of the squad who sits in it, but not at its wheel, is with them; one at the wheel has it to himself.

`Cross.active 0`: as before, each for himself (docs/retail-fixes.md, "Bots use boats to cross water").

### Whoever flies

`AirBrain.cpp`. The shipped strategy hears of the orders of its own commander only: a pilot in a squad led by a player had nowhere to go and circled
where he was. He flies to what a player has told him, or his squad, now; over a ship to its deck, not to the bottom of the sea. Those in the back get out
within 60 m of the place, over a deck within 16 m of it, where they land on something dry; so does he when he is alone in it. Whoever has a gun
stays with it, and so does everybody who is to stay with his leader. He does not land to pick somebody up.

### What stands in the way

The mesh knows neither vehicles nor wrecks, and leads through some of its own pipes, walls and slopes. The shipped walk
(`BAPAMoveTo::getTargetDir`) takes a wide circle round the middle of a vehicle, and stops whoever is beside it.
`brain::steer` takes its place for the brain's soldiers and asks their own collision.

- **Questions**: `IAIObjectEnvironment::bodyMeets`, `bodyRests` and `bodyGround` sweep the five spheres of
  `SoldierResponsePhysics::checkSoldierVsMesh` without moving him. `bodyRests` also says how steep the floor is, how well
  his soles hold on it (`soleGrip`: the friction of `addFriction` against what pulls him down) and how far an edge beside
  him would lift him there. They are appended after the shipped slots, so the executable and the AI image have to come
  from the same build.
- **Ahead**: every `Detour.every` seconds, the next `Detour.ahead` metres. A vehicle, a wreck, what he can neither walk
  up nor jump over, or open ground steeper than `Detour.steepest` (measured: he climbs 0.8, not 0.9) starts a search. His
  run takes him up a metre of that, in the water not even half of it. So does a bank that he would slide down while he
  walks along it: nobody goes aslant over one, only straight down.
- **Floors**: he walks up whatever holds him as well as open ground of that steepness does. The stuff of staircases rubs
  five times as much, so stairs are no wall; a smooth pipe is one. On the level a kerb of 0.25 m does not stop him, but
  from a ramp 0.12 m does: there the first edge that lifts his feet off it sends him back down.
- **Search**: A* to any point of the path behind the thing, with what a body does: up a kerb, a jump onto 0.9 m, 2.2 m
  down, a swim. At half a metre within `Detour.radius`, then at one metre within `Detour.furthest`, then with leaps of up
  to 6.5 m down, at last flat on the ground wherever he cannot stand. All soldiers share `Detour.perFrame` questions a
  frame. A slope that he gets up costs nothing more: with a price on it he goes up in a zigzag, slides and stops, where he
  gets up straight.
- **Crawling**: a soldier who lies is the lowest of the five spheres alone, 0.6 m high. He lies down where the next metre
  and a half of such a way leave no room to stand, as under a porch, and gets up as soon as they do.
- **Corners**: he leaves a corner for the next only once he is there, or when the straight line to that next one is free.
  Slid or fallen off his way (0.8 m below it, 1.5 m beside it), he drops it and looks afresh.
- **Jump**: 6 m/s up is 1.2 m high, and he steers with 2 m/s in the air, or not at all from a floor steeper than 0.75.
  He keeps to where he means to come down, and once there looks afresh: the way he had before may lead back over the
  same wall.
- **Off the ground**: on a slope his feet leave it for an instant in one frame out of ten, and `BAPAMoveToFinding` lets go
  of every key in each of them. The brain's walk (`WalkAsTold`) holds them.
- **Turning round**: as long as he turns to run another way, his feet already go there at a walk
  (`BAPAMergeSoldierInputs`). Shipped, he ran a bend, into the wall beside him.
- **Upstairs**: all traces along the mesh are flat. `BotNavigation::updateNavPoints` steps on to the next point of the path
  when one reaches it, which in a staircase is as well a point of the stairs below: he turns on the spot over it. The
  brain's soldiers step on along their own floor, and search again when their point lies above or below them.
  `BotNavigation::testDirectPath` takes a straight line that ends under the place for one that ends at it.
  For the brain's soldiers it has to end on the same floor (`isSameFloor`: the heights of both polygons there, kept
  between those of their corners). Not on the same polygon: one line in twenty ends in the next one to it.
- **Held**: no metre gained in `Detour.stalled` seconds, and he tries another way and keeps off that spot for half a
  minute. Held again by nothing that he sees, he jumps. After `Detour.circling` seconds within the same few metres he
  goes back the way he came, and the brain takes another place. Time that he spends standing to shoot counts for neither,
  and he is given longer where he is slow: 1.6 s when he crawls, 1 s with water up to his chest. Where he fell down he does
  not go back up.
- **Hung up**: the edge of a floor or a bonnet between two of his spheres carries him, his feet touch nothing and no key
  moves him. He lies down for a moment, 0.8 m of him instead of 1.7, and again if that does not help. So does whoever has
  pushed for a second and a half and does not stir at all. `restLegs` looks after everyone, also after a soldier who has
  come to life on such an edge and has not taken a step: the shipped statement waits for ever for ground under his feet.
  One who has come to life in the floor of a porch, next to his leader, lies down as well: he drops under it and crawls out.
- **Falling**: from 0.4 s in the air on he looks for nothing. What stands in his way he sees once he is down.
- **Water**: a swimmer's feet are 1 m under the surface, and the mesh lies on it where nobody can stand. He makes 1.8 m/s
  there, 3.2 with water up to the knee, 2 with water to the chest, and with his feet on a steep bank 0.5 (all measured): he
  swims clear of such a bank. He gets out only where he can walk all the way up from the first place that his feet touch
  (`getsOut`), and does not jump as long as he swims. A bank is ground out of the water (`isLand`): not the deck of a boat
  that passes, nor the bridge above him. One that he gets to and still swims is none, and he looks for another. A ship that lies there is one where
  the way of his squad leads up to it (`aboard`): over 70 m of water no ground says so. And a bound that finds no cover goes on along that way
  (`goesOn`), through the water and up the ladder: they used to stay where they were, in the water or at the foot of it.
- **Trapped**: not a single step is free, or for `Detour.trapped` seconds nothing has brought him a metre on, as behind a
  hedge at the foot of a bank that he slid down. He jumps and pushes every way in turn, keeps to one as long as it gets
  him on, and lies down after a whole round, for flat he may slide where he cannot get up again, or after two when he
  does not even stir. Never up the bank, nor off a roof.
- **Another soldier**: two men who meet in a doorway push each other to a standstill (`checkSoldierVsSoldier`). Each bears
  to his right. Nobody remembers that spot as a bad one.
- **Banks**: where the ground is too steep to stay on and no way is found, he goes down to the foot of it.
- **The team's memory**: a spot that has held two men costs more for all of them, and a place that two gave up is none
  any more, until the next round.

`Detour.active 0` gives the shipped walk back.

### Places

`CoverMap` looks around a few points ahead: where straight walks on the mesh end, and a loose grid, which finds the
far side of what is in the way. A place is worth what it hides him from (`coverFrom`: the second threat counts for
half of the first), what it gains, the way to it and the metres of that way in sight; a place behind him counts 9 m
more. When nothing hides him he takes the way on which he shows himself least. A place more than 0.6 m under water
(`isWet`) is none, though the bed of a river hides a man well.

The brain keeps a soldier who swims. Shipped, the water belongs to the original, and at a bank the two took him from each
other every time his feet touched the ground. There he has no posture and no weapon, only the options that take him on,
and without a place of his own he heads for the first dry point on the way of his squad, or else for the nearest bank
(`seekBank`).

What the engine calls a soldier's position is 1 m above the ground in every posture. All lines are counted from the
ground (`standsAt`); the eyes are at 1.47, 0.96 and 0.37 m.

### Who keeps the lookout

When a squad stays at a place, longer than the few seconds in which it makes sure of a flag, one of three or more goes up to where one sees who comes, two
of six or more: a roof, a floor, a rise at least 2.4 metres above it and within 45 metres, to which there is a way on foot or by a ladder. The others keep the
ground. Who has a scope goes first, then who has a belt. `Lookouts.cpp` looks for these places once for each place that is held, a little every frame: it asks the
mesh for floors on five levels, then looks in twelve directions from each; what counts is how high it is, how much of the ground 32 metres away
he sees, how far it is, and whether something low stands at the edge to kneel behind (`lookoutWorth`). Up there he looks for a place that hides him, as anywhere.
It takes a level with a mesh of the engine: the shipped ones know no roof. `Squad.log`: `lookouts around`, `goes up to keep the lookout`. `Squad.lookouts 0`: nobody.

### Targets

`BBFire` still weighs the targets, but for the brain's bots whoever is in sight now and within reach of his weapon goes first
(`goesBefore`), whatever another is worth: the shipped score of a tank behind a house is hundreds of times that of the man
in front of him. Among those he cannot shoot, one he sees counts twenty times as much as one he only knows of (`targetFactor`).
Aiming without a shot for `Fight.noShot` seconds sends him on to another target. The shipped pause of 20 s after such a failure is
left out.

**Reach.** `weaponTemplate.maxRange` is where the shipped bots stop shooting, 75 to 110 metres for the guns of most mods, while
they notice a standing man at 300: of all moments with an enemy soldier in sight and nobody aimed at, nine in ten were that. From a
rest, not on his way somewhere, he shoots `Fight.beyond` times as far (`reachOf`), a round or two at a time and up to four from a
belt (`roundsAt`), with a gun that hits with its round and reaches `Fight.beyondFrom` metres at least. How well he hits out there is
what the deviation of the weapon and his level make of it. 1 gives the mod's own distance back.

**Which gun.** The mod says what each weapon does to a man and from how near to how far; the shipped choice takes the strongest one in reach,
so a sniper aims through his scope at somebody in the same room. Within 10 to 24 metres a rifle for aimed shots (`weaponType Sniper`, or one that
reaches 130 metres with fewer than 30 rounds) counts for less, and he draws his pistol (`handy`, `suitsNow`); what he has in his hand already counts
a little more, so he does not change it with every step of the other. A launcher he takes in his hands while he waits somewhere and hears a tank
(`gunToHold`).

### What they hear

The shipped senses keep a list of what each bot hears: an engine, steps, a shot within the radius that the mod gives it
(`aiTemplatePlugIn.setSoundSphereRadius`, `weaponTemplate.setSoundSphereRadius`), at the exact place, whatever the weather, always. Little comes of
it: a turn of the head at times. And a round that passes within ten metres tells the shooter's place to the metre, with a silencer as well.

For the brain's bots a noise is a clue (`EarBrain.cpp`, rules in `HearingRules.h`): something is over there, about that far.

- **From how far.** The radius of the mod, times `Hear.reach`, less in rain, in a storm and in wind (`weather::noiseAt`), less while he runs, much less for a
  second after his own shot, in a vehicle, and after a flash, and by the `perception` of his level. Whoever goes bent or lies makes no steps, as in retail.
- **Where.** His own idea of it, metres beside the place, the more the further away and the fainter it is (`offBy`, `believed`); another one every 2.5 seconds
  and another one for each bot. He never gets the place itself.
- **What he does.** He looks there: at once when it is near, for a second or so every five to nine when all of it is far away, however many guns there are (`attends`), never away from somebody he has just seen.
  Within `Hear.near` metres he stops running. Steps or a shot at two thirds of that behind his back make him stop and turn round, once in eight seconds. At a flag
  that they hold one goes to where he hears somebody walk, whether the flag turns or not.
- **What he does not.** Nobody shoots at a noise, looks for cover against it or plans a way round it, and the commander is not told.

**A round without a shot.** Of a gun fired at him he hears the shot far further than its radius (`reportCarries`, the cube of it: 50 metres, what a weapon has that says
nothing, become 139; 90 become 810), but one of 30 metres and less, a silencer, no further than that. Beyond it he knows the way the rounds
came, 14 degrees to either side, and not from how far: he takes cover on the right side and looks for the man in the wrong place.

**What a radar shows.** Tracks that a radar of the mod tells him or his side ([ability-radar.md](ability-radar.md)) turn his head as a noise does, no more.
`Hear.radar 0` leaves them out.

`BotBrain.log`: `hears`, `stops and turns round`, `hears somebody walk`. `BotStats.log`: `ears`. `Hear.active 0`: as before.

### Whoever does not show himself any more

An enemy they have seen near the place they hold or take, and who has gone into hiding, waits for them as they wait for him: up to
83 seconds of watching a place 26 metres away, measured in a match of a player. A flag is not taken as long as he is in its zone.
So one or two of them go round to where they see that place from its side (`HuntBrain.cpp`, rules in `HuntRules.h`), when nobody of
their side has seen him for `Hunt.after` seconds, the bold sooner, and 0.6 times that for one in the zone of the flag; within
`Hunt.within` metres, up to `Hunt.longest` seconds after he was seen, at most half of those who are there and `Hunt.most` after one
man. A grenade or gas goes there first, `Hunt.grenade` seconds after he was seen last, from whoever has one, has nobody in sight and none
of his own near the place or about to run past it (`grenadeAt`, thrown as smoke is, `AIBot/GadgetUse.cpp`; `oursComeBy`, for every grenade; its
blast is the least it keeps from them, where the game takes 7 metres). Those who stay fire at the place for as long as one is on
his way round it (`mateGoesTo`), however long ago the man was seen, and hold their fire once he sees it himself; what those rounds do to him, player or bot, is [suppression.md](suppression.md). Where to: `findCover` with `PurposeFlank` around four points 14
metres from him, 35 to 105 degrees to his side; it has to see him, 10 to 34 metres from him, by a way that hides. There he looks for 2.5
seconds: whoever is not there any more is forgotten by the whole side (`nobodyThere`), and he goes back to his place. No bot knows
more than what one of them has seen. `BotStats.log`: `hunts`. `Hunt.active 0` turns it off.

**On a roof, or another floor.** From beside him down there nobody sees him. When the navigation mesh has a way up, by stairs or a ladder, he goes
up to him, to a few metres from where he was, to a place from which one walks straight to him: a street on a slope is as high as the roof
beside it, and a gap lies between them. Without a way up he goes to where the roof can be seen from, 27 metres from it. The shipped navigation
meshes know no ladder and no roof: this takes a level with a mesh of its own (docs/navmesh.md).

**One nobody has seen.** Every player at a flag sees it stand still, or turn the wrong way, although he is at it: somebody is in its zone. `Hunt.search`
seconds of that with nobody in sight, and one or two of them look for him (`goesLooking`, rule in `goesWell`): a place inside the zone that he does not
see from where he stands and that none of his side has been to in the last 40 s, roofs and upper floors above him first. He looks there for 2.5 s, then
at the next, for a minute, then a minute not. The others do not fire at a mere guess. `BotBrain.log`: `looks for him`, `has looked there`. `Hunt.search 0`: never.

### What he throws

Only a weapon whose AI template says what it is (`weaponTemplate.weaponType`): `Grenade`, `Flash`, `TearGas`, `Smoke`, `GrenadeLauncher`. Without
that line, and for the bots of the original system, a throw is the retail one.

Retail reckons the arc without the air and takes the higher of the two that get there (`Aimer::getStaticFiringDirection`): nearly straight up for
whatever is close. It knows nothing of how long the thing lives, nor of what it does once it has touched the ground. So hand grenades went off
twenty metres above everybody.

- **The flight** (`Brain/ThrowRules.h`, `fly`) is the engine's own, tick by tick: speed, `gravityModifier`, drag by mass, `timeToLive`, the bounce
  by the elasticity and friction of both materials, the roll, the slope, the rest. The engine tells the AI what a weapon fires
  (`IWeapon::getFlight`) and what it meets on the way (`IAIObjectEnvironment::touches`: buildings, vehicles, ground, what is seen through too).
- **The search** (`ThrowSearch`) wants it to go off within a third of its blast, 2.5 to 4 metres, of the place, with nothing in between. Of the arcs that
  get there it takes the one that leaves about thirty degrees up, makes it shorter by as much as it goes on after it came down, then tries the next.
  What would still be up in the air when its time is over, or would have to go up like a tower, is none. When no arc gets there: off a wall.
  Two flights in a tick for one bot, six for all of them; most searches need two or three.
- **How hard**: he holds the second button as long as it takes, as a player does (`timeToReachMaxStrengthSlow`), and lets go. A weapon without a second
  button is always thrown as hard as it goes. He watches the bar as a player does (`getHeat`): it never comes out as meant to the tick, so he
  aims by the strength it has while it leaves his hand.
- Once his arm is back he goes through with it, whoever turns up: a throw broken off fell at the feet of his own (12 of 50 killed by grenades in an
  hour of Karkand, none of 7 since).
- He looks for the way **before** he takes the grenade out, and again from where his hand really is. He throws when his hand points there to 1.2
  degrees. No way: he keeps his rifle, and asks again after five seconds. Friends are counted where it ends, too.
- **`GrenadeLauncher`**: what it fires is not thrown (`isThrown` no longer counts), goes off where it hits and cannot be dosed. It goes to those who hide,
  and to two or more in the open who stand close together, 20 metres away at least (one is enough with `grenade.onlyHidden 0`).
- **Measured** (300 s matches of AIX, the flights as `BF2_TRACE_GRENADES` tells them): before, 18 of 64 hand grenades went off in the air without having touched
  anything, up to 21 metres up. Now none of 20, and all 20 within 5 metres of the place, 1.7 in the middle.
- **Smoke to get forward** (`smokesForward`): his squad is under fire, what it is after more than 18 m away, and the one who shoots 25 to 120 m: a bit more than half way to him. The rule of the original system asked for a goal more than 30 m
  away, and no bound is that long.
- `AutoController.log`, at every throw: `throw: bot 12 ushgr_m67, 0.70 of its speed, flat, for x/y/z, ends at x/y/z, up 1 m, 3 touches, 0.6 m beside, 2 flights`.

### At arm's length

Shipped, a bot shoots when his aim is good enough, and the turn of his body is a part of what is missing each frame: at somebody who moves four metres from him it never is. Measured (scripts/banc/clos.py of the
workshop, Veteran, 420 s): a man who stands four metres beside him was hit after 5.6 s in the middle, one in four not within 8 s; one who runs round him in 6 cases of 11.

Whoever shows himself within `Close.within` metres (14; 0: as shipped) he shoots it out with (`CloseBrain`, `CloseRules.h`). He turns as fast as his level lets him, 200 to 570 degrees a second, stays on a man who runs, and pulls as soon as
the muzzle is on the width of a chest. A pistol instead of a sniper's rifle, or of a gun that is empty. It goes before cover, before "too much fire" and before his way: only a grenade, a tank and the water go before it. Out of sight behind a
post, he keeps at it for 1.2 s. Now 1.7 s, 2.5 s for one behind him, 3.0 s for one who runs round him, 28 of 32 in all.

`BotBrain.log`: `close: a man 4 m away, shoots it out`, `close: first round at him after 0.4 s`.

### Under artillery

A salvo falls for ten to twenty-five seconds about one place. Whoever threw himself down stayed down for as long as shells came: of 34 bots who were killed by a howitzer in four matches of AIX, 22 died of a later shell than the first.

Shells of `Dive.barrage` metres of blast radius (15, a howitzer of BF2; 0: as before) that come down within 85 m and 12 s of each other are one `Barrage` (`BrainRules.h`): two make sure, or one of 25 metres and more (AIX: 40). While it
lasts, nine seconds from the last shell:

- whoever is within `Dive.clear` metres (75) of its middle runs out of it as fast as he can, stunned by the blast or not, also if he has only just come into the game there. Nothing makes him lie down or duck again on the way: with that he did
  not get anywhere. The first shell within 20 m knocks him down for half a second;
- into a house, if one is nearer than the edge: a roof, and walls on five sides of eight. A lean-to is none;
- whoever is outside does not go in: he waits if the next 45 metres of his way lead there. In a house he stays;
- its edge is not one line (`barrageReach`): who runs goes on ten metres past it, and who got out has fourteen metres to spare for 20 s. With one line for both he went to and fro on it, for his squad's order led back in.

Measured (scripts/banc/artillerie.py of the workshop, a salvo every 32 s on the biggest group, those within 40 m as the shells arrive): 28 of 46 killed by them before, 21 of 64 since (bf2, two matches each); with the shells of AIX 27 of 54 without the rule (`Dive.barrage 0`), 13 of 49 with it.

`BotBrain.log`: `artillery: out of here, 39 m from the middle of it`, `artillery: out of it after 2.3 s, 14 m from where it caught him`, `artillery: his way leads into it, he waits`.

### Inside a house

Bots were in a house for 5% of the time (Karkand with 64), and half of that they stood in it with their backs to nothing. Two things (`RoomRules.h`, `RoomBrain`):

**Going in.** The mesh within 48 m of what a squad is after is looked at once, every 3 m on three floors, a little every frame: a roof, and walls on five sides of eight, is a place in a house (`Squad.log`: `houses around 32/161: 51 places in them`).
`Room.share` (0.5) of a squad that holds a place, or is on the last 70 m of its way there, go into one of them instead of behind a wall, no more than three to a room.

**The door.** What a bot hides from has always been somebody he knows of, or the side his task has him look to. In a room that is the door. When he has come to his place and sees nobody he looks all round, 72 rays of 14 m at 1.3 m above the floor.
Where the next ray goes further than the wall would, if it went on straight, an opening begins; 0.45 to 6 m of it are a door or a window. Of those within `Room.within` metres (9) he takes the one that is worth most: a door before a window, one that
nobody of his side watches before any other, the one that steps are heard behind, the one his task looks to. He stands beside it, his back to the wall, and leans out as at any corner; without room beside it he watches it from where he is. After five
seconds he looks again. `Room.posts 0`: all as before.

The edges of an opening are found to a few centimetres by halving the angle, and his place is one where the wall hides him from whoever stands three metres outside: with the five degrees of the first look half of them stood in the door, and had
nothing to lean out of. He looks out for a second or two, is behind the wall for about as long, and again: sooner and longer when he hears steps out there, seldom and briefly under fire (`glanceIn`, `glanceOut`, `Room.looks`: 2 is twice as often).
2.5 looks a minute at first, 5.5 since in Karkand with 64 (two matches), 1.8 and 9.4 in Great Wall of AIX with 16 (one each).

Karkand with 64, 240 s: 4 posts at first, 19 since. `BotBrain.log`: `room: goes into a house at ...`, `room: 3 openings, takes the door at -215.9/-67.9, stands beside it at -215.2/-67.2, 2.4 m from here, hears steps`. `BotStats.log`:
`inside 1: 9.2% of the time in a house, 78% of it still: ...`. Checks: Code/Tests/bot_rooms.cpp.

### An automatic gun that sees all round

`autoControllerTemplate.fov` is a cone about where the gun points, as in BF2142. A gun that followed a boat 520 m away had a helicopter 69 m behind it for 25 s and never knew (`AutoController.log`, `bot 65 weighs ...`: not on its list).
From 180 degrees on there is no cone: whatever is within `viewDistance` and in a clear line is seen. 179 and less are as they were.

### What a mod points out

`ObjectTemplate.armor.aiTarget`, after `createComponent Armor` of a projectile: a mine, a charge, a claymore, a beacon.

- **1**: a soldier of the other side shoots at it with his rifle when he sees it lie there: before him, within `Object.within` metres, no smoke and nobody
  of his own in the line, nobody to fight. After six bursts, or twelve seconds, that do nothing to it he leaves it alone for a minute.
- **0**: they never do, whatever `radarAITarget` says.
- **No line**: only a radar beacon with `ObjectTemplate.Ability.radarAITarget 1`.

On anything else, a vehicle or a crate of the map, the line is left out and `OpenBF2.log` says so: vehicles have their `aiTemplate`. To hide one from the bots
that way was tried and is worse than it sounds: what they do not sense they do not take cover from.

`BotBrain.log`: `bot 12: fires at mine_at_projectile, 13 m away, 400 left of it`, `leaves ... alone`. A track on a map tells him nothing of where a beacon is.

### No to and fro

What makes a bot turn round again and again is one threshold for both ways. So: heavier fire sends him down than keeps him there (`ducksFrom`), and a few steps before the cover that he runs to he does not go down any more (`ducksOnWay`);
a place behind him costs sixteen metres instead of nine; an order that comes in the first 2.5 s of his way waits until he is there, unless somebody shoots at him (`goesOnFirst`).

Stunned, he looks to both sides of where he looked when it came (`gropes`). It used to be both sides of where he looks now: each step added to the last one, and he turned round and round.

A stop at a cover (`pauseAt`) is a glance when it is quiet, and one to two seconds more when they shoot at him or are within 90 metres: out again at once, one in four had left a cover 1.2 s after he had come to it.

### How he turns

A bot used to look where he meant to at once: 32 degrees in one frame, past it, and back in three. And while he sprinted the original turned his body to the next stretch of his way by up to 40 degrees a frame.

- his head and his body gather speed and slow down (`Turn`): `Eyes.seconds` (0.22) until he looks there, half of it when startled, under fire or shooting; 0: at once, as before. Whoever aims through a scope or fights at arm's length does it as told;
- running he looks where he goes. Looking aside took him out of his sprint every time;
- off his way by 22 degrees and more he jogs along it, whatever he faces, until he has come round (`BAPAMergeSoldierInputs`);
- somebody right behind him he looks for over one shoulder, not over both in turn (`turnedTo`).

Karkand with 64, 240 s: 642 times a gun went to and fro six times in a second, 121 since; 1.6 turns back a minute for each man, 1.2 since.

### Not over the edge

Where the mesh has no way for him, or not yet, he goes straight on for a moment (`WalkAsTold`). From a wall or a cliff that was straight down: five of eight falls in a match of Dragon Valley. Now he looks 1.2 and 2.4 metres ahead first (`isDrop`): where the ground goes down
by more than 40 degrees he goes along the edge, or waits for a way, six seconds at most. A cliff (`isCliff`: steeper than any stairs) stops him whatever he goes by, also the original behaviours that take him to a vehicle or a target. `BotStats.log`: `fell: team 2 bot 47, 12.2 m down from ..., go to place travel, by straight on, no way known`.

### On his belly

Where only lying hides him from them and they shoot at him, he crawls the last metres to cover, up to 13 (`crawlsOn`), and keeps to it until it is quiet; further he runs. Pinned down there for two seconds he looks for a place where he can kneel
and crawls to it, instead of waiting for them to come round. Behind something low under heavy fire he crawls the last 8 metres, too. Never before a tank.

### Armour

A vehicle with a gun that rifles do nothing to, and that has him in a clear line, makes him run out of it; he never
lies down before it. On his way somewhere only one that aims at him or is within 45 m makes him turn round (`mindsTank`). A launcher is fired from cover, from more than 45 m, or when the gun points elsewhere. A charge is for a vehicle
within `Armour.charge` metres that looks away; `BBFire` leaves the charge out of its choice of target otherwise. Once he runs he goes through with it (`plantsNow`): only a gun that is right on him from more than 28 metres, or very heavy fire, turns him back. Before, the gun had only to swing towards him: of 19 who set out
in a match half gave up within a second.
`BotBrain.log`: `his charge: over after 6.2 s, it is on`.

Who has a launcher that is loaded and strong enough (`Armour.answer`) goes for it (`Armour.hunts`, 0: he waits behind his cover as the others do):

- a tank whose gun is not on him, or that is more than 45 m away, or before which he has something to kneel behind, he shoots at before anything else he is about (`strikesNow`), also on his way somewhere;
- behind his cover he comes out for a shot after one to three seconds (`outForTank`), and goes in again;
- one he does not see, or that is out of reach, he goes for (`goesAfterTank`): a place in reach with a view, rather beside or behind its gun than before it (`roundGun`), with something to kneel behind, at most 75 metres of way. Three of a side for each tank. He stays up to fourteen seconds for his shots; when it has
  driven on he goes to another place, or back to what his squad has for him;
- a side that knows of tanks brings more launchers (`Armour.perTank` for each, a quarter of the side at most): whoever would come back as assault or support takes one (`huntersWanted`).

`BotBrain.log`: `goes for a tank at ...`, `out for a shot at the tank`. `BotStats.log`: `tanks`: what came of each decision of one who has a launcher, with a tank about.

### Vehicles

`BBChange` still picks the vehicle. `mayBoard` says whether he sets out for it: not under fire, not past the nearest
threat, not just after he saw an enemy; on his way it takes more to turn him back.

On his way to one and not a metre nearer for 6 s: it stands where he cannot go, or nobody lets him in. He leaves it
alone for 30 s.

### Who leads

`TacticRules.h` has the rules, `plans` and `leadsOn` in `SquadBrain.cpp` use them. A squad that is told to take a place thinks about it once: nobody there, straight on. It is
theirs, or some of them have been seen there: they gather first, `Squad.door` metres before it, and go when most of them are there, or `Squad.gather` seconds after the first
one; for a tank that is on its way they wait up to twenty. Four and more: one half shoots from there for `Squad.support` seconds while the other goes.

Where they start from is the cheapest of nine places round it, in seconds: the way there, ten more when it can be seen from the place or by an enemy who is known, eight more
where another squad of ours starts from, twenty-five more where one was beaten back in the last 150 s. Half of them dead within 90 s is being beaten back: the leader thinks
again. `Commander.log` has each of these decisions and what came of it.

While they gather or attack, another order has to stand four times as long as `Squad.settles` before they turn to it.

What is on top of the mission (`Orders`): securing a flag that was just taken, gathering. Each ends by itself, and the mission goes on.

Who has less than `Supply.ammo` of the rounds his gun can have, or less than `Supply.health` of his health, goes to a crate, a bag or a vehicle that has some (`Supplies.cpp`), further
the worse off he is, never in a fight nor while his squad takes a flag.

### Squads without an order

The shipped strategy orders an attack only on an area next to one the side holds. A side whose only base has no
neighbour in the level's data gets no order at all until it has taken a flag; on some levels its squads stood there for
half the round. Without an order for 8 s a squad chooses for itself: the nearest flag that is not ours, 60 m further
for each other squad that goes there, and another one for 90 s when there is no way. It keeps to its choice until
the flag changes hands. An order to attack a base that cannot be taken counts as none, unless a player commands. Between
two orders the last one stands.

With every flag theirs the shipped strategy sends everyone into the enemy's base. Here two squads of three wait for the
enemy on his way out, `Squad.siege` metres short of the base on the path from their nearest flag; the third holds.
`Squad.siege 0` makes all of them hold.

The zone that takes a flag is a sphere round its pole: the places for a capture are looked for in it in all three
directions, or the squad waits one floor too low.

## What the bots know

Nothing the team does not: an enemy counts once the shipped senses saw him or his fire came in, for `Danger.contactAge`
seconds, at the place where he was last noticed. What they only hear is a clue, no enemy: see *What they hear*. Comrades learn it within `Danger.voice` metres, the squad always.
An enemy in a clear line of sight is noticed after a while, depending on distance, posture and movement
(`Sight.*`); this can only delay what the shipped senses would have reported.

What a side knows of an enemy keeps the health it last saw: a wreck or a dead man stays as good as new. `isGone` asks
the object itself, so nobody fears, shoots at or mines a wreck. Where a man fell, others may come from: the place stays
a possible threat for `Danger.contactAge` seconds, the man does not.

## Difficulty

One level sets reaction, accuracy, perception, judgement and coordination together. Without
`aiSettings.botDifficulty` the level follows `aiSettings.setBotSkill` and shots keep the shipped rule.

In `gpm_coop` the shipped game replaces the deviation of every bot's shot by `(100 - sv.coopBotDifficulty) / 10`,
whatever the weapon, the posture or the AI said. A team whose level was chosen keeps the deviation its bots aim
with instead (`world::setBotsAimByLevel`).

## Settings

`aiSettings.setBrain <Group.name> <value>`, in `ai\Brain\{Difficulte,Personnalites,Postures,Armes,Escouade,Vehicules,Commandant,Kits}.ai`
then `<level>\ai\Brain.ai`. All files are optional. Every value has a default and limits (`BRAIN_TUNING` in
`BrainSettings.h`); an unknown name or a bad value is written to `BotBrain.log` and ignored.
`aiSettings.reloadBrain` reads the files again during a round.

`Arbiter.active 0` runs the layers but lets them decide nothing: a round is then identical to `Legacy`, as long as it
is set in a file (the console comes after the first decisions) and no `aiSettings.botDifficulty` is given (a chosen
level works without the brain too).
`Arbiter.side 1|2` gives the brain to one team only, to compare.

## Logs

| File | Content |
|---|---|
| `BotBrain.log` | each choice of a soldier with its level, score and reason; places taken; refusals; what stands in his way and how he gets past it; settings |
| `Squad.log` | tactics of each squad, bounds, flags secured, flags chosen without an order |
| `BotStats.log` | `Observer.active 1`, or the environment variable `BF2_BOT_STATS`: per team, pace, time in sight, postures, stretches in the open, time before a tank, who stands still and why, where they turn back, who pushes and does not move (swimmers too), shots by kind of weapon, what keeps them from shooting, what orders their squads have, what the brain costs |
| `Vehicle.log` | every other second, each driver: his vehicle, its speed, the stage of his ride, who is aboard, the order, where it stops, the state of the road |
| `Commander.log` | how each squad takes a defended place: from where, with how many, in what time, and where it was beaten back |

`Log.every 0` keeps only tasks and refusals; `Log.follow <bot>` writes every decision of one bot.
No log of the engine grows beyond 48 MB (`Core/GameLogs.h`): its last line then says so. The next start begins anew.

## Not done yet

The commander, suppressive fire, choice of weapon by situation, aircraft and boats. The contracts (`VehicleSkill`,
`WeaponProfile`, `Fuel`, `INavigator`) are in place for them.
