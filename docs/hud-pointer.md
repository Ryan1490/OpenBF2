# HUD pointer

The retail client moves the in-game HUD pointer (spawn screen, map, commander screen, radio menus)
once per simulation step, so it advances 30 times per second at any frame rate. OpenBF2 moves it once
per rendered frame. The distance per mouse count is the retail one.

`[CHOSEN, not recovered]` Ported from `AndreasLauvhjell/OpenBF2CE`, branch
`base/rf/improvement/smooth-hud-pointer`.

| Console property | Default | Effect |
|---|---|---|
| `openbf2.hud.pointer.perFrame` | 0 | 1: once per frame; 0: once per step, as retail |
| `openbf2.hud.pointer.speed` | 1.0 | Pointer travel per mouse count, 0.05 to 10 |
| `openbf2.hud.pointer.screenPixels` | 0 | 1: at speed 1.0 one mouse count is one screen pixel at any resolution; 0: retail travel |

A mod turns it on with that line in its `openbf2.con` ([mod-functions.md](mod-functions.md)). The environment variable `OPENBF2_HUD_POINTER=1` starts the client with it.

## How it works

The mouse device adds up the X and Y counts of every poll (`IO/Input/MouseFrameCounts.h`), and the
engine polls once per frame. After the input update, `BF2HudManager::movePointerForFrame` converts
them with the same axis scale, sensitivity, inversion and yaw/pitch ratio as the step does. The step
still clamps and publishes the pointer, but no longer applies the mouse to it. The counts are dropped
while the game does not take input (menu, console, movie).

A game controller or keys mapped to the look axes keep moving the pointer once per step, and so does
a platform whose mouse device does not report its counts. Nothing here is sent over the network.

The main menu and the Escape menu are Flash movies with their own pointer and are not affected.
