# Cameras: that of a mate, and the satellite

`[CHOSEN, not recovered]` as a whole.

## Through the eyes of a mate

Who waits to come in can look through a mate of his squad (the page of the squad, `openbf2.kits.squadView`: [the kits](kits.md)). The camera is on his helmet: 7 cm to the right of the middle of his head, 3 cm
above it, 22 cm before it, with a picture of 77 degrees. Nearer, or further to the side, it stands inside the helmet; that was measured in the game. Something right before his face pushes it back to him.

- Nothing smooths it: his steps shake it and his looks turn it. His hands and his weapon are seen, himself never.
- When he falls the camera falls with him and lies there on its side, as long as he can be helped up; when he is, it goes up with him.
- In a vehicle it is the view from behind that there was before.

`Game/Kits/SpawnViews` (`eyes`, tested by `Code/Tests/spawn_views.cpp`) says where it is, `SpawnCamera` moves it. What a server sends has not changed: what is around that mate, and only while the player waits.

A squad leader has the men of his squad while he fights as well: *His eyes* on the page of the squad. Everybody else sees through them only while he waits to come back.

## The wall of the commander

Below the live picture of the man through whom a commander looks, there is one of each of his other squads: the last thing that he saw there, and how long ago. A click makes it the live one. Only one camera is ever
drawn, so the wall costs nothing more: while he looks, the game keeps a small copy of the middle of the screen each second (`Still` in `RendMisc/ShownThing.h`, `SoftBackground::keep` and `stills`), and draws those that
are not live behind the page, in the places that the page tells. A squad through which he has never looked says so. They go with the level, and with the device when Windows takes it away.

The right button in the picture sends the squad of that man to the place that he sees there: it attacks a flag of theirs, defends one of ours, or goes there. What he has armed, an order or his guns, goes there with the
left one. `command.wall` turns the wall off, as does its button.

## The picture

One pass over the picture of the game, before the page is drawn (`RendDX9/SoftBackground`, `feed`; `RendMisc/ShownThing.h` for its numbers): bent edges and colours that part there, grain, lines, less colour.
Both renderers have it. The live view of [the commander](commander.md) gets the same without the lens.

| Setting | Values | |
|---|---|---|
| `camera.look` | `full`, `low`, `none` | How much of it. `none` is a clear picture |
| `camera.filter` | `day`, `night`, `false` | Of the live view from above: another colour, nothing more to see |

**What a damaged satellite dish does to the picture is not a setting**: below 60 per cent rows jump and the grain grows, below 25 much more. The server says how the dish is; one that does not say it, or a map without
a dish, leaves the picture as it is.

**The cameras of the mates come over the dish as well**, for the commander and for who waits to come back: destroyed, or at a flag that is lost, there are none, and a map without a dish has none.
`openbf2.command.cameras 1` on the server: always; `2`: never. The page *Create a match* has it on the tab *Commander*. The server says so to each player and refuses what somebody asks for all the same.

`pageBuilder.setFeature mateCamera 0` takes the camera of the mates away.
