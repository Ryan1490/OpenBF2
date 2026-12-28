# Smoke that fills the room it is in

`[CHOSEN, not recovered]`. In the original game smoke is a heap of sprites: it goes through walls, it is as large in a cupboard as in a field, and bots do not see it at all. Here smoke has so many
cubic metres. It goes from where it comes out around the walls, fills the room, and then leaves by the door. What it looks like, what a bot sees and where gas works are one and the same shape.

A mod turns it on with `openbf2.smoke.volume 1` in its `openbf2.con` ([functions of a mod](mod-functions.md)). Without that line smoke is as before.

## The lines

On a `GenericProjectile`, after those of `smoke.radius`, `startDelay`, `growTime`, `duration`, `fadeTime`, `density`, `fromImpact` and `gas` ([retail fixes](retail-fixes.md), "Smoke hides from bots"):

| Line | Default | Meaning |
|---|---|---|
| `smoke.volume <cubic metres>` | half a ball of `smoke.radius` | How much of it there is |
| `smoke.clear <metres>` | 2.5 | How far one sees into it: a twentieth of what is behind so much smoke is left |
| `smoke.heat <-1 to 1>` | -0.3 | Cold smoke runs along the floor and down the stairs, hot smoke rises and runs along the ceiling |
| `smoke.color <r/g/b>` | 0.8/0.8/0.8 | Its colour in full light |
| `smoke.blocks <words>` | `names` | What it stops besides eyes: `names` (of enemies, and their marks), `laser`, `lock`, `heat`. With `/` between them; `none` |
| `smoke.holeBlast <seconds>` | 4 | How long a hole stays open that an explosion has torn; 0: none |
| `smoke.holeShot <seconds>` | 0.4 | The same of a round |
| `smoke.insteadOf <effect>` | | The effect of sprites that is not shown where this smoke is; its sounds stay. Several lines add up |

## How it works

- **Walls.** When the round has come to rest, the main thread takes the ground, the water and every face about it that a round does not fly through (collision mesh 0), but for materials that one sees
  through (`Material.isSeeThrough`: leaves, wire) and for whatever moves. `Code/BF2/Game/Smoke/SmokeWalls.cpp`
- **Ways.** Another thread cuts 28 by 16 by 28 metres into cells of 25 cm, shuts the way between two of them where a face lies, and finds the shortest way to each cell. An opening of one cell in a wall is
  a seam between two models, not a window. This takes some hundredths of a second, once. `Code/BF2/Game/Smoke/SmokeVolume.cpp`, tested by `Code/Tests/smoke_volume.cpp`
- **The front.** Smoke is wherever the way is shorter than its front has come, and gets thick over 1.2 m behind it. As the front goes on nothing has to be worked out again. A closed room that is smaller
  than the smoke is full, and up to twice as thick.
- **On the network.** A server of ours that has `openbf2.smoke.volume 1` says so when a client joins; on any other server, one of EA too, our client shows the effect of the mod and hides no more than it.
  A client of EA on our server sees the effect of the mod.
- **Nothing else is sent.** The server and each computer that shows it have the same walls and the same arithmetic, on a grid of the world. A client that has the round some centimetres beside the place on the
  server has at most its edge a cell further.

- **Holes.** A round that flies through leaves a narrow way for a moment, an explosion a ball that closes again. The server and each computer open them by themselves, where they see the round go.
- **Light.** Whenever the front, a hole or the sun has moved enough, a thread works out what the smoke leaves of the sun and of the sky in cells of half a metre (`SmokeLight.cpp`, some 2 ms). A pixel
  reads that once instead of following two more rays; the heaps carry how much higher they are towards the sun (`SmokeVolumes.cpp`, `heap`), so each has a bright and a dark side without another look.

`openbf2.smoke.play <round> [metres | x/y/z]` puts the smoke of a round there, in a match of this computer.
`openbf2.smoke.log 1` writes a line for each smoke into `OpenBF2.log`, or `OpenBF2_server.log` on a dedicated server, with the sum of its cells: the same sum on both sides is the same smoke.

## What sees it

| Who | How |
|---|---|
| Bots, turrets, the radar of abilities | `smoke::hides`: metres of smoke on the way, by the same cells |
| Gas (`smoke.gas`) | `smoke::gasAt` for bots, `smoke::gasOn` for players: only where there is some, with the blur and the damage of the gas effect that it stands for |
| Names over the heads of enemies (`names`) | `NametagManager`, by event 55 |
| The laser of a designator, a locked missile and its guidance along a wire (`laser`, `lock`) | `LPTargetComp::updateTargetObject`, `GameLogic::findBestTargetObject` |
| Thermal sights (`heat`) | `VisionEngine.cpp`: they see through smoke, but not through this one |
| Sprites | `smokevolumes::through`: what lies behind the smoke is dimmed by it |
| Direct3D 11 and 12 | `Code/BF2/RendDX9/SmokeVolumes.cpp`, `Code/Shaders/openbf2_smoke.fx`: a march along each ray at half the size, over that part of the picture where the smoke can be, with the sun and its shadows, the sky as far as it comes in, eight lamps or flashes, and its shadow on the ground |
| Direct3D 9 | the depth buffer cannot be read there. The same volume, by the same shader, in up to 24 slices across the view, which the depth buffer cuts off at the walls: as thick, a little less fine, without the shadow on the ground |

What only looks well, the billows and the light, makes it neither larger nor thinner on the whole.

The pictures of any other effect stay in the room with `fx.walls` ([effects](effects.md)); it uses the same cells.
