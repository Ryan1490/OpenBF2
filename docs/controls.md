# Keys and mouse of the local player

What a key means on foot, and where the mouse is read. `[CHOSEN, not recovered]` Windows client only. Every option has the
retail behaviour one step away; the options page ([Graphics settings](graphics-settings.md)) shows them under Controls, and
a mod or the console can set them.

| Command | Default | Meaning |
|---|---|---|
| `openbf2.controls.parachuteOnJump 0/1` | 0 | in a fall the jump key opens the parachute; 0 is retail |
| `openbf2.controls.holdToAim 0/1` | 0 | aiming lasts as long as the key is held; 0 is retail, each press changes it |
| `openbf2.controls.crouchToggle 0/1` | 0 | one press crouches until the next one, a jump or lying down |
| `openbf2.controls.sprintToggle 0/1` | 0 | one press sprints until the soldier stops, lies down, crouches, fires or aims |
| `openbf2.controls.aimSpeed <0.1..5>` | 1 | speed of the mouse while aiming, on top of the weapon's own `zoom.mouseSpeedMod` |
| `openbf2.controls.rawMouse 0/1` | 0 | Windows' raw input in place of DirectInput; can change in a game |
| `openbf2.controls.windowsKey 0/1` | 0 | in a window and in a borderless one the Windows key works; 0 is retail, which blocks it in every mode |

| `openbf2.view.soldier`, `.land`, `.sea`, `.plane`, `.helicopter` `<0.6..1>` | 1 | how much of the mod's own field of view is seen, on foot and on every seat of such a vehicle. Never more than the mod gives, and what a sight magnifies stays as it is |
| `openbf2.view.free <0.6..1>` | 1 | the same for the free camera of the dead |
| `openbf2.view.freePace <0.1..10>`, `openbf2.view.freeLook <0.1..5>` | 1 | how fast that camera flies and turns |

The camera of the dead has three paces, by keys that a server is told of. Another pace is made of these keys and of how far the stick is pushed
(`viewfield::flight`), so that any server moves its own copy of the camera alike.

## How the keys work

`GameClient::sampleLocalInput` takes one tick of input, predicts it and sends it; in a game of this computer
`GameServer::processLocalPlayersInputs` does so. `Game/GameClient/InputComfort.cpp` rewrites that tick first, so prediction and server see the same keys, and only keys that a hand could press. An original
server needs nothing.

- **Parachute.** The parachute is the weapon of slot 9 in every kit (`ParachuteLauncher`). The jump key also presses that
  slot's key while the launcher itself says that a parachute may open: a fall of at least 10 m/s, two metres of air below
  (`SpawnObjectFireComp::isSelectable`). The press that began the jump does not count. A mod with another weapon in slot 9 is
  left alone: the projectile must be a `Parachute`.
- **Aiming.** The game changes the aim at each press of the key, on both sides of the network: from his own view to each magnification in turn, and
  back. With `holdToAim` the weapon is where the key says, whatever took it away from there: a reload, the bolt after a shot, another weapon while the key
  is down. The state is read back from the weapon, never assumed, and a weapon that hears no key just now (it comes up, is loaded, has its bolt worked:
  `GenericFireArm::busy`) is asked again once it does. In a game of this computer that is done to the weapon itself, on somebody else's server with presses, at most five.
  Weapons with two magnifications (6 of the 203 in AIX that zoom) begin with the first one; the key to sprint changes to the other while he aims.
- **Giving up.** Who lies there and waits for a medic holds the key to jump for 0.8 seconds. That entry of `Controls.con` is one that is heard once for each press, so the key itself
  is asked how long it is down (`ControlMap::triggerHeld`).
- **Mouse.** `aimSpeed` multiplies the counts before they are sent.

## The free camera

Who is dead flies about with it (*Free camera* on the page of the spawn), where the server allows it, and so does who has not come in yet: he can look at the level before his first life. The keys that move him fly it, jump and crouch go up and down, and the server moves its own copy alike. What comes on top is
for this computer to do, and none of it asks the server for anything new:

| | |
|---|---|
| wheel | a quarter faster or slower for each notch, from a twentieth to ten times (`viewfield::roll`), beginning with `openbf2.view.freePace` |
| button to aim, held | a narrower picture; the wheel then says how narrow. The mouse turns as much slower |
| `G` | the camera starts, stops and turns softly |
| `H` | all that is drawn over the picture goes away, and comes back: the HUD, the names, and this line |

The two letters are `roam.glide` and `roam.hide` of `contents.con`. A line at the bottom of the picture has all of them. The screen of his death, which retail leaves there, is not drawn while he flies,
nor is the warning of the badly hurt, for which a mod may show blood: what he had left when he died went on as that.

The small map goes along: his arrow is where the camera is, and points to where it looks. Retail turns the map of whoever is dead to the middle of the level, and has nobody on it. The key that opens the page of the squad
brings him back into the air when it is pressed again; on that page he is where the camera waits.

## Raw mouse

Retail reads the mouse through a DirectInput buffer of 128 events and drops a whole poll when it overflows, which a mouse of
1000 Hz and more can do in one slow frame. `IO/Input/RawMouse.cpp` turns `WM_INPUT` reports into the same events, so sensitivity,
inversion and the control maps are untouched. If Windows refuses, the player stays on DirectInput. While
`BF2_INPUT_SCRIPT` runs, the script is the mouse.

## The Windows key

Retail reads the keyboard with `DISCL_NOWINKEY`, in a window as well as in full screen. In a window that covers the monitor that key is the way to the
desktop, so it works there; in full screen it stays blocked (`IO/Input/KeyboardDevice.cpp`).

## Origin

The toggle of the crouch key (`1fe1f0f72`) and the raw mouse (`0b8434853`) come from BF2CE (`AndreasLauvhjell/OpenBF2CE`, GPL-3.0).
Its `+rawMouse 1` is `openbf2.controls.rawMouse 1` here, since the option can change in a game.
