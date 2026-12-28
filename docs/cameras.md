# Cameras: that of a mate, and the satellite

`[CHOSEN, not recovered]` as a whole.

## Through the eyes of a mate

Who waits to come in can look through a mate of his squad (the page of the squad, `openbf2.kits.squadView`: [the kits](kits.md)), and a commander through his men. The camera is a small one that is clipped to his
shoulder: before the joint of the left one (`camera.mate.side`; bones 15 and 31 of `3p_setup.ske`), 13 cm above it and 12 cm before it, turned 5 degrees to the middle. It looks where he does; his weapon and his hands
are in the picture, never his back. A wall right before him pushes it back to him, and while he swims it stays over the water. `camera.mate.*` in `contents.con` has all of these numbers.

- **When he falls it falls with him.** While he stands, how it lies against his chest (bone 13) is kept; from then on it goes with that bone, turns over with him and comes to rest 13 cm above what he lies on. Once he is
  dead that is seen for 2.2 seconds more; then comes the next man. When he is helped up it goes up with him.
- `pageBuilder.setValue camera.mate helmet`: on his head, 7 cm to the right of the middle of his head, 3 cm above it, 22 cm before it, with a picture of 77 degrees. `behind`: he himself is seen, from over his shoulder.
- **In a vehicle he is looked out of**: the picture is what he sees from his seat, with the turret of a tank or through the window of his cabin, and leans with the hull (`camera.mate.ride eyes`).
  `pageBuilder.setValue camera.mate.ride roof` puts the camera on the roof over his seat, 32 cm above it and a little behind; in a helicopter the blades are in that picture. How high the roof is over his eyes is
  measured once, with lines against that hull alone (`spawnviews::roofOver`). Without a roof it is on his helmet.
- On a ladder, a rope or a zipline, and in a seat where he is to be seen and has his own weapon in his hands (the back of a boat or of a jeep), the camera is the one on his shoulder: what the game calls the camera
  of such a place stands beside him, or in his hood (`onHisOwn`).
- **It suffers with him.** From half of his life on (in a vehicle: of that one) rows jump and colours part in fits, the more often the worse it is with him, and more yet while he lies there. When he is killed the
  picture goes to pieces, its glass is broken (`.camGlass` of `pages/home.rcss`), and there is noise until the next man comes (`wornNow` in `ModernMenuCommanding.cpp`). `camera.look` does not weaken it.

## What is heard

**From above** (the live view of a commander) the ear is over the middle of the picture, an eighth of its width above the ground, 6 to 45 metres: from where that camera stands nothing would be heard.

Whoever looks through such a camera hears what is there and not what is around his own body, dulled as by its small microphone (`Game/Kits/CameraSound`; `camera.look` `low` dulls it half as much, `none` not at all).
How loud is up to him: the slider beside the picture, the wheel over it, a press on the loudspeaker, which takes the sound away and brings it back, or *Options, Sound* (`sound.camera`, `openbf2.audio.cameraVolume 0` to `100`, 70 as delivered). It goes for what is around the camera and for what the land sounds like. The voices on his radio, the menus and the music stay as loud as they were, and his own gun, steps and vehicle are not heard, for he is not there. The level is worked into every sound (`throughCamera`), not into the volume of the whole: the main loop sets that one anew for every frame, and two levels in turn within one frame are heard as something between them. Nothing more is sent to him: he hears what his computer knows of anyway.

`Game/Kits/SpawnViews` (`eyes`, tested by `Code/Tests/spawn_views.cpp`) says where it is, `SpawnCamera` moves it. What a server sends has not changed: what is around that mate, and only while the player waits.

A squad leader has the men of his squad while he fights as well: *His eyes* on the page of the squad. Everybody else sees through them only while he waits to come back, or while he fights as well with `openbf2.squads.cameras 2`.

## In the hands of the commander

The page of [the commander](commander.md) has a view of its own for them. The list of his squads, all of them unfolded, says who can be looked through; the arrows below the picture go to the next one. An order or an
asset that he has armed goes to the place that he clicks in the picture. (`RendMisc/ShownThing.h` and `SoftBackground` can still keep small pictures and draw them behind a page, `Still`; no page asks for that now.)

## The picture

One pass over the picture of the game, before the page is drawn (`HudFeed` in `openbf2_hud.fx`, which a mod can replace, and `RendDX9/HudImage.cpp`; `RendMisc/ShownThing.h` for its numbers): bent edges and colours that part there, grain, lines, less colour.
Both renderers have it. The live view of [the commander](commander.md) gets the same without the lens.

| Setting | Values | |
|---|---|---|
| `camera.look` | `full`, `low`, `none` | How much of it. `none` is a clear picture |
| `camera.filter` | `day`, `night`, `false` | Of the live view from above: another colour, nothing more to see |

**What a damaged satellite dish does to the picture is not a setting**: below 60 per cent rows jump and the grain grows, below 25 much more. The sound goes with it: weaker, and gone for an eighth of a second now and then, for
a third of the time below 25 or where the enemy jams. The server says how the dish is; one that does not say it, or a map without a dish, leaves both as they are (`torn` in `Game/Command/CommandLink.h`, one
rule for both).

**The cameras of the mates come over the dish as well**, for the commander and for who waits to come back: destroyed, or at a flag that is lost, there are none, and a map without a dish has none.
That is `openbf2.command.cameras 1`; `2`: always, and without a dish as well; `0`: never. The page *Create a match* has it on the tab *Commander*. The server says so to each player and refuses what somebody asks for all the same.

The camera of the mates is there with `openbf2.squads.cameras`, and for the commander with `openbf2.command.cameras`, [a line of the mod](mod-functions.md) each.
