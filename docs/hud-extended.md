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

A name out of the texts of the game is shown in the language of the player, as the texts of 2005 do it: `{PrimaryWeaponNameString}` gives M24, not the name that the weapon has there, and
`setTextNodeText HUD_TEXT_MENU_TIME_TO_RESPAWN` the line of that name. `#PIUse#` in any words is the key that the player has for that, as in the texts of the game. A calculation compares the name itself, in every language.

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
| `addPalette name [when] [fade]` | other tones for colours that have a name, for as long as this is true; of several the last one counts. The setColor lines behind it are its own |
| `setColor name red green blue [alpha]` | this colour in the palette of the last addPalette |
| `createEvent name [when]` | an event of the mod; with a condition it comes whenever that becomes true |
| `addAlert name when gravity words [colour] [sound] [every]` | a warning. Of all that are true the gravest is in AlertShow, AlertText, AlertColor and AlertGravity, one at a time; its sound comes with it, and again after so many seconds |
| `raiseEvent name` | the event comes now, from a button for example |
| `setNodeShowIf when` | seen only while this is true, besides what it was seen for already |
| `setNodeLink value [effects]` | what it shows comes over a link that is so good, 0 to 100: worn below 60, torn below 25, gone at 0; glitch and snow, or the effects named |
| `setNodeValue property value` | this property is worked out for each picture |
| **Place** | |
| `setNodeAnchor left/center/right/wide top/middle/bottom/tall` | its two numbers count from that edge of the screen, whatever its shape |
| `setNodeAnchorTo thing [edge]` | it stands on that thing of the world: Mate1, Flag1, Contact1, Mark1, Order, Target, Missile, Ride, or in a direction: Nose, Way, Gun, Horizon; edge 1: at the edge of the screen when that is not on it |
| `setNodeFit round/fill/stretch/none [shape]` | what is there for the whole screen, on every shape of it. round: what is round stays so, and its edge goes on to that of the screen; fill: larger until nothing is free; stretch: from edge to edge. Its width over its height, when its file is not so |
| `setNodeScale across [down]` | larger or smaller, with all that is in it |
| `setNodeRotation degrees` | turned about its pivot, clockwise |
| `setNodePivot across down` | what it turns and grows about: 0 0 is its left top, 0.5 0.5 its middle |
| `setNodeLayout row/column/grid/ring/none [gap] [columns]` | what is in it stands beside or below each other by itself; what is not seen leaves no gap. ring: on a circle about its middle, the first one above, the others clockwise; the gap is then the radius |
| `setMapNodePlace part [when]` | the small map stands in that part, as wide and as high as it and with straight edges, for as long as this is true; else where it was |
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
| `setNodeMask file` | only what lies under the picture is seen; `"{Weapon1Icon}"`: a variable says which, and without a picture nothing of the part is seen |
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
| `createPanelNode parent name x y width height [radius]` | a sheet with round corners; setNodeColor gives it its colour |
| `setPanelNodeBorder colour [thickness]` | a line around it |
| `createFrameNode parent name x y width height [corner] [thickness]` | four corners; long enough to meet: a whole frame |
| `setFrameNodeCorner corner [thickness]` | how long its corners are |
| `createTapeNode parent name x y width height` | a scale that runs past its middle: a heading, a speed, a height; higher than wide: it stands upright |
| `setTapeNodeValue value span step [turn]` | what it shows, how much of it is seen, from one long stroke to the next; turn 360: it begins again there |
| `setTapeNodeStrokes between [thickness]` | so many short strokes between two long ones |
| `setTapeNodeNames first [others]` | words for the long strokes, the first at 0: N E S W; more than ten between quotation marks; else their numbers |
| `setTapeNodeFont file size` | of its numbers |
| `createCameraNode parent name x y width height [camera]` | what a camera of the map or of his vehicle sees: docs/screens.md |
| `setCameraNodeName camera` | which camera, words with variables in them: {ScreenCamera} is the one of the screen before him |
| `createSpriteNode parent name x y width height` | a picture that moves |
| `setSpriteNodeSheet file columns rows rate [once/loop]` | its pictures lie beside each other in one file; so many of them in a second |
| **Layers** | |
| `createLayerNode parent name` | a group for what is disturbed, or shown in the world, as a whole |
| `setLayerNodeEffect glitch/scan/ghost/curve/blur/blocks/lost/roll/split/grey/lines/snow/freeze value` | how strong, 0 to 1: a torn picture, a bright band that runs down, a ghost beside it, the glass of an old screen, a blur, squares that go astray, squares that are lost, a picture that rolls, colours beside each other, no colours, the lines of an old screen, snow, a picture that stands still |
| `setLayerNodeDisplay` | it is seen on the screens of the world that name it, ObjectTemplate.screen.layer, and no longer over the view |
| `setLayerNodeZone left top width height` | only that part of the texture, in the dots of its file from the left top: a cockpit has all its displays in one picture |
| `setLayerNodeRate times` | so many times in a second it is drawn anew, 0: in every picture |
| `setLayerNodeScreen texture width height` | it is seen on that texture of an object in the world, and no longer over the view |
| **Glass, light and palettes** | |
| `setNodeFeel [0/1]` | with all that is in it, it goes along with his head and with what hits him: `curve`, `glow`, `fringe`, `shadow` and `sway` of `setHudEffect`, `Shake`, `Kick`, `Drop`, `Glitch`, `Split`, `Ghost`, `Flicker` and `Dark` of `setHitEffect`. Nothing else of the HUD does |
| `setHudLook flat/glass` | glass: the parts with `setNodeFeel` on the inside of a visor, with a glow, a shadow under them and fringes of colour towards the edges; flat: as they are drawn |
| `setHudEffect curve/glow/fringe/shadow/sway/blur/grey/heat/dark/drops/dust/tint value [colour]` | how strong, 0 to 1. Of the parts with `setNodeFeel`: curve, glow, fringe, shadow, and how far they lag behind his head; of the world behind the HUD: out of focus, without colours, trembling air, dark corners, drops and dust on the visor, a colour over all |
| `setNametagShowIf players/orders/flags/things when` | what the game itself draws into the world is there only while this is true: names, orders, flags, boxes and mines; for a HUD that shows them itself, by setNodeAnchorTo |
| `setKillTexts when` | the lines of who has killed whom come into the list of messages only while this is true: for a HUD that shows them itself, by the list Kills |
| `setHudPages count` | a key of the player turns HudPage from 1 to so many and back to 1: for setNodeShowIf |
| `setNodeGlass [strong] [dark] [radius] [border]` | a sheet of glass behind it: what lies behind is out of focus and darker. Where the effects of the engine [are not there](engine-shaders.md#where-they-are-not): a plain dark sheet |
| **When he is hit** | |
| `setHitEffect Any/Bullet/Burst/Explosion/Head/Fall/Vehicle Shake/Kick/Drop/Glitch/Split/Ghost/Flicker/Dark/Edge/Side/Crack/Spark/Blur/Grey/Heat/White [strength] [seconds]` | what he feels of such a hit: 1 is as strong as it is meant, and more the more it has cost him; Any is for all that have no line of their own |
| `setHitPicture file` | of Crack, in place of the lines that OpenBF2 draws |
| **Models** | |
| `beginModel name [values]` | all lines up to endModel are of a model: Name="Tank" Colour="White" are its values, $Name in its lines |
| `endModel` | the model is complete |
| `addModelValues sheet values` | values on lines of their own, as many lines as you like: the name of the sheet stands for all of them behind beginModel, createModelNode and addModelValues |
| `createModelNode parent name model [values]` | the parts of a model, with values of its own |
| `createRepeatNode parent name model list [most]` | the model once for each: Squad, Seats, Weapons, Flags, Contacts, Marks, Visions, Kills or a number; $Index is which |
| **Tools** | |
| `help [command]` | all of these, or one |
| `variables [part]` | the variables with these letters in their name, and what they are now |
| `hold name [value]` | it has this value from now on, whatever happens in the game; without one it has its own again |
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

`setNodeLayout row 4` sets what is in a group side by side, with 4 units between. A part that is not seen leaves no gap. A group of width and height 0, which each list is, is as large as what it shows: with `setNodeAnchor left bottom` it grows
upwards, with `center` it stands in the middle, with `right` its right edge stays.

## Movement

```
hudBuilder.createAnimation Pop 0.35
hudBuilder.addAnimationKey Scale 0 1.6
hudBuilder.addAnimationKey Scale 0.35 1 out
hudBuilder.addAnimationKey Alpha 0 0
hudBuilder.addAnimationKey Alpha 0.05 1
hudBuilder.addAnimationSound 0 S_Hud_Hit

hudBuilder.setActiveObject IngameHud HitMark
hudBuilder.playAnimationOn Pop Hit
```

`setNodeInAnimation` and `setNodeOutAnimation` are how a part comes and goes when its condition changes. While it goes it shows what it showed last: its words, numbers, colours and place no longer follow their variables, which may be empty already. The sounds are those that the mod has declared with `Sound.addSound`.

## Rings, lines, courses, sheets

They are drawn by the engine, with smooth edges in every size, and need no picture. `createRingNode IngameHud Fuel 60 60 24 4` is a ring about the point 60 60; `setRingNodeArc -120 120`
leaves its foot open, `setRingNodeParts 12 4` cuts it into twelve, `setRingNodeValue` fills it.

A sheet has all pictures of a movement in one file, row by row: `setSpriteNodeSheet Ingame/radar.dds 8 4 20` shows 32 of them, twenty in a second.

## Letters

`setTextNodeFont Fonts/MyFont.ttf 14` takes a font file of the mod, `.ttf` or `.otf`, 14 units high, and draws its letters for the screen in use, dot for dot. `Fonts/MyFont.ttf:14` also goes
where a line of Battlefield 2 wants a `.dif` (`setTextNodeStyle`, `setTextNodeOutLine`, `setListNodeFont` of the messages and the scoreboard). When the mod has no such file, that of OpenBF2's pages is taken if there is one of the name:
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

**Many values.** A line of the game's console has ten words at most, so a model with thirty values takes them from a sheet:

```
hudBuilder.addModelValues T90 Colour="1 0.2 0.2 1" Speed="KMY" Wait="ZHDAT" Ready="GOTO"
hudBuilder.addModelValues T90 Sabot="GuiIndex == 205000 || GuiIndex == 2050000" SabotName=3BM42
hudBuilder.createModelNode VehicleHuds T90Hud Tank T90
```

The name of the sheet stands for all its values, behind `beginModel`, `createModelNode` and `addModelValues` alike, and among values of the line itself; of two with one name the last one counts. A value can be a condition, words, a
colour, the name of a picture or a part of it, and can use other values: `Guns="($Sabot) || ($Shell)"`. Three tanks whose HUDs were 3 260 lines in three files are 648 lines this way, 8 of them for the last tank.

`createRepeatNode IngameHud Crew SeatLine Seats` makes one for each seat of the vehicle, one below the other (`setNodeLayout` says otherwise: a row, a grid, or a ring for a wheel), and shows as many as there are. The lists are `Squad`,
`Seats`, `Weapons`, `Flags`, `Contacts`, `Marks` and `Visions`; a number or a calculation in their place says how many. In its lines `$Index` is 1, 2, 3 and `$Item` is `Seat1`, `Seat2`, so that `{${Item}Name}` is who sits there.

### Who has killed whom

The list `Kills` has the last six, the newest first, for half a minute; the HUD decides how long it shows one. The picture of a weapon is dark and has its colours; a sheet that is cut out by it is a
clean shape in any colour:

```
hudBuilder.setKillTexts "0"
hudBuilder.beginModel KillRow Width=250 Height=16
hudBuilder.createTextNode $Name ${Name}Who 0 0 95 15
hudBuilder.setTextNodeStyle fonts/RobotoCondensed-SemiBold.ttf:12 1
hudBuilder.setTextNodeText "{${Item}Who}"
hudBuilder.createPanelNode $Name ${Name}Weapon 102 1 44 13 0
hudBuilder.setNodeMask "{${Item}Icon}"
hudBuilder.createTextNode $Name ${Name}Whom 153 0 95 15
hudBuilder.setTextNodeStyle fonts/RobotoCondensed-SemiBold.ttf:12 2
hudBuilder.setTextNodeText "{${Item}Whom}"
hudBuilder.setActiveObject IngameHud $Name
hudBuilder.setNodeShowIf "${Item}Age < 6"
hudBuilder.endModel
hudBuilder.createRepeatNode IngameHud Killings KillRow Kills 5
```

`$Name` alone is the row itself: a line behind `setActiveObject IngameHud $Name` is about all that is in it. `setKillTexts "0"` keeps the same news out of the list of messages; the chat stays there.

## Flags in the world, and the vehicle before him

`setNametagShowIf flags "!MyHudIsOn"` keeps the small flags away that the game draws over the poles; those of the HUD stand there with a model for each. `$Name` alone is the row, and it stands
on the thing that its list is about:

```
hudBuilder.setNametagShowIf flags "0"
hudBuilder.beginModel FlagSign Width=30 Height=30
hudBuilder.createTextNode $Name ${Name}Letter 0 8 30 15
hudBuilder.setTextNodeText "{${Item}Letter}  {${Item}Distance:%d} m"
hudBuilder.setActiveObject IngameHud $Name
hudBuilder.setNodeAnchorTo ${Item}
hudBuilder.endModel
hudBuilder.createRepeatNode IngameHud FlagSigns FlagSign Flags 16
hudBuilder.setNodeLayout none
hudBuilder.setNodeShowIf "WorldSignsShow && PlayerAlive"
```

`WorldSignsShow` is the choice of the player: he has a key that turns the signs of the world off. Names, orders and the rest have a kind of their own: `players`, `orders`, `things`.

`Ride` is the vehicle that the key would take him into, or the one that he looks at: it is whole, it has a free seat, and his own side has it or nobody. One that the other side holds, or that stands behind
a wall, is never told. `RideWidth` and `RideHeight` are its size on the screen, for a frame around it:

```
hudBuilder.createFrameNode IngameHud RideFrame 0 0 100 60 12 1.4
hudBuilder.setNodeAnchorTo Ride
hudBuilder.setNodeValue Width "RideWidth"
hudBuilder.setNodeValue Height "RideHeight"
hudBuilder.setNodeShowIf "RideShow"
hudBuilder.createTextNode IngameHud RideKey 300 420 200 16
hudBuilder.setTextNodeText "#PIUse#   {RideName}, {RideFree}"
hudBuilder.setNodeShowIf "RideReady"
```

## The small map elsewhere

`setMapNodePlace MyMap "MyHudIsOn"` puts the small map of the game into a part of the HUD: it takes the place and the size of `MyMap`, goes with it wherever it is moved, and has straight edges there in
place of the round picture of the game. The frame around the old place is the mod's own: it hides it with `setNodeShowIf`. When the player opens the map it grows out of the new place and comes back to it.

## Disturbed pictures

`setLayerNodeEffect glitch "Jammed"` tears all that is in a part, as strongly as the calculation says, from 0 to 1. `scan` is a bright band that runs down, `ghost` a second picture beside
the first, `curve` the glass of an old screen, `blur` a blur. They add up, they work on every part, also on the map and on groups that are ten years old, and cost nothing at 0.

## Links: what comes over the satellite, the drone, the radio

`SatelliteLink`, `DroneLink`, `GunsLink` and `RadioLink` say from 0 to 100 how well those of his side work: the installations can be damaged, destroyed and repaired, and a jammer of the other side weakens
the radio. 100 where the level has none.

```
hudBuilder.setActiveObject IngameHud MiniMap
hudBuilder.setNodeLink "SatelliteLink"
```

The part then wears by itself: clear above 60, worn below, torn below 25, gone at 0. Behind the calculation can stand which disturbances it takes, `glitch snow` for example. A part that hides something about the enemy for that
reason hides what the server has stopped sending as well.

## On every shape of the screen

A scope, a cockpit or a shade over the whole screen was drawn for 4:3. `setNodeFit round` keeps its circle round on 16:9 and 21:9 and goes on with its edge to that of the screen; `fill` makes it larger until nothing is
free; `stretch` pulls it; `none` leaves it where it is. The player chooses in which part of a very wide screen he wants his HUD ([widescreen-hud.md](widescreen-hud.md)); what is there for the whole screen still covers all of it.

## When he is hit

```
hudBuilder.setHitEffect Bullet Kick 1
hudBuilder.setHitEffect Bullet Side 1
hudBuilder.setHitEffect Explosion Shake 1.2 1
hudBuilder.setHitEffect Explosion Blur 1 2
hudBuilder.setHitEffect Head Crack 1 5
hudBuilder.setHitPicture HUD/Texture/Mine/glass.dds
```

`Any`, `Bullet`, `Burst` (several in a moment), `Explosion`, `Head`, `Fall`, `Vehicle` (what he sits in is hit), each with as many effects as one likes, each as strong and as long as it says; how strong can be a calculation, so that a HUD with two pages has
them on one of them only: `setHitEffect Bullet Kick "MyHudIsOn ? 0.8 : 0" 0.3`. `Shake`, `Kick`, `Drop`, `Glitch`, `Split`, `Ghost`, `Flicker` and `Dark` happen to the parts with `setNodeFeel`, the others to the
picture. `Edge`, `Side` and `Crack` come from the side of the hit. What kind of hit it was is known with `openbf2.combat.hurts 1` ([combat.md](combat.md)); without it every hit is `Any`. The player can turn down shakes and flashes, never `Glitch` and `Split`.

## Warnings

```
hudBuilder.addAlert Health "PlayerHealth < 0.25" 10 "WOUNDED" Yellow
hudBuilder.addAlert Missile "MissileComing" 90 "MISSILE" Alarm S_MissileWarning 0.4
hudBuilder.setTextNodeText "{AlertText}"
```

Of all that are true at once only the gravest is shown and heard, so that three alarms never speak at the same time. The number behind the sound is how often it comes again, in seconds.

## Sounds

`setNodeSound show`, `hide` and `change` play a sound when a part appears, goes, or when its value turns; `setNodeSoundOn` with an event, `setNodeSoundWhen` with a condition, `addAnimationSound` at a moment of an animation. Its loudness,
its pitch and its side can be calculations: `setNodeSoundPitch "1 + MissileNear"` rises as it comes closer, `setNodeSoundPan auto` puts it where the part is on the screen. The names are those of the mod's own sounds
(`Sound.addSound` in `GameSounds.con`). `setNodeSoundGap` keeps one from coming too often.

## Glass, light and palettes

Only a part that says so with `setNodeFeel 1` goes along with his head and trembles with a hit, with all that is in it. A sight, a mark on somebody in the world, the small map and a HUD that is ten years old stay where they
are: what aims has to stand still. One group for all that is to move is enough; each one is a picture of its own and costs as much as the first.

```
hudBuilder.createLayerNode IngameHud MyGlass
hudBuilder.setNodeFeel 1
hudBuilder.setHudLook glass
hudBuilder.createTransformNode MyGlass MyHealth 26 26 168 40
```

`setHudLook glass` puts what is in it on the inside of a visor: bent a little, with a glow, a shadow that keeps it legible before a bright sky, thin fringes of colour at the edges, and a lag when he turns his head.
`setHudEffect` sets each of these by a calculation, and those of the whole picture as well: `blur`, `grey`, `heat`, `dark`, `drops` and `dust` on the visor, `tint`. `setNodeGlass` lays a sheet of glass behind a part.

```
hudBuilder.createColor Main 0.57 0.87 0.24
hudBuilder.addPalette Night "VisionMode == 1" 0.4
hudBuilder.setColor Main 1 0.45 0.2
hudBuilder.setHudEffect drops "InVehicle ? 0.4 : 0"
```

A colour that has a name is another one in each palette. Every part with that colour goes over into it, without a line of its own.

**What the player says goes for every HUD, that of 2005 as well**: its size, how much of it is seen through, other colours for who does not tell red from green or blue from yellow, less movement, no relief, a key that hides all of it, a key for
the next page (`setHudPages`), the volume of its sounds. *Options, Interface*.

## Marks, contacts, the missile

`Mark1` to `Mark8` are what men of his squad point at ([squads.md](squads.md)), `Contact1` to `Contact8` what the radar of his vehicle measures ([ability-radar.md](ability-radar.md)), `Missile` the one that follows him
([combat.md](combat.md)). `setNodeAnchorTo Contact1 1` puts a frame on it, or on the edge of the screen while it is beside it. `Nose`, `Way`, `Gun` and `Horizon` are directions of what he sits in: where it points, where it
really flies, where its gun points, and what is level.

The keys for all of this, for the ways to see, for the pages of a HUD and for hiding it have no letter at first: a mod does not know which are free. It can propose some, and the player keeps the last word:

```
openbf2.options.start hud.key.mark H
openbf2.options.start vision.key.next O
```

## A key that turns the gun

With `openbf2.hud.turnToContact 1` in the `openbf2.con` of a mod a key (*Options, Interface, Turn the gun to the contact*; it has none at first) brings the gun of his seat to the contact of the radar that he looks at. It moves
the mouse for him, so the turret turns as fast as it always does, and it never fires. It ends when the gun is there, when the turret goes no further, when the contact is lost, with the same key, or as soon as he moves the mouse
himself. Only contacts that the server has told him count ([ability-radar.md](ability-radar.md)); nothing more is asked of it. `GunTurning` is true meanwhile.

## The HUD of somebody else

While he looks through the eyes of a mate, or of the man of a recorded match, `Watching` is true, `WatchedName` says who it is, and what the new variables tell of a player, a vehicle and a weapon is of that one, as far as the
server sends it: how he stands, how fast he goes, what he sits in and who else does. `setNodeShowIf "PlayerAlive || Watching"` keeps a part there. The variables of 2005 stay those of the player himself.

## On a screen in the world

```
hudBuilder.createLayerNode IngameHud F18Left
hudBuilder.setNodeShowIf "InVehicle && VehicleNameString == 'F/A-18'"
hudBuilder.setLayerNodeScreen Objects/Vehicles/Air/USAIR_F18/Textures/usair_fa18_cockpit_c.dds 444 456
hudBuilder.setLayerNodeZone 112 6 148 152
hudBuilder.setLayerNodeRate 30
hudBuilder.createTextNode F18Left F18Speed 10 10 200 30
```

What is in the layer is drawn onto that texture and no longer over the view, 444 by 456 dots fine. `setLayerNodeZone` says where on it, in the dots of the file from its left top: a cockpit has all its displays in one picture, and the rest
of that picture stays as it is, near and far. Without it the layer is the whole texture. The model needs nothing new. While the layer is not to be seen the texture is as its file has it. Every object with that texture
shows the same.

Monitors that stand in a level, and cameras whose pictures they show: [screens.md](screens.md).

## Pictures that the game has fixed

Some hundred pictures of the HUD have names that the program itself says, the icons of the map above all. `setGameTexture Ingame/Vehicles/Icons/Minimap/mini_tank.tga HUD/Texture/Mine/tank.dds` puts another file in the place of one;
with `/` at the end of both, all that a folder has.

## For whoever makes a HUD

| | |
|---|---|
| `hudBuilder.variables Ammo` | all variables with these letters in their name, and what they are now |
| `hudBuilder.events` | the events, and when each was last |
| `hudBuilder.outline 1` | a frame around every part that is seen, with its name: yellow what a new line is about, blue the rest |
| `hudBuilder.cost` | twice, some seconds apart: what the HUD costs in a picture, its calculations by stage, and its dearest parts |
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
| `VehicleHeading` | number | degrees from north, clockwise |
| `VehiclePitch` | number | degrees that its nose is up |
| `VehicleRoll` | number | degrees that it leans to the right |
| `GunHeading` | number | degrees from its nose to where the gun of his seat points, clockwise |
| `MissileComing` | true or false | a missile follows his vehicle: openbf2.combat.missiles |
| `MissileDistance` | number | metres to it |
| `MissileBearing` | number | degrees to it: 0 before him, 90 to the right |
| `MissileNear` | number | 0 at 1500 m, 1 when it is there |
| `MissileSeconds` | number | until it is there |
| `GunTurning` | true or false | the gun of his seat goes to a contact by itself now |
| `ContactCount` | whole number | contacts of the radar of his vehicle |
| `MarkCount` | whole number | marks of his squad: openbf2.squads.marks |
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
| `SkyLight` | number | how light it is outside: 0 a dark night, 1 the sun at noon |
| `LookAway` | number | degrees between where he looks and where his vehicle points: for a HUD in his helmet beside the one on the glass |
| `Watching` | true or false | he looks through the eyes of somebody else: what the new variables say of a player, a vehicle and a weapon is of that one |
| `VisionShow` | true or false | his weapon or his seat has more than one way to see: docs/visions.md |
| `VisionMode` | whole number | how he sees now: 0 as ever, 1 night, 2 thermal, 3 thermal with warm black, 4 both at once |
| `VisionBattery` | number | what is left for it, 0 to 100 |
| `VisionCount` | whole number | how many ways to see it has: for a list Visions |
| `VisionWheel` | true or false | he holds the key of the next vision: the wheel is open, and the mouse chooses. Only for a HUD that reads this |
| `VisionPointed` | whole number | which of them he points at, from 1; 0: none |
| `VisionRange` | number | metres as far as it shows warmth |
| `ScreenShow` | true or false | a screen of the world is before him and live: docs/screens.md |
| `ScreenSignal` | number | how well it gets the picture of its camera, 0: lost, to 100 |
| `ScreenNumber` | whole number | which of its cameras it shows, from 1 |
| `ScreenCount` | whole number | how many it has |
| `QuestionShow` | true or false | the game asks him something in the list of messages: whether he wants to lead, whether somebody may join |
| `KillsMade` | whole number | how many of the other side he has killed since he came into the game |
| `KillName` | words | whom he has killed last |
| `KillHead` | true or false | the last one of them was hit in the head: only where the server tells him of his hits |
| `HudPage` | whole number | which page of the HUD the player has chosen, from 1: hudBuilder.setHudPages |
| `FlagSide` | whole number | whose the flag is where he stands: 0 nobody's, 1 his side's, 2 the other's; -1: he stands at none |
| `FlagLetter` | words | the letter of that flag; nothing elsewhere |
| `FlagName` | words | its name |
| `FlagMen` | whole number | men of his side, himself too, at the flag where he stands; 0 elsewhere |
| `RideShow` | true or false | he stands at a vehicle with a free seat that he can take, or looks at one within 40 m: setNodeAnchorTo Ride |
| `RideReady` | true or false | he is near enough to get in |
| `RideName` | words | its name |
| `RideFree` | whole number | its free seats |
| `RideDistance` | number | metres to it |
| `RideWidth` | number | how wide it is on the screen, in units of the HUD |
| `RideHeight` | number | and how high |
| `ScoreNow` | whole number | his points in this round |
| `ScoreGain` | whole number | the last ones that he got; what comes within a second is one |
| `WorldSignsShow` | true or false | he has the flags, orders and names that the game draws into the world turned on |
| `AlertShow` | true or false | there is a warning of addAlert |
| `AlertGravity` | whole number | how grave the one is that is shown |
| `AlertColor` | whole number | its colour, for setNodeValue Color |
| `AlertCount` | whole number | how many are true at once |
| `AlertText` | words | its words |
| `ScreenCamera` | words | the camera that the screen before him shows |
| `WatchedName` | words | the name of the one through whose eyes he looks |
| `Language` | words | the language of the player in small letters, english or french for example: for words that a HUD has itself |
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
| `Weapon1Key` to `Weapon9Key` | words | the key of the player that takes it; the list is in that order |
| `Contact1Show` to `Contact8Show` | true or false | the radar of his vehicle has a contact of that number |
| `Contact1Kind` to `Contact8Kind` | whole number | what it is, as RadarTargetClass |
| `Contact1Distance` to `Contact8Distance` | number | metres to where it was measured |
| `Contact1Bearing` to `Contact8Bearing` | number | degrees to there: 0 before him, 90 to the right |
| `Contact1Age` to `Contact8Age` | number | seconds since it was measured |
| `Mark1Show` to `Mark8Show` | true or false | a mate points at something, of that number |
| `Mark1Kind` to `Mark8Kind` | whole number | 0 look there, 1 danger |
| `Mark1Distance` to `Mark8Distance` | number | metres to it |
| `Mark1Bearing` to `Mark8Bearing` | number | degrees to it: 0 before him, 90 to the right |
| `Mark1Age` to `Mark8Age` | number | seconds that it is there |
| `Mark1Name` to `Mark8Name` | words | who points at it |
| `Kill1Show` to `Kill6Show` | true or false | somebody was killed; 1 is the last one |
| `Kill1Who`, `Kill1Whom` | words | who has done it, nothing for the guns of a commander and for one who died of himself; who was killed |
| `Kill1WhoFriend`, `Kill1WhomFriend` | true or false | that one is of his side |
| `Kill1Mine`, `Kill1Me` | true or false | he himself has done it; he himself was killed |
| `Kill1Weapon` | words | with what; of a weapon that has no name, what the game says in its place: Killed, Teamkills |
| `Kill1Icon` | words | the file of its picture; nothing where the mod has none |
| `Kill1Vehicle` | true or false | that is the small mark of a vehicle, as high as it is wide |
| `Kill1Age` | number | seconds since then |
| `Vision1Show` to `Vision9Show` | true or false | there is a way to see of that number |
| `Vision1Kind` to `Vision9Kind` | whole number | 0 as ever, 1 night, 2 thermal, 3 thermal with warm black, 4 both |
| `Vision1On` to `Vision9On` | true or false | he sees by it |
| `Vision1Pointed` to `Vision9Pointed` | true or false | he points at it on the wheel |
| `Vision1Key` to `Vision9Key` | words | the key that the player has chosen for it, or nothing |
| `Flag1Show` to `Flag16Show` | true or false | the level has a flag of that number |
| `Flag1Side` to `Flag16Side` | whole number | 0 nobody's, 1 his side's, 2 the other's |
| `Flag1Distance` to `Flag16Distance` | number | metres to it |
| `Flag1Bearing` to `Flag16Bearing` | number | degrees to it: 0 before you, 90 to the right |
| `Flag1Name` to `Flag16Name` | words | its name |
| `Flag1Letter` to `Flag16Letter` | words | A, B, C, in the order of the level |
| `Flag1Here` to `Flag16Here` | true or false | he stands at it |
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
| `Scored` | he gets points: ScoreGain |
| `KillMade` | he kills somebody of the other side: KillName |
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
| `MissileBegan` | a missile follows his vehicle |
| `MissileGone` | and no longer |
| `VisionChanged` | he sees by another way now: VisionMode |
| `MarkSet` | a mate points at something |
| `PageTurned` | the player has turned to another page of the HUD |
| `AlertBegan` | another warning of addAlert is shown |
| `JamBegan` | a jammer of the other side begins to disturb him |
| `JamEnded` | and no longer |
| `RoundBegan` | the round begins |
| `RoundEnded` | it is over |
<!-- end -->

## Files

A picture is a `.dds`, `.tga` or `.png` below `Menu/HUD/Texture`. All files go into an archive that the mod mounts at `Menu`, as those of its HUD do.

Four files to begin with are in `ModKit/Menu/HUD/HudSetup/OpenBF2`; one line in `HudSetupMain.con` runs each:

| | |
|---|---|
| `HudExamples.con` | fifteen small pieces, one for each thing that is new |
| `HudGlass.con` | a whole HUD on glass, on foot and in a vehicle, without a picture: compass, tickets, flags, health, squad, weapon, marks, contacts, missile, seats, ways to see. A key goes from the mod's own HUD to it |
| `HudAnimations.con` | some forty movements with names, for `playAnimationOn`, `setNodeInAnimation` and the like |
| `HudGallery.con` | all of them at work on one sheet |

## What it costs, and where it does not go

Nothing of this is sent over the network and the server knows nothing of it. A client of OpenBF2 has it on every server, one of Battlefield 2 1.50 has the HUD without these lines.
A new round and a new level begin with animations at rest and without the events of the one before.

## In the code

| | |
|---|---|
| `HudBook` | the commands, their arguments and what is said about a wrong one. The editor reads the same table |
| `HudExpression`, `HudAnimation`, `HudEvents`, `HudModel`, `HudRecord`, `HudSheet`, `HudStrokes`, `HudWarp` | without the engine; `Code/Tests/hud_*.cpp` |
| `HudParts` | a part that a new line is about: a *stage* around what is in its node turns, sizes, colours and disturbs every quad that is drawn there. Places go through `meme::transformBoundsFilter` |
| `HudShapes`, `HudFont`, `HudThings`, `HudValues` | what is drawn, letters, the screen and the world, the variables. A shape that has not changed is shown again as it was worked out. The letters of all outline fonts lie in one picture (`HudSheet`) with white dots in its corner, and lines and panels are drawn out of those: letters and shapes go to the card together |
| `HudExtended` | the state, the commands and what the engine calls: `begin`, `update`, `painting`, `end` |

The tables on this page are written from the code by `Code/Build/hud_manual.py`.
