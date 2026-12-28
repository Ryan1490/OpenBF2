# Visions: night, warmth, and both

`[CHOSEN, not recovered]` as a whole. A weapon, a seat of a vehicle or a soldier can see in several ways, each on a key of its own. **Without a line of the mod there is none of it.** The night vision goggles of Special
Forces (`ObjectTemplate.isNightVision`) stay as they are.

## Declare them

The lines go into the template of what one looks through: the weapon, the seat (its `PlayerControlObject`), or the whole vehicle for all its seats. A seat with lines of its own has only those: `ObjectTemplate.vision.add day` alone in the template of a passenger's seat leaves him his own eyes, for
in `thermalBlack` a dark cabin turns nearly white.

```
ObjectTemplate.activeSafe PlayerControlObject m1a2_gunner_seat
ObjectTemplate.vision.add day
ObjectTemplate.vision.add night PIVision2
ObjectTemplate.vision.add thermal PIVision3
ObjectTemplate.vision.add thermalBlack PIVision4
ObjectTemplate.vision.add fusion PIVision5
ObjectTemplate.vision.transition iris 0.5
ObjectTemplate.vision.range 1200
```

| Line | |
|---|---|
| `vision.add <kind> [PIVision1-9]` | `day`, `night` (amplified light), `thermal` (warm is white), `thermalBlack` (warm is black), `fusion` (night with the warmth over it). The first one is what it begins with |
| `vision.transition cut\|fade\|iris\|blur [seconds]` | how one goes over into the next |
| `vision.range <metres>` | at which warmth is lost, 900 |
| `vision.battery <seconds> [seconds to charge]` | without the line it never runs out |
| `vision.throughSmoke 0\|1` | 1: smoke does not hide what is warm |
| `vision.zoomOnly 0\|1` | 1: only while he looks through the sight |
| `vision.sound <name>` | at each change |

The player chooses his keys under *Options, Interface*: *Vision 1* to *Vision 9* as far as the mod uses them, and *Next vision*. The same key again goes back to the first. Each weapon and each seat keeps what it was set to.

**A wheel.** Held for a moment, the key of the next vision opens a wheel: the mouse points, letting go chooses. A short press takes the next one, also when a slow frame has just opened the wheel; let go after half a second with nothing pointed at, nothing changes. The HUD of the mod draws it, with a part that shows while `VisionWheel` is true
(`HudExamples.con`, number 8). Without such a part the key goes to the next one at once.

## What is warm

Nothing, until the mod says so. Two lines in `openbf2.con` do for all soldiers and vehicles; a template can have its own.

```
openbf2.vision.bodies 0.85
openbf2.vision.vehicles 0.8
```

| Line of a template | |
|---|---|
| `heat.body <0-1>` | all of it, always |
| `heat.wreck <0-1>` | once it is destroyed |
| `heat.engine <0-1> [right/up/ahead] [metres]` | where its engine is and how wide: warm while somebody drives, and for some time after |
| `heat.barrel <0-1> [right/up/ahead] [metres]` | where its gun is: each shot warms it |
| `heat.time <warm> <cold>` | seconds until the engine is warm, and cold again: 20 150 |

A vehicle whose engine has never run is hardly seen. Fire is warm by itself.

## Infrared: lamps, lasers and beacons for goggles alone

Whoever sees by amplified light (`night`, `fusion`, or the goggles of Special Forces) sees infrared light as well. Nobody else does; and an enemy with goggles sees who has turned it on.

```
AccessoryTemplate.laser 0/0.01/0.04 1/1/1 300 infrared
WeaponTemplate.lamp usrif_m4 0.02/0.05/0.3 1/1/1 60 30 infrared
ObjectTemplate.infrared.beacon 0/0.35/-0.1 1.5 400
```

The first two are the lasers and lamps of [the accessories](accessories.md#lasers-and-lamps) with one more word at the end. `infrared.beacon <right/up/ahead> [seconds] [metres]` puts a small lamp on any object: a soldier, a vehicle, a
thing that is thrown or lies in the level. It flashes once in so many seconds, or shines all the time with 0. An object can have four.

## A dark level, for bots

By day a bot sees as far as its view reaches. `openbf2.vision.darkness 80` in the `Init.con` of a level that is dark makes that 80 metres, for bots without a device for the night. With `night` or `fusion` on its weapon or seat it sees as ever,
with `thermal` alone as far as `vision.range`. Who has a lamp or a laser on is seen from further away, infrared ones by who has goggles. Of a
shot out of the dark he hears where it comes from, more or less ([bot-brain.md](bot-brain.md#what-they-hear)); the man he does not see.

## For the HUD

`VisionShow`, `VisionMode` (0 day, 1 night, 2 thermal, 3 thermal with warm black, 4 both), `VisionBattery` (0 to 100), `VisionRange`, for the wheel `VisionWheel`, `VisionPointed` and the list `Visions` (`Vision1Kind`, `Vision1Key`, `Vision1On`, `Vision1Pointed`), and the event `VisionChanged`: a frame, a scale and a sound for each. The vision itself
is not the HUD's: it is an advantage, and so it belongs to the thing that gives it.

## In a match

- A grenade that blinds does it from as far as with the goggles of the game (`detonation.flashbangRadiusWithNightVision`) while he sees by amplified light.
- Bots with `throughSmoke` see and shoot through smoke as far as `vision.range`, as a player does.
- A jammer of the other side fills the picture with noise.
- On a server of the original game there are no visions but the goggles of the game.
- What is behind a wall or a hill stays hidden: warmth is drawn against the depth of the scene.

## In the code

`Game/Vision/VisionBook` reads the lines and does the sums (`Code/Tests/vision_book.cpp`); `VisionEngine` knows what he looks through and what is warm. The renderer (`RendDX9/Vision.cpp`, `openbf2_vision.fx`, which a mod
can replace) draws each warm thing once more onto a picture of its own, against the depth of the scene (`Geom/HeatDraw.h`), by the same sums as the shaders of the mod and then three millimetres to five centimetres nearer to the eye, so that nothing of it is lost to rounding and nobody shines through a wall (`Code/Tests/heat_depth.cmd`), and turns the finished picture into the one that he sees. It uses no shader of the mod and
reads no depth buffer, so Direct3D 9 and DirectX 12 show the same.
