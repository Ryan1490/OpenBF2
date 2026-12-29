# Lamps, flashes and the light that comes back

`[CHOSEN, not recovered]` With Direct3D 12 alone. Four functions of the mod, all off unless its `openbf2.con` says so:

| Line | What it does |
|---|---|
| `openbf2.lamps.many 1` | Every lamp, flash and fire lights what is about it, as many as there are, and walls hold it back |
| `openbf2.lamps.shots 6` | With `lamps.many`: a shot lights so many metres when the flame of its weapon has no lamp. Of the effects on a weapon, one with `muzz` in its name counts, and not one with `silenc` |
| `openbf2.lamps.fires 10` | With `lamps.many`: a fire that goes on lights so many metres when its effect has no lamp: on a wreck, on an aircraft that falls, on the ground of a level. Known by `fire`, `flame` or `burning` in the name of the effect; it flickers |
| `openbf2.lamps.bounce 1` | Walls and ground throw back the light that they get, in their colour. A house without a light map is darker inside |

With Direct3D 9 the lamps are those of the original game, and the light maps say the rest. Nothing of this reaches the server: it is only drawn.

## Lamps

The original draws each mesh once more for each of its three nearest lamps, and lets the flash of an explosion go out after two pictures: a seventieth of a second, that nobody sees.

- **One list.** With each picture `Geom/Lamps/Lamps.cpp` takes all lamps that are on (`LightManager::getLightsByMask`), 255 at most, and writes them into a buffer that every shader of the engine may read
  (`CardPrograms.h`, `shareWithDraws`: registers t16 and up). Three grids of 32 by 16 by 32 cells about the camera, of 4, 16 and 64 metres, say which of them reach a place, so a surface asks only those.
- **The shaders.** `Code/Shaders/openbf2_lamps.hlsl` has the function `bf2_lamps`. What an effect of Direct3D 9 is made of has no words for such buffers, so the layer puts that text in front of each shader that
  calls it (`setSharedText`); the effect only says what the function looks like (`openbf2_lamps.fxh`). `OPENBF2_LAMPS` is a number that changes with the text. It is missing where there are none, and the
  passes of the original go on there.
- **The same light.** A lamp of the level fades as it did (`PointFalloff`), and lights whom it lit: what has a light map gets the ones that move, `isDynamic`, for the others are in the map already.
- **By day.** The picture has no exposure of its own. What burns for a moment, flashes, tracers and the fires that the engine finds, is shown as bright beside the light of the day as an eye that is used to that sees it: all of it on a clear night, a third at noon, by `LightManager.sunColor` and `skyColor`. The lamps of the mod are as bright as it says.
- **Flashes.** A light with `affectingType 1` goes out by itself. Here it burns down in the time that a muzzle or a ball of fire needs (27 ms for 2.5 m, 0.13 s from 20 m on), from white to red, reaches
  further, and fades with the square of the distance.
- **Walls.** A small picture for each lamp, 128 by 128 ways, says how far it sees in each of them (`openbf2_lampwalls.hlsl`). 64 lamps have one, and it is made anew when the lamp moves or the walls do. The
  first 0.6 m about a lamp of the level do not count: it hangs in its own housing.

## Soldiers and vehicles

What moves holds a lamp back, too. For eight lamps, the brightest ones within 70 m of the eye in whose light something stands, a second picture of 256 by 256 ways says how far each sees past soldiers and
vehicles (`openbf2_lampmovers.hlsl`), made anew with each picture of the game.

- **A soldier** is the capsules of his bones, those that a round hits, as others see him: `Skeleton::collisionCapsules`. **A vehicle** is the faces of its collision that a round meets, part by part, so a turret
  turns its shadow with it. Three shapes at most are made ready for one picture of the game; they stay on the card.
- A lamp throws no shadow of what carries it: the headlights of a car, the flame of a rifle, the light of a tracer.
- `Game/Lamps/MoverShapes.cpp` answers the renderer (48 of them, 256 parts), `Geom/Lamps/Movers.cpp` puts them on the card.

## Water and smoke of the original

Water takes the light of the lamps as it takes that of the sun: it shines back towards whoever looks. The sprites of the original's effects are lit where they are; those that burn by themselves are not.

## The walls about the player

`Geom/Lamps/LevelTree.cpp` keeps what stands within 220 m of the camera as a tree of boxes on the graphics card (`FaceTree.cpp`), and `openbf2_lamptrace.hlsl` follows a line through it. The faces are those of the collision
that a round meets, and the ground every four metres. The game gives them a few at a time, half a millisecond with each picture (`Game/Lamps/LevelFaces.cpp`); a thread builds the tree; it goes to the card in
parts of a megabyte. It is made anew when the camera has gone 60 m, and three seconds after something that stands still has come or gone. Panes, leaves and wire let light through. A face has the colour of its
material by its name, and the ground that of the map.

## Light that comes back

Some twenty thousand probes about the camera (24 by 12 by 24, two, six and eighteen metres apart) know what light comes from each side, and how much of the sky (`openbf2_probes.hlsl`, after
[RTXGI](https://jcgt.org/published/0008/02/01/), Majercik and others, 2019). With each picture 1152 of them send out 64 lines each. What a line meets gives back what the sun, the sky, the lamps that burn on and the probes
of before give to it, so light goes from wall to wall. A probe behind a wall counts for nothing: it does not see as far as the surface is away. All of the near ones have had their turn after twelve pictures.

- **Sky** counts from ten metres on, as in the light maps of the game: a higher ceiling does not darken.
- **As dark as with Direct3D 9.** Whoever stands in a dark room must not be easier to see with one renderer than with the other. So the light that comes back changes the colour and the side that a room is lit from, and makes it
  brighter by no more than `openbf2.lamps.brighter` times (1.25) under the open sky, and `openbf2.lamps.brighterInside` times (1.03) under a roof: the probes say how much of the sky is straight above.
- **Without a light map** a house takes the sky from the probes. With one it keeps that of the map, which is finer.

## Commands

| Command | Values | |
|---|---|---|
| `openbf2.lamps.enabled` | 0, 1 | The player wants many lamps |
| `openbf2.lamps.walls` | 0, 1 | Walls hold them back |
| `openbf2.lamps.movers` | 0, 1 | Soldiers and vehicles hold them back |
| `openbf2.lamps.flash`, `.reach` | 0 to 10, 0.1 to 4 | How strong flashes are, how far they go |
| `openbf2.lamps.round` | 0 to 4 | How much of the light that comes back is shown |
| `openbf2.lamps.dynamic` | 0, 1 | 1: no light map counts. Probes say how much of the sky a place sees, and the lamps of the level are worked out as all others |
| `openbf2.lamps.brighter`, `.brighterInside` | 1 to 100 | How many times brighter it may make a surface, under the open sky and under a roof |
| `openbf2.lamps.night` | 0, 1 | To try them by: the level as if it had no sun, on this computer alone. Bots see as they did. 0: as it was |
| `openbf2.lamps.log` | 0, 1 | A line a second in stderr: lamps, flashes, faces, probes |

## Not there

The sky does not take the light of the lamps. A soldier farther than 70 m from the eye throws no shadow in it. A level of the night (`<isnightmap>`) keeps the shaders of the original.
