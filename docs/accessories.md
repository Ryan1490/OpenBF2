# Accessories on weapons

**Status: [CHOSEN, not recovered].** None of this is in Battlefield 2 1.50.

A mod writes an accessory once: a sight, a silencer, a grip. A player puts it on his weapon on the page of the spawn, and the engine makes that
weapon: it reads the files of the weapon again under another name, with the changes of the accessory in them. No copy of the weapon is needed in
the mod. Without files of the mod nothing changes.

## Files of a mod

`Menu/Accessories/*.con`, read in the order of their names. Retail never reads this folder, and the lines are not console commands: a mod can
ship them and still run on retail.

```
AccessoryTemplate.create acog optic
AccessoryTemplate.title ACOG
AccessoryTemplate.fits picatinny
AccessoryTemplate.set zoom.addZoomFactor 0 0.25
AccessoryTemplate.set zoom.zoomDelay 0.17
AccessoryTemplate.replace "\"iron\"" "\"acog\""
AccessoryTemplate.part acog_piece 0/0.1/0.05

AccessoryTemplate.create silencer barrel
AccessoryTemplate.fits thread762
AccessoryTemplate.set velocity x0.88
AccessoryTemplate.swap e_muzz_rifle_1p e_muzz_silenced_1p 0/0.053/0.64
AccessoryTemplate.replace fire.wav fire_s.wav

WeaponTemplate.rail usrif_scarh optic picatinny
WeaponTemplate.rail usrif_scarh barrel thread762
WeaponTemplate.variant old_scar acog+silencer old_scar_acog_s
```

| Line | What it does |
|---|---|
| `AccessoryTemplate.create <name> <type>` | another accessory. Types are free words; a weapon has one of each |
| `.title <words>`, `.icon <file>` | what the player sees |
| `.fits <rail>` | it goes on weapons with that rail; several lines are allowed |
| `.set <property> <values>` | takes the place of all lines `ObjectTemplate.<property>` of the weapon. `x0.88` is a factor on what is there |
| `.replace <words> <words>` | in the text of the weapon |
| `.swap <child> <child> [position]` | another effect or part in the place of one of the weapon's; `none` takes it off |
| `.part <child> [position]` | one more part |
| `.line <line>` | any line, at the end |
| `.eye <x/y/z/angle>` | how the weapon moves in the view when he aims: right, up and ahead in metres, and round his eye, nose down, in degrees. The poses of the weapon are those of its own sights |
| `WeaponTemplate.rail <weapon> <type> <rail>` | what the weapon takes |
| `WeaponTemplate.geometry <weapon> <type> <mesh>` | with an accessory of that type it has this mesh: a rifle without its iron sights under a scope |
| `WeaponTemplate.variant <weapon> <a+b> <weapon>` | the mod has that one already: nothing is made |

A line that cannot be understood is written to the error output (`Accessories: ...`) and left out. The rest counts.

## The mesh of an accessory

A `SimpleObject` with a `BundledMesh`, made like the mesh of a weapon and in the weapon's own space, so that its place is `0/0/0`:

- Geometry 0 is what the player sees in his own hands. Its second level of detail is shown while he aims, when the accessory sets `zoom.zoomLod 1`: that is
  where a scope is open, or has clear glass. The weapon itself needs no second one.
- Geometry 1 is what everybody else sees, on a soldier. In the weapons of a mod it often has another origin, a few millimetres away. The accessory follows
  the weapon from one to the other. With one geometry only, that one is used for both.

Textures without a path are looked for in `textures/` beside the `.con` that makes the mesh. A rifle without its sights
(`WeaponTemplate.geometry`) therefore belongs into the folder of the rifle.

## What is made

`usrif_scarh` with `acog` and `silencer` is `usrif_scarh__acog__silencer`: the weapon's `.con` and what it includes from its own folder, without
the lines about its mesh, which is there already. A template of these files that an accessory changes gets a name of its own
(`S_usrif_scarh__silencer_Fire1P`), so that a silencer does not change the sounds of the weapon without one; what no accessory changes stays that
of the weapon. Files that are included with arguments (`include ../../common/deviation.con "assaultrifle" "iron"`) are read by the console where
they stand; a factor on a value that only they know is applied when the weapon is made.

Every accessory is put on every weapon that takes it once while the level loads (16 ms for 5 accessories on 49 weapons): the engine reads meshes and
sounds only then. After that a weapon is made when somebody first takes it, in 4 to 6 ms, at most 64 on one level. They go with the level.

## Who decides

The server (`openbf2.kits.accessories`, on by default, and "Accessories" among the match rules). It takes what fits: known accessories with a rail of
that weapon, the first of each type. A client whose mod has other accessories than the server gets none, and sees weapons without them
(`printOf`). A retail client gets and sees the weapon as the mod has it.

Kills, scores and scripts count for the weapon of the mod: its number goes over the network, and `templateName` in Python is its name
(`baseOf`).

Bots put them on, too (`openbf2.kits.bots`): of each type nothing, twice as often as any one of them. What an accessory says about
`aiTemplate` tells them how far they shoot with it.

## Commands

| Command | |
|---|---|
| `openbf2.kits.accessories 0/1` | accessories on this server |
| `openbf2.kits.wish "2 3:usrif_scarh+acog+silencer"` | for trying: the class, the place, the weapon and what is on it |

Tests: `bf2_weapon_accessories_check`, `bf2_kit_lists_check`. Code: `Game/Kits/Accessories`, `Game/Kits/WeaponVariants`.
