# Smoke that fills the room it is in

`[CHOSEN, not recovered]`. In the original game smoke is a heap of sprites: it goes through walls, it is as large in a cupboard as in a field, and bots do not see it at all. Here smoke has so many
cubic metres. It goes from where it comes out around the walls, fills the room, and then leaves by the door. What it looks like, what a bot sees and where gas works are one and the same shape.

A mod turns it on with `openbf2.smoke.volume 1` in its `openbf2.con` ([functions of a mod](mod-functions.md)). Without that line smoke is as before.

## The lines

On a `GenericProjectile`, after those of `smoke.radius`, `startDelay`, `growTime`, `duration`, `fadeTime`, `density`, `fromImpact` and `gas` ([retail fixes](retail-fixes.md), "Smoke hides from bots"):

| Line | Default | Meaning |
|---|---|---|
| `smoke.volume <cubic metres>` | half a ball of `smoke.radius` | How much of it there is |
| `smoke.clear <metres>` | 2.5 | How far one sees into its heart: a twentieth of what is behind so much smoke is left |
| `smoke.heat <-1 to 1>` | -0.6 | Cold smoke fills a room, falls out of its windows and runs along the ground, and down the stairs; hot smoke rises and runs along the ceiling, and goes over the roof |
| `smoke.color <r/g/b>` | 0.8/0.8/0.8 | Its colour in full light |
| `smoke.hides <hidden>/<outline>` | 10/40 | Percent that is left of what is behind it. Under the first number nobody sees anything there, under the second no more than an outline. One number alone: nothing between |
| `smoke.blockNames <0/1>` | 1 | The names of enemies go where an outline of them is left |
| `smoke.blockNametags <0/1>` | 0 | Those of one's own side as well |
| `smoke.blockSpotted <0/1>` | 0 | The marks of enemies that somebody has spotted: read, not used yet |
| `smoke.blockLaserTarget <0/1>` | 0 | A laser does not get through it: `TTLaser`, `TSLaserGuided` |
| `smoke.blockHeatTarget <0/1>` | 0 | A missile that seeks heat finds nothing behind it: `TTHeat` |
| `smoke.blockThermal <0/1>` | 0 | Thermal sights do not see through it, those of bots neither |
| `smoke.blockUAV`, `blockScan`, `blockRadar <0/1>` | 0 | The drone, the satellite, a radar: read, not used yet |
| `smoke.holeBlast <seconds>` | 4 | How long a hole stays open that an explosion has torn; 0: none |
| `smoke.holeShot <seconds>` | 0.4 | The same of a round |
| `smoke.gasBlur`, `gasHold <seconds>`, `gasDamage <health a second>` | 4, 2, 0 | With `smoke.gas 1`: what it does to whoever stands in it |

What is guided along a wire or by a camera goes where its gunner aims; he does not see anything either. The sprites that the round has carried so far play on: the modder takes them out of it.

## How it works

- **Walls.** When the round has come to rest, the main thread takes the ground, the water and every face about it that a round does not fly through (collision mesh 0), but for materials that one sees
  through (`Material.isSeeThrough`: leaves, wire) and for whatever moves. A vehicle or a wreck that stands is a wall, too. `Code/BF2/Game/Smoke/SmokeWalls.cpp`
- **What falls or drives off.** When one of these walls is destroyed, comes back or goes, the ways are worked out again from the same place, and what has been held back streams through: up to 0.6 of the whole
  smoke more than there was. What had filled a room stays as thick as it was where it can go no further.
- **Ways.** Another thread cuts 28 by 16 by 28 metres into cells of 25 cm, shuts the way between two of them where a face lies, and finds the shortest way to each cell. An opening of one cell in a wall is
  a seam between two models, not a window. This takes some hundredths of a second, once. `Code/BF2/Game/Smoke/SmokeVolume.cpp`, tested by `Code/Tests/smoke_volume.cpp`
- **The front.** Smoke is wherever the way is shorter than its front has come, and gets thick over four metres behind it: first a veil, then wisps, then all of it. As the front goes on nothing has to be
  worked out again. In the open its outline has heaps of two and four metres, by the cells of the world, in whole numbers: they hide as they are drawn. A closed room that is smaller than the smoke is
  full, and up to twice as thick.
- **On the network.** A server of ours that has `openbf2.smoke.volume 1` says so when a client joins; on any other server, one of EA too, our client shows the effect of the mod and hides no more than it.
  A client of EA on our server sees the effect of the mod.
- **Who comes later.** A server of ours tells a client that joins which smokes there are, where, and since when (36 bytes each, `serverSendRoomSmoke`), and the client lets each run ahead to that moment. It hides
  what it hides for everybody else.
- **Nothing else is sent.** The server and each computer that shows it have the same walls and the same arithmetic, on a grid of the world. A client that has the round some centimetres beside the place on the
  server has at most its edge a cell further.

- **Holes.** A round that flies through leaves a narrow way for a moment, an explosion a ball that closes again. The server and each computer open them by themselves, where they see the round go.
- **The picture.** For each smoke the graphics card fills a block of 128 by 64 by 128 cells, some thirty times a second, one floor beside the other in a picture of 1024 by 1024: how much there is in
  each, torn by noise that rolls out of the source, up and with the wind (`SmokeFill`), and then what light gets there of the sun and of the sky (`SmokeLit`). A ray reads that, with what is finer than the
  cells, at half the size of the picture (`SmokeAlong`). `Code/Shaders/openbf2_smokelook.fxh`; the noise is made once, `Code/BF2/RendDX9/SmokeNoise.h`.

## What is drawn and what hides

The picture tears the smoke into lobes and wisps, the server has no picture. Both start from the same cells and the same share of the edge. Over all its noise the picture leaves 0.70 of whole smoke where
that share is 1, and very nearly the fourth power of the share before that: `thickOf` is that fourth power, and the picture is drawn 1 / 0.70 as thick (`kDrawn`). Where the rule says that nothing is seen, half
of the pixels let less than one percent through and nineteen of twenty less than six. Whoever changes one of the two has to look at the other.

`openbf2.smoke.play <round> [metres | x/y/z]` puts the smoke of a round there, for everybody in the match: in one of this computer, or in the console of a dedicated server, which needs the place.
`openbf2.smoke.log 1` writes a line for each smoke into `OpenBF2.log`, or `OpenBF2_server.log` on a dedicated server, with the sum of its cells: the same sum on both sides is the same smoke. For somebody who came later it says how long the smoke had been out by then. `openbf2.smoke.log 2` writes a file `Smoke_<number>.walls` as well, with every face it has around it.
`openbf2.smoke.watch 1` writes, five times a second, how much is left to see of what is in the middle of the picture, and what the smoke before it blocks (`names`, `laser`, `heat`...).

## What sees it

| Who | How |
|---|---|
| Everybody | `smoke::sight(from, to)`: what is left to see of one point from the other, 1 to 0, through all smoke and what explosions throw up ([effects](effects.md), "What hides"), and whether that is an outline or nothing |
| Bots, turrets, the radar of abilities | `smoke::hides`: nothing is left |
| Gas (`smoke.gas`) | `smoke::gasAt` for bots, `smoke::gasOn` for players: only where there is some |
| Names over the heads of players | `NametagManager::isEnemyInSight`, by event 55 |
| The laser of a designator, a missile that seeks a laser or heat | `LPTargetComp::updateTargetObject`, `GameLogic::findBestTargetObject` |
| Thermal sights | `VisionEngine.cpp`: they see through smoke, but not through one with `blockThermal` |
| Sprites | `smokevolumes::through`: what lies behind the smoke is dimmed by it |
| Direct3D 11 and 12 | `Code/BF2/RendDX9/SmokeVolumes.cpp`, `Code/Shaders/openbf2_smoke.fx`: a march along each ray through its block, in a picture of some five hundred lines whatever the screen has, over that part of it where the smoke can be, with eight lamps or flashes, and its shadow on the ground. Steps begin a little nearer or farther by chance; what that leaves is smoothed among points as deep as each other, and so it goes into the picture |
| Direct3D 9 | the depth buffer cannot be read there. The same block, by the same shader, in up to 16 layers across the view, thin where they are near: each is worked out small, in a tile of one picture, then drawn where it is, and the depth buffer cuts it off at the walls. The depth is the one that the shaders of the mod write, logarithmic or not. As thick, a little less fine, without the shadow on the ground |

The pictures of any other effect stay in the room with `fx.walls` ([effects](effects.md)); it uses the same cells.
