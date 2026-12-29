# Bot soldiers: cover, covering fire, gadgets, ropes

What a bot on foot does with the wall he stands behind and with what he carries besides his gun. It belongs to the brain of
[bot-brain.md](bot-brain.md): it runs under `aiSettings.botSystem Advanced` with the navigation mesh of [navmesh.md](navmesh.md), on the
server alone. With `Legacy`, the default, nothing here runs. None of it is recovered from the game: it is ours, marked
`[CHOSEN, not recovered]` in the source.

## What a weapon is for

The brain knows no weapon by its name. The mod says in the weapon's AI template what it is for, and the bot goes by that:

```
aiTemplate.create weaponTemplate ...
weaponTemplate.weaponType MineAT
```

| Type | What a bot does with it |
|---|---|
| `MineAT`, `MineAP` | lays them on the way the enemy comes to a flag of his side: across a road, in a passage |
| `C4` | on vehicles and on the commander's installations; one or two of them at a flag he leaves or keeps, set off when enemies stand there |
| `GrenadeLauncher` | at soldiers behind cover, and at two or more who stand together in the open ([bot-brain.md](bot-brain.md), "What he throws") |
| `Flash` | thrown like a grenade at soldiers behind cover, never where it would blind his own |
| `TearGas` | the same, once every 25 seconds at the same place |
| `Binoculars` | looks far while it is quiet, and reports whom he sees: the voice, and the mark on the map |
| `Grapple` | throws it onto a roof nothing else leads to, when that roof overlooks what his squad is after |
| `Zipline` | shoots a line down to where he goes, from a roof or over a drop |
| `Support` | a gun made for it: more and longer covering fire |

Who lays something goes on with it: an enemy a hundred metres off, a shot or a wounded comrade does not call him away. Somebody within 45 metres (18 when he has it in his hand) or fire keeps him from it (`keptFrom`); he sees to that and goes on where he was, for ten seconds, then he
gives it up. Before, 34 of 46 road blocks in two matches of AIX were given up, most within four seconds. What his squad is about does not matter to a sniper who mines the way up to his nest.

`Healing`, `Repair`, `Ammo`, `Revive`, `Smoke`, `AntiTank`, `Grenade`, `Sniper` and `Default` are described in
[retail-fixes.md](retail-fixes.md), "Weapons say what bots use them for". A weapon without a type is what the original takes it for,
with one exception: a round that sticks (`StickyCollisionComp`) no longer makes a weapon C4. It is a charge only when it has a trigger
as well (`ExplosivesFireComp`).

Settings of the weapon, in the same template:

| Setting | Default | Meaning |
|---|---|---|
| `weaponTemplate.mine.most` | 3 | of one bot, lying there at a time |
| `weaponTemplate.mine.delay` | 6 | seconds between two places |
| `weaponTemplate.mine.apart` | 6 | metres between two of his side |
| `weaponTemplate.c4.traps` | 1 | 0: on vehicles and installations alone |
| `weaponTemplate.c4.most` | 2 | charges at one flag |
| `weaponTemplate.c4.reach` | 6 | metres to a charge that kill |
| `weaponTemplate.binoculars.every`, `.lasts`, `.range` | 35, 6, 300 | seconds between two looks, seconds of one, metres |
| `weaponTemplate.grapple.highest` | 12 | metres of wall |
| `weaponTemplate.suppress.shortest`, `.longest` | 1.5, 4 | seconds of fire at where somebody was seen last |

## Behind a wall

A place that hides him is not enough: he has to be able to fight from it.

- He goes to the end of what hides him, and works out how he will show himself there: over it, past its left or its right edge, or up from
  the ground.
- With an engine mesh ([navmesh.md](navmesh.md)) the corners of walls are places of their own (`Cover.corners`): from there he sees past the
  edge with one step. A high wall counts as a place to shoot from when that is so. In the open a place is worth little, however near it is.
- He steps up to the wall and close to its edge, and puts his back to it. He looks along the wall to its open side, where somebody may come
  round, and never at the wall. Nowhere does he look at anything closer than a few metres when there is a direction with something to see.
- He looks out for a second or so, fires, and goes back in. Past an edge he leans: his eyes and his gun go 0.3 m to the side
  (`kLeanEyes`), the rest of him stays behind it. The more fire he is under, the longer he stays in. He changes his magazine behind it,
  before the old one is empty.

## Covering fire

He fires short bursts at where an enemy was seen last while others of his squad move, or to keep him down; a gun of type `Support` does it
longest. Not without a clear line, not past a friend, not with his last magazine. What a round presses is counted by the gun that fires it:
a pistol less than a rifle, a heavy machine gun more, a sniper's round more still.
Where the mod says itself what a round presses, that counts in place of the gun ([suppression](suppression.md)).

## Blinded

What blinds a player blinds a bot, as long and as far off (`detonation.flashbang...` of the projectile): he sees nobody, keeps down and turns
his head. In tear gas he sees a few metres and gets out of it; whoever wears a mask or sits in a closed vehicle does not notice it.

## Ropes and lines

Whoever is led by a player follows him: up the rope he has thrown, down the line he has hung, when no other way leads to where he is. Any bot uses
a rope he sees when the roof overlooks what his squad is after, and a line when it takes him there sooner than his legs do, whoever has
thrown it.

Bots throw their own as well. The mesh knows the roofs nothing leads to: those somebody can only jump off. A soldier with a hook looks for one
close by that overlooks what his squad is after. He works out the flight of his hook with the values of the mod's rope (`throwStrength`, `setMaxRopeLength`...),
stands where it comes down behind the edge, throws, climbs, and keeps the roof until his squad goes elsewhere. Others of his squad use the same
rope. With a line in his kit he leaves by it, else he jumps.

## The pose

What the others see of it. He stands with his back to a high wall or sits with it to a low one, his weapon upright before his chest and
his head turned to the edge; he leans out past it with his feet behind it; he slides down along it onto his heels, and up again; with an
empty magazine his body stays where it is and his hands do what his weapon has for that.

- **Clips.** His body comes from four of them, `3p_cover_stand_right`, `3p_cover_stand_left`, `3p_cover_crouch_right`, `3p_cover_crouch_left`
  (`Code/BF2/Game/Objects/Game/CoverClips`, packed into `openbf2_animations.zip` beside the program, for a server as well). Right and left are
  the side he looks to, seen by himself with his back to the wall. A mod that wants its own puts files of these names into
  `Objects/Soldiers/Common/Animations/3P`. They are made for `3p_setup.ske`, the same skeleton in the game and its mods, and have its bones 0
  to 47 and `mesh1` (64), which stands for whatever he holds. The ground is at 0 and the wall 0.31 m behind the origin (`kClipWall`).
  Without them nobody takes the pose, and the first one who would says so.
- **Any weapon.** Only `mesh1` of the clip counts for his hands: they are put on his own weapon as its own standing animation has them, by
  bending his arms to it (`CoverRig.h`). There is nothing to make for a weapon.
- **The wall.** The brain finds it with a few lines: flat, as wide as his shoulders, as high as he needs it. It tells which way the wall
  faces and how far off it is, and his body goes back to it as far as that is, 0.55 m at the most.
- **The ground.** Each foot stands on what is there, a step or the base of a pillar, up to a third of a metre higher or lower: looked at once,
  on contact and after changes in position, angle or stance.
- **Leaning.** His hips go to the side, his back bends and his outer foot takes a short step. The camera of the soldier goes with him, so he sees, aims and is
  hit where one sees him. His gun is at his right shoulder: to his left it comes before his face, and he steps out a little further, until
  the barrel is past the edge too. From the wall to its edge and back he carries it upright, so that it does not sweep through the
  wall. Over something as high as his gun he looks only when it has no edge near.
- **Over the network.** The server tells the clients that know it (`CAP_COVER_POSE`, five bytes when something changes, and all of it to one who comes
  in the middle of a round). Without
  `openbf2_animations.zip` nobody puts his back to a wall: a server then tells nobody to, and a client says that it cannot. The skeleton that
  is seen is the one rounds hit, so the server poses it as well: with a player about whose game does not show the pose, nobody takes
  one, and nobody leans. Players do not take it: they decide themselves where they stand.

### Cover layer (Ryan1490/OpenBF2#22)

[CHOSEN, not recovered] `CoverGraph.h` compiles the last layer of the locomotion graph before output. Only the existing
advanced soldier policy with `Cover.poses` supplies targets. It uses the four clips above, then builds entry, an interrupted
step, rise and descent, a shoulder change via the travel pose, a peek in either direction and recovery procedurally.
The moving foot is chosen once per step. The pelvis shifts onto the supporting foot, the other boot clears the ground,
and the neck turns at a bounded speed even when the target passes behind the head. The weapon retains the mod's grip.

The same quantised target drives the server and client. A late arrival also receives rifle-up travel. There is no new packet,
timer or remote action. Both sides advance once per distinct world time. Repeated samples cannot advance a step twice.
The five bytes do not encode phase, so clients joining in progress start their own transition. Use matching builds for trials.
A different bone hierarchy keeps its native pose. Compile both sides with `BF2_ANIM_COVER_GRAPH=0` for the previous easing.
On release each ankle follows the last solved position. The normal 20 cm reserve grows up to 56 cm for abrupt
reversals. Allow 70 ms for a late change of support, then finish a pending correction within 240 ms of the
last drop in wall weight. Keep the bend plane near full knee extension and discard history across gaps over
100 ms. On release a rapid knee reversal can also occur with a planted foot. Limit the turn
about the hip-ankle axis, preserving both endpoints, segment lengths and shoe orientation. Run `Code/Tests/cover_exit.cpp` and `cover_animation_graph.cpp`
alongside the two original cover tests.

If the mod supplies `std_archive_mod.md5`, both sides leave the optional engine archives unmounted, including
the shader override. Content verification still runs normally. Without the four wall clips the existing procedural
fallback remains available to mods that enable the advanced soldier policy.

## Settings of the brain

`aiSettings.setBrain <name> <value>`, as in [bot-brain.md](bot-brain.md).

| Setting | Default | Meaning |
|---|---|---|
| `Cover.eyes` | 1 | 0: he looks towards the enemy, whatever is in between |
| `Cover.peeks` | 1 | 0: he stays behind it, or in the open |
| `Cover.poses` | 1 | 0: no pose, and nobody leans |
| `Cover.corners` | 1 | 0: corners of walls are no places of their own |
| `Observer.holds` | -1 | to look at one bot: the one with this player id keeps the place where he is when it is set |
| `Observer.looksX`, `.looksZ` | 0 | and watches the point that these two say, set before it |
| `Gear.active` | 1 | 0: no mines, no traps, no glasses, whatever he carries |
| `Rope.active` | 1 | 0: they leave ropes and lines alone |
| `Rope.throws` | 1 | 0: they use those that hang, a player's above all, and throw none |
| `Rope.follows` | 1 | up and down after their leader: 1 = when he is a player, 2 = after a bot as well, 0 = no |
| `Suppress.active` | 1 | 0: nobody fires at where he no longer sees anybody |
| `Suppress.weight` | 1 | times what a round that passes close presses |
| `Stun.longest` | 8 | seconds a bomb of the mod stuns at the most; 0: not at all ([stunned and hit](stun.md)) |
| `Hit.unsteady` | 0.3 | seconds in which he aims badly after a hit; 0: a hit does not matter |
| `Hit.loses` | 0.6 | how much of his skill is gone meanwhile |
| `Blind.longest` | 8 | seconds a flash blinds at the most; 0: not at all |
| `Blind.gas` | 6 | metres he sees in tear gas |

## What the logs say

`BotBrain.log`: `behind it, round its left, 0.2 m to the side and leans, his back to a wall 0.42 m off that faces 143`, `fires at where one was`, `new magazine behind it`, `mines a road, number 1 at`,
`his charges are off`, `reports ... through his glasses`, `blinded for`, `a flash at`, `rope: he is up there after`.
`BotStats.log`: `eyes` (how long somebody who stands still has a wall before his eyes), `behind` (how he uses his cover), `staring`.

Tests: `Code/Tests/bot_soldier_rules.cpp`, `rope_flight_rules.cpp`, `cover_pose_rules.cpp`, `cover_rig_rules.cpp`, `gadget_rules.cpp`; the corners of walls in
`navmesh_checks.cpp`.
