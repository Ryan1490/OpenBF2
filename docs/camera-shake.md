# Shaking of the view

`[CHOSEN, not recovered]` as a whole. The code is in `Code/BF2/Game/Feel`; the rules without the engine are tested by `Code/Tests/shake_rules.cpp`.

In Battlefield 2 one shaking stands for everything that bursts: it comes out of `explosionForce` and the damage by five `vars.Set explosion-camshake-*`, tilts the view to one side
and the other, and cannot be set for one round alone. Here whatever shakes says so itself, and whoever feels it says how much.

`openbf2.feel.shake 1` in `openbf2.con` turns it on ([mod-functions.md](mod-functions.md)). Without that line, and for everything without a component, the game is as it was.

## Components

Each belongs into the `.con` or `.tweak` of its template, behind `ObjectTemplate.createComponent <name>`. A line that is wrong changes nothing and is told in `OpenBF2.log`.
`active 0` is as if the component were not there: the original shaking is back. For something that shall not shake at all: `active 1` and `power 0`.

### CameraShakeComp

On a weapon it counts when the weapon is fired, on a round or a vehicle when it bursts. A cannon and its shell are two templates, and so are two things to set.

| `ObjectTemplate.cameraShake.` | Standard | |
|---|---|---|
| `active` | 1 | 0, 1 |
| `power` | 0 | How strong it is where it happens. 60 is a tank shell, 120 a large bomb |
| `radius` | 0 50 | Metres with all of its power, and metres from which on there is nothing |
| `time` | 0.25 | Seconds of the shock; what is left of it fades behind |
| `axes` | 1 1 0.6 | How much of it is roll, to the side, up and down |
| `wreck` | 1 | 0 to 10. Of a vehicle: the share of `power` that is left when its wreck bursts, too. 0: that one is not felt |

What has this component has nothing to do with the shaking, the blur and the ringing of the original any more. `explosionForce` still pushes, and the damage stays what it is.

- **A cannon** in the original kicks the camera (`recoil.cameraRecoilSize`), and with a `recoil.recoilForce` above 5 it rings in the ears of whoever stands by. Both are left out for a weapon
  with this component. `recoilForce` still pushes the vehicle. The camera of a bot goes on being kicked, for it aims with it, and does so at a server.
- **A vehicle bursts twice**: when it becomes a wreck, and when the wreck has lost its `wreckHitPoints` or its time is over. The game calls both by the same name; `wreck` tells them apart.

### VehicleShakeComp

| `ObjectTemplate.vehicleShake.` | Standard | |
|---|---|---|
| `active` | 1 | 0, 1 |
| `power` | 0 | 6 is a tank, 18 a jet |
| `radius` | 0 50 | As above; it falls with the square |
| `speed` | 1 12 | Metres a second from which on it shakes, and with all of its power. `60 140` for a jet: none of it on the ground |
| `frequency` | 10 | Of the shaking, in a second |

The strongest vehicle counts, not their sum. One's own never does.

### CameraResponseComp

On a soldier, a vehicle or one of its seats.

| `ObjectTemplate.cameraResponse.` | Standard | |
|---|---|---|
| `active` | 1 | 0, 1 |
| `threshold` | 0 | Power that has to arrive before anything is felt. What is beyond it counts |
| `hitThreshold` | 0 | The same for what bursts on the vehicle itself |
| `explosion`, `fire`, `vehicle` | 1 | How much of each is felt |

The seat goes before the vehicle. A seat with `isOpenVehicle 1` has no armour around it: without a component of its own it feels what the soldier feels. Without any component a soldier
and an open seat feel everything, a closed one a fifth of it, as in the original.

```
rem a shell
ObjectTemplate.activeSafe GenericProjectile tnk_120_heat_r
ObjectTemplate.createComponent CameraShakeComp
ObjectTemplate.cameraShake.power 60
ObjectTemplate.cameraShake.radius 6 45

rem a tank that bursts, and its wreck
ObjectTemplate.activeSafe PlayerControlObject us_tnk_m1a2
ObjectTemplate.createComponent CameraShakeComp
ObjectTemplate.cameraShake.power 90
ObjectTemplate.cameraShake.radius 8 70
ObjectTemplate.cameraShake.wreck 0.4

rem a tank: neither a grenade nor a rocket beside it, a shell a little, a bomb well
ObjectTemplate.activeSafe PlayerControlObject us_tnk_m1a2
ObjectTemplate.createComponent CameraResponseComp
ObjectTemplate.cameraResponse.threshold 40
ObjectTemplate.cameraResponse.hitThreshold 15
```

## How much it is

`power × what is left at that distance`, less the threshold, times the share of whoever feels it, times 0.085 degrees. Everything that shakes at once is added and never gets beyond 14
degrees. It begins when the sound of it arrives (`TimedSound.h`): at once within 40 m for a blast, then at 343 m a second.

A shock throws the head away from where it came from, shakes irregularly on three axes and leaves a slow rest. The chances in it are its own, so the game's row of them stays as it was.

## What it never touches

- **Aiming.** The view is turned in `BF2Render::render`, after everything else has moved it, and not in `Camera::getTransformation`: weapons of vehicles, the ear and the bots read that one.
- **What is marked.** Names, flags and whatever a HUD anchors in the world are placed with the turned view.
- **A sight.** Sideways and upwards it becomes smaller by as much as the sight magnifies. A roll looks the same through a sight, and stays.
- **Any other view.** From outside, of the dead, of a commander, of a mate, in a recording and on screens in the world there is none.

## Commands

| | |
|---|---|
| `openbf2.view.shake` | 0 to 100, for the player: Options, Game. 100 is what the mod says |
| `openbf2.feel.workshop` | 1: in a match on this computer Options, Game has the numbers of everything that has shaken the view since the level began, as sliders that play it behind the page, and writes what was changed to `Documents\Battlefield 2\OpenBF2_shakes.con`. Off by itself, for whoever makes a mod (`Menu/Modern/ModernMenuShake.cpp`) |
| `openbf2.feel.try <power> [metres] [seconds]` | A blast without one, on the console of a client |
| `BF2_SHAKE_LOG=<file>` in the environment | What burst, was fired or went by, how far off, how much of it was felt, and every picture that was turned, as a table. At a server: for each blast at a vehicle with players, whether one of them is spared the number of the original game or told it |

`ObjectTemplate.activeSafe ...` and the lines above work on the console of a match on this computer, too, and count from the next shock on.

## Net

Nothing is sent. The client and the server announce `CAP_SHAKE` ([OpenBF2Channel.h](../Code/BF2/Game/Common/OpenBF2Channel.h)).

| | |
|---|---|
| Our client, our server | As the mod says. The server leaves out the number that the original sends to who sits in a vehicle that was hit |
| Our client, a server of EA or one that has it off | The original shaking |
| A client of EA, our server | The original shaking, the number included. It does not know the components, attaches nothing and leaves their lines out |
