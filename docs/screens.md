# Screens in the world, and the cameras that they show

`[CHOSEN, not recovered]` as a whole. A monitor in a guard room shows what a camera at the gate sees; a panel on a wall shows the tickets; the display of a cockpit shows the camera under the nose.
**Without a line of the mod there is none of it, and it costs nothing.** The original game leaves the lines out.

## A camera

Any object can carry one: a mast, a box on a wall, a vehicle. The lines go into its template.

```
ObjectTemplate.activeSafe SimpleObject wall_camera
ObjectTemplate.camera.add Cam
ObjectTemplate.camera.place 0/0.1/0.25
ObjectTemplate.camera.turn 0/-20/0
ObjectTemplate.camera.field 75
ObjectTemplate.camera.sweep 35 14
```

| Line | |
|---|---|
| `camera.add <name>` | a camera on this object, eight and more if you like; the lines after it are about this one |
| `camera.place <right/up/ahead>` | metres from the middle of the object |
| `camera.turn <right/up/leaning>` | degrees from where the object looks |
| `camera.field <degrees>` | from the left edge of its picture to the right, 60 |
| `camera.sweep <degrees> [seconds]` | to either side of that, there and back in so many seconds |
| `camera.reach <metres>` | as far as it sees, 250 |
| `camera.side any\|own` | own: only for the side that holds the flag beside it |
| `camera.vision day\|night\|thermal\|thermalBlack\|fusion` | how it sees ([visions](visions.md)); warmth as far as `camera.reach` |
| `camera.look <lens> [grain] [lines] [grey]` | what it makes of the picture, 0 to 1 each: `0 0 0 0` is a clear picture |

Many cameras of one kind stand in a level. Each gets a name of its own there, in `StaticObjects.con` or wherever the level places it:

```
Object.create wall_camera
Object.absolutePosition 120/14.5/-80
Object.rotation 135/0/0
Object.cameraName Gate
```

## A screen

```
ObjectTemplate.activeSafe SimpleObject monitor
ObjectTemplate.screen.add Main
ObjectTemplate.screen.place 0/0.42/0.06
ObjectTemplate.screen.size 0.62/0.35
ObjectTemplate.screen.cameras Gate Yard Roof
ObjectTemplate.screen.every 6
```

| Line | |
|---|---|
| `screen.add <name>` | a screen on this object |
| `screen.place <right/up/ahead>`, `screen.turn` | its middle; it looks to where the object looks |
| `screen.size <width/height>` | metres |
| `screen.cameras <name> ...` | which cameras it shows, one after the other. In a level: `Object.screenCameras Gate Yard` |
| `screen.every <seconds>` | from one to the next; the key *Next page of the interface* goes on at once, for who looks at the screen from less than 6 m |
| `screen.layer <layer>` | a layer of the HUD on it, over the camera or alone: below |
| `screen.range <metres>` | from so near it is live, 25; beyond that it keeps its last picture |
| `screen.light <0-4>` | how bright, 1. It shines by itself: it is as bright at night |
| `screen.rate <times>` | pictures in a second, 12 |
| `screen.dots <across> <down>` | 512 288 |

The engine lays the picture a hair before the glass of the model. The model needs nothing for it, no texture and no material.

## With the HUD on it

A layer of the HUD ([hud-extended.md](hud-extended.md)) can be drawn onto such a screen. It is then seen there and no longer over the view.

```
hudBuilder.createLayerNode IngameHud GuardRoom
hudBuilder.setLayerNodeDisplay
hudBuilder.createCameraNode GuardRoom GuardCam 0 0 512 288 "{ScreenCamera}"
hudBuilder.createTextNode GuardRoom GuardText 20 14 300 40
hudBuilder.setTextNodeText "CAM {ScreenNumber}/{ScreenCount}  {ScreenCamera}"
```

`createCameraNode` works on the normal HUD as well: the camera at the back of a tank as a small picture in a corner. A camera of the vehicle that he sits in goes before one of the level with the same name.

A camera may sit on any part of a vehicle and moves with it. On the barrel of the gun it is what the gunner sees, for a commander who sits beside him:

```
ObjectTemplate.activeSafe GenericFireArm my_tank_barrel
ObjectTemplate.camera.add Gunner
ObjectTemplate.camera.place 0.4/0.3/1.2
ObjectTemplate.camera.field 25
ObjectTemplate.camera.vision thermal
hudBuilder.createCameraNode IngameHud GunnerView 20 300 240 135 "Gunner"
hudBuilder.setNodeShowIf "InVehicle && VehicleSeat != 2"
```

| Variable | |
|---|---|
| `ScreenShow` | a live screen is before him |
| `ScreenCamera` | the name of the camera that it shows |
| `ScreenNumber`, `ScreenCount` | which of its cameras, and how many there are |
| `ScreenSignal` | 0: lost, to 100 |

For one display among several in the texture of a cockpit there is `setLayerNodeScreen` with `setLayerNodeZone`: [hud-extended.md](hud-extended.md#on-a-screen-in-the-world).

## What happens in a match

- A camera or a monitor with armour can be destroyed: *no signal*, nothing but noise. Repaired, it works again. The object needs what every
  object with armour needs, or the players of a server are not told that it broke:

  ```
  ObjectTemplate.create DestroyableObject wall_camera
  ObjectTemplate.setNetworkableInfo BasicInfo
  ObjectTemplate.createComponent Armor
  ObjectTemplate.armor.maxHitPoints 60
  ObjectTemplate.armor.hitPoints 60
  ObjectTemplate.armor.wreckHitPoints 1000
  ObjectTemplate.armor.timeToStayAsWreck -1
  ObjectTemplate.armor.canBeRepairedWhenWreck 1
  ObjectTemplate.armor.canBeDestroyed 0
  ```

  A level places it like any other object, with `Object.cameraName` behind it. The game takes such objects away while it loads and puts its own there;
  the names go with them. The class has to be `DestroyableObject`: a level may not place a `SimpleObject` with network info, the game ends with
  *Networkable objects can't be created at this stage*.
- A jammer of the other side ([command-assets.md](command-assets.md)) leaves little of the picture.
- **The server decides.** A client asks for one camera at a time; it gets it when the player stands before a screen that shows it and his side may use it, and only for as long, whether his client says that he has gone or not. The server then sends him what moves around that camera, as if
  he stood there, and stops when he walks away. Nothing else about the enemy goes over the network.
- On a server that does not know this, one of the original game for example, the screens show noise. Layers of the HUD without a camera work there.
- The player's own weapon is never in the picture of a camera, and neither is he himself.

## What it costs

One small picture of the world is drawn at the most for each picture of the game, and only for a screen that is near, before him and in his view; no more than three at once are live. It has no grass and no shadows of
things that move. Measured on a Ryzen 7 with 60 bots on Dalian Plant: 0.4 to 0.7 ms of the processor for one. *Options, Interface, Screens in the world*: live, half as often, or a picture every five seconds; the preset
*Low* stands on the last.

## In the code

`Game/Cameras/CameraBook` reads the lines and does the sums (`Code/Tests/camera_book.cpp`). `CameraEngine` finds what stands in the level, chooses, asks the server and answers it. `RendMisc/SecondView.h` is what the
renderer is told; `rendererDrawSecond` in `RendDX9/BF2Render.cpp` draws the second view, in the order of the frame itself, and `RendDX9/SecondView.cpp` the screens. `ServerConnection::getRelevantAround` sends what is
around a camera. The look of a camera and of a screen is in `openbf2_hud.fx` (`HudFeed`, `HudDisplay`), which a mod can replace.
