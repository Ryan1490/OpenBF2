# More for the HUD of a mod

**Status: [CHOSEN, not recovered].** Not in Battlefield 2 1.50. All of it is in `Code/BF2/Menu/HudExtended`, with a line here and there in the recovered files.

The HUD of Battlefield 2 is written in `.con` files with `hudBuilder`. OpenBF2 keeps every one of those lines as it was and adds others: numbers that are worked out, places that
hold on every screen, movement, rings and lines, sharp letters, pieces that are written once and used many times, disturbed pictures, and a HUD on the displays of a cockpit.

A mod without one of these lines has its HUD as before, to the dot, and nothing here is worked out for it. A mod takes over what it likes, one part at a time: every new line
is about a part of the HUD, and it does not matter whether that part is ten years old.

## The first lines

```
var v_hud = 0
hudBuilder.hasVariable HudExtended -> v_hud
if v_hud == 1

hudBuilder.createColor Warning 1 0.35 0.3
hudBuilder.createVariable AmmoLow bool
hudBuilder.setVariableFrom AmmoLow "WeaponRounds >= 0 && WeaponRounds < WeaponMagazine * 0.25"

hudBuilder.createTextNode IngameHud Ammo 20 20 120 30
hudBuilder.setNodeAnchor right bottom
hudBuilder.setTextNodeFont Fonts/MyFont.ttf 22
hudBuilder.setTextNodeText "{WeaponRounds} / {WeaponMagazines}"
hudBuilder.setNodeValue Color "AmmoLow ? Warning : White"
hudBuilder.setNodeEase Color 0.2

endIf
```

The `if` lets the same files work in Battlefield 2 1.50, which has no such variable and skips what lies between. A file that only OpenBF2 reads can do without.

A line is about the part that the last `create...` line has made, or that `hudBuilder.setActiveObject <parent> <name>` has chosen, as always.

**Mistakes do not end the game any more.** A name that does not exist, a word that should be a number, a part that is there twice: the line is left out, the game goes on, and
`OpenBF2.log` says in which file and line it is, what is wrong and what was probably meant ([mod-functions.md](mod-functions.md#openbf2log)):

```
! HUD: Menu/HUD/HudSetup/Mine.con(14): hudBuilder.setNodeValue: "PrimaryAmo * 2": there is no variable "PrimaryAmo"; is it "PrimaryAmmo"?
```

## Calculations

Wherever a line wants a *calculation*, it is one word in quotes with names, numbers and signs in it:

| | |
|---|---|
| `+ - * / %` | as one writes them; a division by 0 is 0 |
| `< <= > >= == !=` | 1 when it is so, 0 when not |
| `&& \|\| !` | and, or, not |
| `a ? b : c` | b when a is so, else c |
| `( )` | first |

A name is any variable of the HUD, in capitals or not: those of Battlefield 2 that `hudBuilder.setNodeShowVariable`, `setBarNodeValueVariable` and the like have always known, the
new ones below, and those of the mod. The name of a colour stands for that colour where one is wanted. Words are compared as words: `"PrimaryWeaponNameString == 'M16A2'"`.

What it costs is one calculation for a picture of the screen, however many parts use it.

<!-- table:functions -->
| Function | What it is |
|---|---|
| `min(a, b, ...)` | the least of them |
| `max(a, b, ...)` | the greatest of them |
| `abs(x)` | without its sign |
| `round(x)` | the nearest whole number |
| `floor(x)` | the whole number below |
| `ceil(x)` | the whole number above |
| `sqrt(x)` | its root |
| `sin(degrees)` | its sine |
| `cos(degrees)` | its cosine |
| `deg(radians)` | in degrees |
| `rad(degrees)` | in radians |
| `clamp(x, least, most)` | no less and no more than that |
| `part(x, from, to)` | how far x has come from the one to the other: 0 to 1 |
| `mix(a, b, part)` | a at 0, b at 1, and between them |
| `smooth(x, seconds)` | follows x and is there after that time |
| `hold(condition, seconds)` | stays true for that long after it has ended |
| `delay(condition, seconds)` | true only when it has lasted for so long |
| `changed(x, seconds)` | true for so long after x has become another one |
| `blink(seconds)` | 1 and 0, once in that time |
| `wave(seconds)` | from 0 to 1 and back in that time |
| `noise(times)` | another number between -1 and 1 so many times in a second |
| `since(event)` | seconds since that event |
<!-- end -->

### Words with variables in them

`hudBuilder.setTextNodeText "{SpeedKmh:%d} km/h"`: what is between `{` and `}` is a calculation or a variable that has words. After a colon it says how:

| | |
|---|---|
| `{x}` | a number as short as it can be written, words as they are |
| `{x:%d}` | a whole number; `%03d` with three digits, `%+d` with its sign |
| `{x:%.1f}` | one digit after the point |
| `{x:%t}` | seconds as minutes and seconds, 2:05 |

A `.con` file can be written in UTF-8 or as the editors of 2005 write it. A text that is to be translated goes through the texts of the game as before, `setTextNodeString`.

### Variables, colours and events of the mod

`createVariable` makes one, `setVariableFrom` works it out for each picture. A variable that has no `setVariableFrom` can be written from the game's scripts as every other one
(`hudItems.setBool`, `setFloat`, `setString`), but nothing of OpenBF2 needs them.

`createColor` gives a colour a name. White, Black, Grey, Red, Green, Blue, Yellow and Orange are there; a mod can give them other tones.

An *event* is something that happens in a moment. Those of the game are below; `createEvent Danger "PlayerHealth < 0.3"` makes one that comes whenever that becomes true.

## The commands

<!-- table:commands -->
| Line | What it does |
|---|---|
| **Variables, colours, events** | |
| `createVariable name bool/int/float/string [value]` | a variable of the mod; hudItems.setBool and the like write into it |
| `setVariableFrom name value` | worked out for each picture; of a string: words with variables in them |
| `createColor name red green blue [alpha]` | a colour with a name, from 0 to 1 |
| `createEvent name [when]` | an event of the mod; with a condition it comes whenever that becomes true |
| `addAlert name when gravity words [colour] [sound] [every]` | a warning. Of all that are true the gravest is in AlertShow, AlertText, AlertColor and AlertGravity, one at a time; its sound comes with it, and again after so many seconds |
| `raiseEvent name` | the event comes now, from a button for example |
| `setNodeShowIf when` | seen only while this is true, besides what it was seen for already |
| `setNodeLink value [effects]` | what it shows comes over a link that is so good, 0 to 100: worn below 60, torn below 25, gone at 0; glitch and snow, or the effects named |
| `setNodeValue property value` | this property is worked out for each picture |
| **Place** | |
| `setNodeAnchor left/center/right/wide top/middle/bottom/tall` | its two numbers count from that edge of the screen, whatever its shape |
| `setNodeAnchorTo thing [edge]` | it stands on that thing of the world: Mate1, Flag1, Order, Target; edge 1: at the edge of the screen when that is not on it |
| `setNodeFit round/fill/stretch/none [shape]` | what is there for the whole screen, on every shape of it. round: what is round stays so, and its edge goes on to that of the screen; fill: larger until nothing is free; stretch: from edge to edge. Its width over its height, when its file is not so |
| `setNodeScale across [down]` | larger or smaller, with all that is in it |
| `setNodeRotation degrees` | turned about its pivot, clockwise |
| `setNodePivot across down` | what it turns and grows about: 0 0 is its left top, 0.5 0.5 its middle |
| `setNodeLayout row/column/grid/none [gap] [columns]` | what is in it stands beside or below each other by itself; what is not seen leaves no gap |
| **Movement** | |
| `setNodeEase property seconds [curve] [delay]` | this property glides to each new value |
| `createAnimation name seconds [once/loop/swing]` | an animation; its keys follow |
| `addAnimationKey property time value [curve]` | the property has this value at that time; the curve leads there from the key before |
| `addAnimationPoint time x y [turns]` | it goes past there at that time, in a smooth curve through all its points; turns 1: it looks where it goes |
| `addAnimationSound time sound` | a sound that Sound.addSound has declared |
| `playAnimationOn animation event` | it begins with that event |
| `playAnimationIf animation when` | it begins when this becomes true; a loop goes on for as long as it is |
| `setNodeInAnimation animation` | how it comes, in place of a fade |
| `setNodeOutAnimation animation` | how it goes |
| `addNodeSway strength [seconds]` | it lags behind when he turns his head |
| `addNodeShake event strength [seconds]` | it trembles with that event |
| `setNodeStagger seconds` | what is in it comes one after the other |
| `setTextNodeRoll seconds` | its numbers run to each new value |
| `setNodeReveal left/right/up/down/middle/fold/scan/iris/dots [value]` | how it is uncovered while its Reveal goes from 0 to 1, by this calculation or by an animation |
| `setTextNodeReel seconds` | a digit that becomes another one runs through, as on a meter |
| `setTextNodeWave height [seconds]` | its letters go up and down, one after the other |
| `setTextNodeDecode seconds` | new words come out of others, from the left on |
| `setTextNodeType letters` | it is typed, so many letters in a second |
| **Sounds** | |
| `setNodeSound show/hide/change sound` | heard when it comes, when it goes, or when what it shows changes |
| `setNodeSoundOn event sound` | heard with that event, while the part is seen |
| `setNodeSoundWhen when sound` | heard again and again for as long as this is true and the part is seen |
| `setNodeSoundVolume value` | how loud its sounds are, 1 as they are declared |
| `setNodeSoundPitch value` | how high, 0.3 to 2 |
| `setNodeSoundPan side` | from which side: auto, where the part is on the screen, or a calculation from -1, left, to 1, right; a file with one channel |
| `setNodeSoundGap seconds` | the same sound does not begin again earlier |
| `setNodeSoundRank rank` | 0 to 100: while one with a higher rank is heard none of the others begins |
| **Drawing** | |
| `setTextNodeText words` | words with variables in them: "{SpeedKmh:%d} km/h" |
| `setTextNodeFont file size` | a .ttf or .otf of the mod, sharp in every size |
| `setNodeTint colour` | all of it takes on this colour |
| `setNodeGradient first second [third] [fourth]` | two: from left to right; four: left top, right top, right bottom, left bottom |
| `setNodeMask file` | only what lies under the picture is seen |
| `setGameTexture name file` | a picture whose name the game of 2005 has fixed: this file in its place; with / at the end of both, all of a folder |
| `createRingNode parent name x y radius thickness` | a ring, or a part of one; x y is its middle |
| `setRingNodeArc from to` | degrees, clockwise from the top |
| `setRingNodeValue value` | how much of it is filled, 0 to 1 |
| `setRingNodeParts count [gap]` | cut into so many parts |
| `setRingNodeBack colour` | what is not filled; without this it is not there |
| `setRingNodeThickness thickness` | how thick it is; thicker than its radius: a disc |
| `createLineNode parent name x y x2 y2 [thickness]` | a line |
| `addLineNodePoint x y` | and on to there |
| `setLineNodeArrow size` | with a head at its end |
| `createGraphNode parent name x y width height` | the course of a value |
| `setGraphNodeValue value least most seconds` | which one, between what, and how far back |
| `setGraphNodeLine thickness [filled]` | how thick its line is, and how much is seen of the surface under it, 0 to 1 |
| `setNodePieces count [gap]` | a bar or a picture cut into so many pieces, along its longer side |
| `createFrameNode parent name x y width height [corner] [thickness]` | four corners; long enough to meet: a whole frame |
| `setFrameNodeCorner corner [thickness]` | how long its corners are |
| `createTapeNode parent name x y width height` | a scale that runs past its middle: a heading, a speed, a height; higher than wide: it stands upright |
| `setTapeNodeValue value span step [turn]` | what it shows, how much of it is seen, from one long stroke to the next; turn 360: it begins again there |
| `setTapeNodeStrokes between [thickness]` | so many short strokes between two long ones |
| `setTapeNodeNames first [others]` | words for the long strokes, the first at 0: N E S W; else their numbers |
| `setTapeNodeFont file size` | of its numbers |
| `createSpriteNode parent name x y width height` | a picture that moves |
| `setSpriteNodeSheet file columns rows rate [once/loop]` | its pictures lie beside each other in one file; so many of them in a second |
| **Layers** | |
| `createLayerNode parent name` | a group for what is disturbed, or shown in the world, as a whole |
| `setLayerNodeEffect glitch/scan/ghost/curve/blur/blocks/lost/roll/split/grey/lines/snow/freeze value` | how strong, 0 to 1: a torn picture, a bright band that runs down, a ghost beside it, the glass of an old screen, a blur, squares that go astray, squares that are lost, a picture that rolls, colours beside each other, no colours, the lines of an old screen, snow, a picture that stands still |
| `setLayerNodeScreen texture width height` | it is seen on that texture of an object in the world, and no longer over the view |
| **When he is hit** | |
| `setHitEffect Any/Bullet/Burst/Explosion/Head/Fall/Vehicle Shake/Kick/Drop/Glitch/Split/Ghost/Flicker/Dark/Edge/Side/Crack/Spark/Blur/Grey/Heat/White [strength] [seconds]` | what he feels of such a hit: 1 is as strong as it is meant, and more the more it has cost him; Any is for all that have no line of their own |
| `setHitPicture file` | of Crack, in place of the lines that OpenBF2 draws |
| **Models** | |
| `beginModel name [values]` | all lines up to endModel are of a model: Name="Tank" Colour="White" are its values, $Name in its lines |
| `endModel` | the model is complete |
| `createModelNode parent name model [values]` | the parts of a model, with values of its own |
| `createRepeatNode parent name model list [most]` | the model once for each: Squad, Seats, Weapons, Flags or a number; $Index is which |
| **Tools** | |
| `help [command]` | all of these, or one |
| `variables [part]` | the variables with these letters in their name, and what they are now |
| `events` | the events, and when each was last |
| `outline on` | every part that is seen gets a frame and its name |
| `record seconds [file]` | keeps all variables for so long; the editor plays them again |
| `replay file` | plays them again here; an empty name ends it |
| `cost` | what the HUD costs, and its dearest parts |
<!-- end -->

`hudBuilder.help` prints this table in the console, and `hudBuilder.help <command>` one of its lines.

### Properties

`setNodeValue`, `setNodeEase` and `addAnimationKey` name one of these. What is worked out, what is eased and what an animation does add up: an animation that makes a part twice as
large does so with the size that it has then.

| | |
|---|---|
| `X` `Y` `Width` `Height` | its place and size, in place of those of its first line |
| `OffsetX` `OffsetY` | so far from there |
| `Scale` `ScaleX` `ScaleY` | 1 is as it is; -1 is as in a mirror |
| `Rotation` | degrees, clockwise |
| `Alpha` | how much is seen of it, 0 to 1 |
| `Red` `Green` `Blue` | 0 to 1, times the colour it has |
| `Color` | a colour by its name: `"PlayerHealth < 0.3 ? Red : White"` |
| `Value` | how far a bar or a ring is filled, 0 to 1 |
| `Picture` | the file of a picture: `"AmmoLow ? 'Ingame/low.dds' : 'Ingame/full.dds'"` |

An animation moves `OffsetX`, `OffsetY`, `Scale`, `ScaleX`, `ScaleY`, `Rotation`, `Alpha`, `Red`, `Green` and `Blue`.

### Curves

`linear`, `in` (begins slowly), `out` (ends slowly), `inOut`, `back` (goes a little too far and comes back), `bounce`, `elastic`, `steps` (at once, at the end).

## Places

The HUD of Battlefield 2 is 800 units wide and 600 high whatever the screen. `setNodeAnchor right bottom` lets the two numbers of a part count from that corner instead: `10 10` is
ten units from the right and ten from the bottom, on 4:3, 16:9 and 21:9, and in a mod whose menu shader narrows its HUD. `wide` and `tall` reach from the one edge to the
other: the first number is what stays free on this side, the width what stays free on that one.

`setNodeAnchorTo Mate1` puts a part on a thing of the world: `Mate1` to `Mate5` are the men of his squad, `Flag1` to `Flag16` the flags in the order of the level, `Flag` the nearest one,
`Order` the place of the order that his squad has, `Target` what his weapon is locked on. Its two numbers are how far it stands off from there. With a 1 behind the name it
stays on the edge of the screen while the thing is not on it.

`setNodeLayout row 4` sets what is in a group side by side, with 4 units between. A part that is not seen leaves no gap.

## Movement

```
hudBuilder.createAnimation Hit 0.35
hudBuilder.addAnimationKey Scale 0 1.6
hudBuilder.addAnimationKey Scale 0.35 1 out
hudBuilder.addAnimationKey Alpha 0 0
hudBuilder.addAnimationKey Alpha 0.05 1
hudBuilder.addAnimationSound 0 S_Hud_Hit

hudBuilder.setActiveObject IngameHud HitMark
hudBuilder.playAnimationOn Hit HitSomebody
```

`setNodeInAnimation` and `setNodeOutAnimation` are how a part comes and goes when its condition changes. The sounds are those that the mod has declared with `Sound.addSound`.

## Rings, lines, courses, sheets

They are drawn by the engine, with smooth edges in every size, and need no picture. `createRingNode IngameHud Fuel 60 60 24 4` is a ring about the point 60 60; `setRingNodeArc -120 120`
leaves its foot open, `setRingNodeParts 12 4` cuts it into twelve, `setRingNodeValue` fills it.

A sheet has all pictures of a movement in one file, row by row: `setSpriteNodeSheet Ingame/radar.dds 8 4 20` shows 32 of them, twenty in a second.

## Letters

`setTextNodeFont Fonts/MyFont.ttf 14` takes a font file of the mod, `.ttf` or `.otf`, 14 units high, and draws its letters for the screen in use, dot for dot. `Fonts/MyFont.ttf:14` also goes
where a line of Battlefield 2 wants a `.dif` (`setTextNodeStyle`, `setTextNodeOutLine`). When the mod has no such file, that of OpenBF2's pages is taken if there is one of the name:
`fonts/RobotoCondensed-Regular.ttf` and `fonts/RobotoCondensed-SemiBold.ttf` are always there.

## A piece that is there many times

```
hudBuilder.beginModel Gauge Title="Gauge" Colour=White Value=0
hudBuilder.createTextNode $Name ${Name}Title 0 0 90 14
hudBuilder.setTextNodeText "$Title"
hudBuilder.createBarNode $Name ${Name}Bar 3 0 14 90 5
hudBuilder.setNodeValue Value "$Value"
hudBuilder.setNodeValue Color "$Colour"
hudBuilder.endModel

hudBuilder.createModelNode IngameHud Health  Gauge X=20 Y=500 Title="Health" Value=PlayerHealth
hudBuilder.createModelNode IngameHud Stamina Gauge X=20 Y=520 Title="Stamina" Value=PlayerStamina Colour=Blue
```

The lines between `beginModel` and `endModel` are kept and carried out for each `createModelNode`, with the values of that line, or else those behind `beginModel`, in place of `$Name`. `$Name` is
the name of the new group and `$Parent` what it is in; `X`, `Y`, `Width` and `Height` are its place. `${Name}Title` is for where a letter follows. A model can use other models.

`createRepeatNode IngameHud Crew SeatLine Seats` makes one for each seat of the vehicle, one below the other (`setNodeLayout` says otherwise), and shows as many as there are. The lists are `Squad`,
`Seats`, `Weapons` and `Flags`; a number or a calculation in their place says how many. In its lines `$Index` is 1, 2, 3 and `$Item` is `Seat1`, `Seat2`, so that `{${Item}Name}` is who sits there.

## Disturbed pictures

`setLayerNodeEffect glitch "Jammed"` tears all that is in a part, as strongly as the calculation says, from 0 to 1. `scan` is a bright band that runs down, `ghost` a second picture beside
the first, `curve` the glass of an old screen, `blur` a blur. They add up, they work on every part, also on the map and on groups that are ten years old, and cost nothing at 0.

## On a screen in the world

```
hudBuilder.createLayerNode IngameHud F18Left
hudBuilder.setNodeShowIf "InVehicle && VehicleNameString == 'F/A-18'"
hudBuilder.setLayerNodeScreen Objects/Vehicles/Air/USAIR_F18/Textures/f18_display_left.dds 256 256
hudBuilder.createTextNode F18Left F18Speed 10 10 200 30
```

What is in the layer is drawn onto that texture and no longer over the view: 256 by 256 dots, from its left top. The model needs nothing new: the texture is the one that its display
has. While the layer is not to be seen the texture is as its file has it. Every object with that texture shows the same.

## For whoever makes a HUD

| | |
|---|---|
| `hudBuilder.variables Ammo` | all variables with these letters in their name, and what they are now |
| `hudBuilder.events` | the events, and when each was last |
| `hudBuilder.outline 1` | a frame around every part that is seen, with its name: yellow what a new line is about, blue the rest |
| `hudBuilder.cost` | twice, some seconds apart: what the HUD costs in a picture, and its dearest parts |
| `hudBuilder.record 20 tank` | keeps all variables for 20 seconds, in `Documents/Battlefield 2/HudRecords/tank.txt` |
| `hudBuilder.replay tank` | plays them again and again, so that a HUD can be tried without playing; `""` ends it |

These are for the console while one works. What a HUD is made of stands in the files of the mod.

## The new variables

Those of Battlefield 2 are there as before; `hudBuilder.variables` lists all of them. Nothing here says more about the other side than its flags on the map.

<!-- table:variables -->
| Variable | Kind | What it is |
|---|---|---|
| `PlayerStance` | whole number | 0 standing, 1 crouching, 2 lying |
| `PlayerSprinting` | true or false | he runs |
| `PlayerSwimming` | true or false | he swims |
| `PlayerOnLadder` | true or false | he is on a ladder |
| `PlayerDown` | true or false | he lies there and can be helped |
| `PlayerAlive` | true or false | he is in the game |
| `PlayerSpeed` | number | metres per second, on foot or in a vehicle |
| `PlayerAltitude` | number | metres above the sea |
| `PlayerClimb` | number | metres per second that he rises; below 0 he falls |
| `PlayerLost` | number | health that the last hit has cost, 0 to 1 |
| `SpawnTime` | number | seconds until he can come in |
| `PlayerPing` | whole number | milliseconds to the server |
| `WeaponRounds` | whole number | rounds in the magazine; -1: it has none |
| `WeaponMagazine` | whole number | rounds that a full one holds |
| `WeaponMagazines` | whole number | magazines besides the one in it |
| `WeaponFireRate` | whole number | 0 single, 1 burst, 2 automatic |
| `WeaponReloading` | true or false | he reloads |
| `WeaponReloadPart` | number | how far that has come, 0 to 1 |
| `WeaponDeviation` | number | how far its shots can go astray now, in degrees |
| `WeaponSpread` | number | the same from its least, 0, to its most, 1 |
| `WeaponZoomed` | true or false | he looks through its sight |
| `InVehicle` | true or false | he sits in a vehicle |
| `VehicleSpeed` | number | its metres per second: times 3.6 for km/h |
| `VehicleAltitude` | number | its metres above the sea |
| `VehicleClimb` | number | metres per second that it rises |
| `VehicleSeat` | whole number | the seat that he has, from 1 |
| `VehicleSeats` | whole number | how many there are |
| `VehicleCrew` | whole number | how many of them are taken |
| `FriendlyTickets` | whole number | tickets of his side |
| `EnemyTickets` | whole number | and of the other |
| `TimeLeft` | number | seconds until the round ends, when it has a limit |
| `MatesNear` | whole number | men of his squad within 50 m |
| `FramesPerSecond` | number | pictures in a second |
| `Time` | number | seconds since the HUD is there |
| `MapJammed` | true or false | a jammer of the other side blinds his map |
| `LockJammed` | true or false | and keeps his weapons from locking on |
| `CameraJammed` | true or false | and the picture of the camera that he looks through |
| `JamLevel` | number | how strongly a jammer of the other side disturbs him now, 0 to 100 |
| `SatelliteLink` | number | how well the satellite dish of his side works, 0 to 100; 100 where there is none |
| `DroneLink` | number | the same of what steers its drones |
| `GunsLink` | number | and of its artillery |
| `RadioLink` | number | how well he hears his side: 100, less while a jammer disturbs him |
| `AlertShow` | true or false | there is a warning of addAlert |
| `AlertGravity` | whole number | how grave the one is that is shown |
| `AlertColor` | whole number | its colour, for setNodeValue Color |
| `AlertCount` | whole number | how many are true at once |
| `Mate1Show` to `Mate5Show` | true or false | there is a man of that number |
| `Mate1Alive` to `Mate5Alive` | true or false | he is in the game |
| `Mate1Down` to `Mate5Down` | true or false | he lies there and can be helped |
| `Mate1Distance` to `Mate5Distance` | number | metres to him |
| `Mate1Bearing` to `Mate5Bearing` | number | degrees to him: 0 before you, 90 to the right |
| `Mate1Health` to `Mate5Health` | number | 0 to 1 |
| `Mate1Name` to `Mate5Name` | words | his name |
| `Seat1Show` to `Seat8Show` | true or false | his vehicle has a seat of that number |
| `Seat1Taken` to `Seat8Taken` | true or false | somebody sits there |
| `Seat1Mine` to `Seat8Mine` | true or false | it is he himself |
| `Seat1Name` to `Seat8Name` | words | who sits there |
| `Weapon1Show` to `Weapon9Show` | true or false | he has a weapon of that number |
| `Weapon1Held` to `Weapon9Held` | true or false | it is the one in his hands |
| `Weapon1Rounds` to `Weapon9Rounds` | whole number | rounds in its magazine; -1: it has none |
| `Weapon1Magazines` to `Weapon9Magazines` | whole number | magazines besides that one |
| `Weapon1Name` to `Weapon9Name` | words | its name |
| `Weapon1Icon` to `Weapon9Icon` | words | the file of its picture |
| `Flag1Show` to `Flag16Show` | true or false | the level has a flag of that number |
| `Flag1Side` to `Flag16Side` | whole number | 0 nobody's, 1 his side's, 2 the other's |
| `Flag1Distance` to `Flag16Distance` | number | metres to it |
| `Flag1Bearing` to `Flag16Bearing` | number | degrees to it: 0 before you, 90 to the right |
| `Flag1Name` to `Flag16Name` | words | its name |
<!-- end -->

## The events

<!-- table:events -->
| Event | It comes when |
|---|---|
| `Spawned` | he comes into the game |
| `Died` | he is killed |
| `Hurt` | he loses health |
| `Healed` | he gets some back |
| `Hit` | he hits somebody |
| `Fired` | his weapon fires |
| `Emptied` | the last round of the magazine is gone |
| `ReloadBegan` | he begins to reload |
| `Reloaded` | the magazine is full again |
| `WeaponChanged` | he takes another weapon |
| `ZoomedIn` | he looks through the sight |
| `ZoomedOut` | and no longer |
| `VehicleEntered` | he gets into a vehicle |
| `VehicleLeft` | and out of it |
| `SeatChanged` | he takes another seat |
| `VehicleHurt` | his vehicle loses armour |
| `PartBroken` | a part of his vehicle breaks |
| `LockWarning` | somebody aims a missile at him |
| `FlagNear` | he comes to a flag |
| `FlagTaken` | his side has one more flag |
| `FlagLost` | his side has one less |
| `OrderGot` | there is an order for him |
| `SuppliesNear` | he comes to a box of ammunition or a medic |
| `SatelliteLost` | the satellite dish of his side serves it no longer |
| `SatelliteBack` | and again |
| `DroneLost` | what steers the drones of his side serves it no longer |
| `DroneBack` | and again |
| `GunsLost` | the artillery of his side serves it no longer |
| `GunsBack` | and again |
| `AlertBegan` | another warning of addAlert is shown |
| `JamBegan` | a jammer of the other side begins to disturb him |
| `JamEnded` | and no longer |
| `RoundBegan` | the round begins |
| `RoundEnded` | it is over |
<!-- end -->

## Files

A picture is a `.dds`, `.tga` or `.png` below `Menu/HUD/Texture`. All files go into an archive that the mod mounts at `Menu`, as those of its HUD do.

## What it costs, and where it does not go

Nothing of this is sent over the network and the server knows nothing of it. A client of OpenBF2 has it on every server, one of Battlefield 2 1.50 has the HUD without these lines.
A new round and a new level begin with animations at rest and without the events of the one before.

## In the code

| | |
|---|---|
| `HudBook` | the commands, their arguments and what is said about a wrong one. The editor reads the same table |
| `HudExpression`, `HudAnimation`, `HudEvents`, `HudModel`, `HudRecord`, `HudStrokes`, `HudWarp` | without the engine; `Code/Tests/hud_*.cpp` |
| `HudParts` | a part that a new line is about: a *stage* around what is in its node turns, sizes, colours and disturbs every quad that is drawn there. Places go through `meme::transformBoundsFilter` |
| `HudShapes`, `HudFont`, `HudThings`, `HudValues` | what is drawn, letters, the screen and the world, the variables |
| `HudExtended` | the state, the commands and what the engine calls: `begin`, `update`, `painting`, `end` |

The tables on this page are written from the code by `Code/Build/hud_manual.py`.
