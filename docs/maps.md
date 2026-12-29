# What a level tells about itself

`[CHOSEN, not recovered]` The menu shows a level before and while it is loaded. Retail takes that from an XML file (`.desc`) and
from pictures that somebody has to make by hand. Here it comes from the files that the level is made of. Windows client only.

| Part | Where |
|---|---|
| Flags, combat area, vehicles and tickets of a layout, out of its scripts | `Game/MapPlan.*` |
| `Info/map.con` and the translations | `Game/MapDescription.*` |
| The hatched outside of the combat area | `Game/MapHatching.*` |
| The places that pictures are taken from | `Game/MapViews.*` |
| Taking them | `Game/MapPictures.*` |
| The names in an archive that is not mounted, and single files out of it | `IO/File/ZipPeek.*` |
| The map card of the pages | `Menu/Modern/ModernMenuCard*.*`, `pages/card.rml` |

The first four and `ZipPeek` know nothing of the engine: `Code/Tests/map_plan.cpp`, `map_description.cpp`, `map_hatching.cpp` and
`map_views.cpp`.

## Levels without a .desc

A level needs no `.desc`. Its modes and sizes are the layouts in its `server.zip`, bots play a layout that has
`AI/StrategicAreas.ai`, and its name is that of its folder. What nothing else tells stands in `Info/map.con`, which a level may leave out as well:

```text
map.name    "Dalian Plant"
map.text    "What the loading page says about the level."
map.goal    gpm_cq "Take the flags, and hold them."
map.music   "Common/Sound/Menu/Music/vehicle3_china.ogg"
map.night   1
map.hide    gpm_cq 16
map.route   gpm_cq Beach Village Hill
map.hideVehicle ahe_ah1z
```

A `.desc` that is there still counts, and `map.con` goes before it. A size that the `.desc` names and the level does not have is
left out. One that it gives to bots, but that has no strategic areas, is not offered with bots: the game would end while it loads.
Both leave a line on the error stream. Translations of all levels of a mod are in one file for each language,
`Localization/maps.french.txt`: `dalian_plant.text | ...`.

## The map card

The minimap of the level, and on it what the layout of the chosen mode and size says: combat area, flags with their owners,
bases that cannot be taken, vehicles, what the commander uses, weapons that stay where they are, the tickets of each side as numbers,
and in a second tab each vehicle with the time until the next one. Metres stand along two edges. The wheel zooms, dragging moves, and
the map goes on a little when it is let go; what is shown can be chosen. A vehicle under the pointer in the list is lit up on the plan. The small map of
the whole level, on the full screen or where the player wants it, takes the lower corner with fewer flags. What the [rules of the match](match-rules.md) leave out is not on the card. *Full screen* gives the map the page, with the
ground around the combat area and the list beside it; Escape goes back. The plan shows the combat area and every flag, also one that lies outside.

**Little at once.** The whole map shows where one can go, and what is there comes with the pointer or from near.

- A flag is one round mark: the colours of the nation, round it the side (on the pages of a match one's own is blue and the enemy red, as in the game;
  before there is a side the first one is red), and round that white where one can come into the game. A press on it chooses that place; the next one takes
  another place there, or tells about the flag. Leaders and vehicles where one can come in have marks of their own.
- Its name stands to the right, to the left, below or above, where it covers no other flag and no other name (`Card::settleNames`). One that finds no
  place comes with the pointer; the chosen place is told in any case.
- With the pointer on a flag the others step back and a few words tell whose it is and which vehicles wait there. Where the server runs on this
  computer they are those of now (*2 ready*, *in 12 s*), at the flags of one's own side; a server far away tells nobody, and the files of the level say how many.
- From near (about twice the size of the card) what waits at a flag stands in a row below its name, one icon of each kind with a number; from very near each
  vehicle is where it stands.
- Outside of the combat area the ground is darker, with a thin line; the stripes, the grid and the small map can be switched on. Metres stand along two edges.
- A line for each side below: flag, tickets, how many flags and vehicles. A press on it opens the list. The picture of a level (`exportCards`) has the vehicles there.
- What a vehicle depends on is told everywhere in the same order: those of a base, which its side keeps; those at a flag that the enemy can take,
  in a ring of the side's colour (`CardVehicle::held`); those that come with a flag.
- What the commander uses is known by its `StrategicObject`, and what it is by its `Radio.destroyedMessage` (`artillery_`, `satellite_`, `uav_destroyed`).
  It is in a square and counts for no vehicle, and no rule about vehicles leaves it out. A weapon that stays is known by
  `ObjectTemplate.setVehicleType` (`VTStationaryMG`, `VTAAGun`, `VTATGun`, `VTArtillery`). Both come from the `.tweak`, so the names of a mod do not matter.
- A name longer than 48 letters is cut after a word: some maps have a sentence there. A vehicle whose next one takes an hour or more comes *once*.
- A vehicle that comes only once its flag is taken is in a white ring, and in a part of its own in the list (*Once captured*): `ControlPoint::setTeam` gives
  the spawners of a flag to the side that took it, and `ObjectSpawner::spawnObject` makes what its template names for that side. A place that one side uses from the start shows its
  vehicle; what the other side would get there is in the list.
- A click on a flag tells whose it is, how far it is taken from, how long one soldier needs, what it weighs in the enemy's loss of tickets, and the
  vehicles of both sides there. The seconds are those of `gpm_cq.py`: `timeToLoseControl` to lower the flag of the enemy, `timeToGetControl` to raise one's own.
- In the list the map goes to the vehicle that is pointed at, and stays there, so that the wheel can go back.
- The pictures of its loading screen are in a third tab, one below the other. A click gives one the whole screen; the arrows go to the next,
Escape goes back. They are read when the tab is opened, one with each picture that is drawn, and let go with it.

`openbf2.maps.exportCards 1` draws the card of every mode and size of every level by itself (`pages/sheet.rml`), at the size of the
window, and writes them to `Documents/Battlefield 2/Infomaps/<mod>/<level>_<mode>_<size>.jpg`. A path in place of the 1 is another
folder. Typed in a game, it begins when the main menu is back. The error stream says how many were written.

It writes two more things there. `desc/<level>.desc`, for each level that has none or has a `map.con`: Battlefield 2 as it is sold
does not show a level without one, so a mod that is meant for both takes these into `Info`. And `maps.<language>.txt`, the texts
of all `map.con` that `Localization/maps.<language>.txt` of the mod still lacks, each below the author's words and ready to be filled.

## Pictures

The loading page shows `Info/loadBackground1` to `4` of the level, `.png` or `.jpg`; one that is made for a layout,
`loadBackground1_gpm_cq_32`, goes first.

A level that has none gets four, once: when a match on this computer is loaded, and before the loading page says that it is ready.
The bar keeps a third of its length for this. The match runs below the page meanwhile, unheard, and is drawn from four places,
without its interface and the names and flags in the air (`hud::InterfaceLight`, shared with our pages, which put the same two out:
the first one keeps how the player had them, and the last one gives that back; `Code/Tests/interface_light.cpp`). The pictures are on the page as soon as they are made, and are written to
`Levels/<level>/Info/loadBackground1.jpg` to `4`, 3440 pixels wide at most. `MapViews` picks the places: around the flags and where
the level's author has put the camera before the first spawn, judged by lines sent out from there. There has to be ground, things
near and far and some sky, and the sun not in the lens.

- `Info/openbf2-pictures.txt` keeps what the game wrote. A picture that was changed or replaced by hand is never written over; the
  others are taken again when the archives of the level have changed, layouts, bots, interface and texts aside.
- Never as a guest on a server. Not in a window of less than 720 lines. A folder that cannot be written to is left alone.

## The minimap

`Info/ingameMap.dds` of the level goes before the one in its `client.zip`, in the game, on the spawn screen and on the map card. A level
that has none in `Info` gets one, once, right after the pictures and by the same rules: `openbf2-pictures.txt`, a match on this
computer, a window of 720 lines. One picture does for every mode and size; flags, vehicles and the combat area are drawn over it from
the layout that is played. The client of a server reads it, and the pictures, like everybody else,
although it takes only what is in archives while it loads (`Menu/LooseFiles.h`).

The game draws the level itself from straight above, square by square: 4096 points along an edge, 8192 from four kilometres on, 2048
for half a kilometre or less. It looks from nine kilometres up (`kProjectionFromAfar`, `RendMisc/IRenderView.h`) and not without any
perspective: the shaders of many mods, AIX and Project Reality among them, write a depth of their own, the logarithm of w. Without
perspective w is 1 everywhere, every depth the same, and the ground, which comes last, covers all buildings and trees. What a height
is moved by from there, a few points at the edge of a square, is taken out again with the heights of the level (`straightened`).
The two outermost points of the level, seen half beside it, take the colour of the ground next to them. This work and the
compression of a square run beside the game, four squares at most at once: the loading page keeps moving meanwhile.

Statics and trees are drawn whole at any distance, the trees by `openbf2.image.everyTree`, which draws all that are in the
picture. (`Overgrowth.viewDistance` is not for this: given to a loaded level it throws away the trees until the next load.)
Leaves take a level of their texture that is four above the one for this distance: the smallest levels of many trees are
empty. The haze is taken away for these pictures. Left out: vehicles, weapons, soldiers and flags, grass, the sky, particles,
the shadows that move (those of the light maps stay) and post-production. All of these are as before afterwards. The file is a
DXT1 with all its smaller sizes (`MinimapFile`). The error stream says how much of it has no colour at all: more than a trace
means that something was not drawn.

| Command | Default | |
|---|---|---|
| `openbf2.maps.loadingPictures` | 1 | 0: a drawn ground in place of the pictures, which takes no memory |
| `openbf2.maps.exportCards` | | 1, or a folder: the card of every layout of every level as a picture |

**A match makes none of these files.** Only a tool does, by starting the game with `OPENBF2_MAP_PICTURES`: `1` for the `Info` folder of the level, a folder to have them there instead. What somebody made by hand is never
replaced. `openbf2.maps.autoPictures` and `openbf2.maps.autoMinimap` of earlier versions do nothing any more. The error
stream says how many flags and views were found, and where the pictures went.
