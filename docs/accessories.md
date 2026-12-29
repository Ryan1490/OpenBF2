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
| `.eyePoint <x/y/z>` | where his eye is while he aims, in the space of the accessory's mesh: right, up and ahead in metres. The same for every weapon |
| `.eye <x/y/z/angle>` | instead of that, for one weapon alone: how the weapon moves in the view when he aims: right, up and ahead in metres, and round his eye, nose down, in degrees. The poses of the weapon are those of its own sights |
| `.dot <picture> <x/y/z> <glass> <degrees> [r/g/b]` | what shines in the glass of a sight: see below |
| `.laser <x/y/z> [r/g/b] [metres] [infrared]`, `.lamp <x/y/z> [r/g/b] [metres] [degrees] [infrared]` | what comes out of it: see "Lasers and lamps". With `infrared` at the end only who has goggles sees it ([visions](visions.md)) |
| `.view night [gain] [r/g/b]`, `.view <script> <script>` | how the world looks through it: see "A sight for the night" |
| `.weapon <item>` | this weapon comes with it, in the place of the kit that its own files give it: a grenade launcher under the barrel, whose tube is a `.part` |
| `.texture <file> <file>` | the mesh of the weapon has the second one wherever it has the first: see "Other colours" |
| `WeaponTemplate.rail <weapon> <type> <rail> [x/y/z]` | what the weapon takes, and where on it the origin of an accessory comes to lie |
| `WeaponTemplate.place <weapon> <accessory> <x/y/z>` | another place for one of them |
| `WeaponTemplate.eyePoint <weapon> <x/y/z/angle>` | where his eye is behind the weapon's own sights, in the space of the weapon, and by how many degrees its nose points up then |
| `WeaponTemplate.dot <weapon> <picture> <x/y/z> <glass> <degrees> [r/g/b]` | the same for a sight that is a part of the weapon's own mesh |
| `WeaponTemplate.laser`, `.lamp`, `.view <weapon> ...` | the same for what is a part of the weapon's own mesh |
| `WeaponTemplate.texture <weapon> <accessory> <file> <file>` | textures of that weapon alone with that accessory |
| `WeaponTemplate.hide <weapon> <type> <x/y/z> <x/y/z>` | with an accessory of that type, what lies in this box of the weapon is not there: iron sights under a scope. Several lines are allowed |
| `WeaponTemplate.geometry <weapon> <type> <mesh>` | or it has another mesh then |
| `WeaponTemplate.variant <weapon> <a+b> <weapon>` | the mod has that one already: nothing is made |

A line that cannot be understood is written to the error output (`Accessories: ...`) and left out. The rest counts.

## One mesh for every weapon

A mod that has a copy of each rifle for each sight has the same sight many times. Once is enough:

```
AccessoryTemplate.create acog optic
AccessoryTemplate.fits picatinny
AccessoryTemplate.part acog_piece
AccessoryTemplate.eyePoint 0/0.028/-0.12

WeaponTemplate.rail usrif_scarh optic picatinny 0/0.0995/-0.07
WeaponTemplate.eyePoint usrif_scarh 0/0.1428/-0.2192/0.59
WeaponTemplate.rail usrif_m4 optic picatinny 0/0.052/-0.05
WeaponTemplate.eyePoint usrif_m4 0/0.0951/-0.2010/0.4
```

Iron sights that would stand in the scope are in a box or two:

```
WeaponTemplate.hide usrif_scarh optic -0.03/0.1/-0.2 0.03/0.16/-0.12
WeaponTemplate.hide usrif_scarh optic -0.03/0.1/0.2 0.03/0.16/0.28
```

The engine makes the mesh without them out of the weapon's own when the level loads (`GeometryTemplate.meshOf` and `hideBox`, which it writes itself), so
the mod needs no other file. What others see of the weapon is cut at the same place, also when that mesh lies some millimetres away.

The sight says where the eye belongs behind it, the weapon where its rail is and where the eye is behind its own sights. How the weapon has to move when
somebody aims with the one on the other follows from that, and the sight points straight ahead (`aimedWith`).

## What one sees in the glass

A red dot in the interface stays in the middle of the screen, also when the weapon sways. The mark of a real sight is seen in the glass alone, in the
direction in which the weapon points:

```
AccessoryTemplate.dot menu/hud/texture/ingame/crosshair/eotech_ret.dds 0/0.031/0.02 0.014/0.011 4.3 1/0.15/0.1
AccessoryTemplate.set weaponHud.altGuiIndex 0
```

- the picture: any file of the game; its alpha is the shape;
- the middle of the glass in the space of the accessory's mesh: right, up and ahead in metres. As high as `eyePoint`, or the picture is not in the
  middle of it;
- half of the glass in metres: one number for a round one, `width/height` for the others. Nothing of the picture is seen outside;
- how high the picture is as the eye sees it, in degrees; its width follows from its own shape. In the view of the weapon the screen is 47 degrees high, so
  a picture that is 52 units high in the interface has 4.3 of them, and one of 308 has 25.2;
- its colour, 0 to 1, or `crosshair`: the one which the player has chosen for his crosshair. It shines: no shadow falls on it.

The line can be there up to four times, for the marks of a telescope and what shines on them; the last one lies on top.

The picture stays on the target while the weapon moves to the side, goes with the weapon when that turns, and is gone when the glass is not before the
eye. What is nearer to the eye than the glass hides it, whether the shaders of the mod write a plain or a logarithmic depth. Bullets go where they always
went: to the middle of the view. The second line above takes the dot out of the interface.

`WeaponTemplate.dot` does the same for a weapon that a mod has with its sight on. With `WeaponTemplate.eyePoint` and its fourth number the engine knows how
far the weapon points up while he aims, and has the sight look straight ahead.

## Lasers and lamps

```
AccessoryTemplate.create peq side
AccessoryTemplate.fits picatinny
AccessoryTemplate.part peq_piece
AccessoryTemplate.laser 0/0.01/0.04 1/0.06/0.03 200
AccessoryTemplate.lamp 0.02/0.01/0.04 1/0.95/0.85 40 36
WeaponTemplate.rail usrif_scarh side picatinny 0.03/0.055/0.35
```

Where it comes out, in the space of the accessory; its colour; how far it goes in metres; and of a lamp its whole cone in degrees. All but the first can be
left out: a laser is red and goes 200 m, a lamp goes 40 m with 36 degrees. A weapon has four at most.

- **His own**: held still, the dot of a laser lies where bullets go. When the weapon moves, with his steps, a shot or a new magazine, the dot goes with it.
- **Others** see where it falls, a thin line near the weapon, and a glare when it shines into their eyes. Each player who has OpenBF2 sees this; a retail client
  sees nothing of it.
- The light of a lamp is a dynamic light of the game a little before what it falls on. The six nearest light up something: his own first.
- **What it costs**: how far a ray goes is one question to the world, as for a shot. Of the others, only soldiers whose rays can be in the picture are asked
  about, at most three in each picture: near ones about ten times a second, those 300 m away once or twice. In between the dot glides over the flat thing that
  it fell on.
- Whatever stops a bullet stops light. A line that lies in the smoke of a grenade is not hidden by it. Rain, snow and mist ([Weather](weather.md)) leave as much
  of it as of whoever holds the weapon.
- **On and off**: the key for flares and smoke (`c_PIFlareFire`, X), which does nothing on foot in the game. In a mod whose weapons shine it gets X on foot as
  well, unless something else is on that; the options page has it as "Laser and lamp of the weapon". The server keeps it with the kit and tells the
  others with what is in that (`KitContentsEvent`).

## Any other effect

```
AccessoryTemplate.effect e_my_strobe 0/0.03/0.1 on
WeaponTemplate.effect usrif_m4 e_my_smoke 0/0.05/0.62 hot
```

An `EffectBundle` of the mod that hangs on the weapon: a strobe light, a chemical light, smoke, a spark. After it stands where, and when: `on` with lasers and lamps, by the same key, which is what counts
without a word; `always` while the weapon is in somebody's hands; `fire` with each shot; `hot` as long as its barrel is ([Effects](effects.md), "Of a weapon"). Four on a weapon. Everybody sees it who has
OpenBF2; an effect that others alone shall see has `ObjectTemplate.showInFirstPerson 0` on its parts. It needs `openbf2.effects.lines 1`.

## A sight for the night

```
AccessoryTemplate.dot menu/hud/texture/ingame/crosshair/eotech_ret.dds 0/0.1312/-0.1117 0.0147/0.0117 4.2
AccessoryTemplate.view night 40 0.35/1/0.45
```

The world is brighter in the glass of its `.dot`, in one colour and with the grain of such a device; round the glass it stays as it is. The device finds its
gain by itself from what is seen through it: hardly any by day, and that many times at most in the dark (40 when it is left out). Bright places do not blind.
The renderer does it by itself: nothing is asked of the shaders of the mod.

With two scripts instead, `AccessoryTemplate.view scripts/heat_on.con scripts/heat_off.con`, the first one runs when he begins to aim through it and the second one
when he stops, dies or changes the weapon. That is for mods whose shaders have a view of their own, such as the thermal sights of Project Reality.

## Other colours

```
AccessoryTemplate.create sand camo
AccessoryTemplate.fits paint
WeaponTemplate.rail usrif_scarh camo paint
WeaponTemplate.texture usrif_scarh sand usrif_scarh_c.dds usrif_scarh_sand_c.dds
```

The mesh is the same one, with other files in the places of some textures: no copy of it is loaded, and a texture only when somebody sees it. The first name is
that of a file on the mesh, with as much of its folder as one likes; the second one without a folder is looked for among the textures of that mesh. One that is
not there is told in the renderer's log, and the weapon stays as it is.

The page of the spawn and the arsenal show the weapon in its slot with the colours that are on it. A mod has one picture of a weapon, so that one is drawn
(`Menu/Modern/ModernMenuWeaponArt`, tested by `Code/Tests/weapon_art.cpp`): the first level of the mesh that he sees himself, from its right side, with those
textures. Its files are read and it is drawn beside the game, once for each weapon with what is on it (`ModernMenuPainting`); until then the picture of the mod is there.
It lies as that picture does: whether the barrel of the mod's icon points to the left, as in Battlefield 2, or to the right is seen from its outline (`looksRight`). The same picture is in the list of what may go into the slot, on the weapon that he has chosen.

Without one the weapon looks as it always did. That can be a camouflage as well: with `texturemanager.customTextureSuffix Forest` in a level, the game loads
`usrif_scarh_c_forest.dds` wherever there is one. These files are the same ones: a mod that has them for its levels can offer them all. With a colour that he has chosen,
the parts of the weapon for which it has no file are as they were made, and not in the camouflage of the level: a silencer without a file for the night is black, not green.

## The mesh of an accessory

A `SimpleObject` with a `BundledMesh`, made like the mesh of a weapon: in the space of one weapon, so that its place there is `0/0/0`, or with its origin where
it is clamped on a rail:

- Geometry 0 is what the player sees in his own hands. Its second level of detail is shown while he aims, when the accessory sets `zoom.zoomLod 1`: that is
  where a scope is open, or has clear glass. The weapon itself needs no second one.
- Geometry 1 is what everybody else sees, on a soldier. With one geometry only, that one is used for both. In the weapons of a mod it often lies some
  centimetres away in its space, on each weapon elsewhere. The engine measures that on the weapon and on the accessory, by the middles of the two
  geometries, and puts the accessory where it belongs: one place is enough, that on his own mesh (`standOn`).

Textures without a path are looked for in `textures/` beside the `.con` that makes the mesh. A rifle without its sights
(`WeaponTemplate.geometry`) therefore belongs into the folder of the rifle.

## What is made

`usrif_scarh` with `acog` and `silencer` is `usrif_scarh__acog__silencer`: the weapon's `.con` and what it includes from its own folder, without
the lines about its mesh, which is there already. A template of these files that an accessory changes gets a name of its own
(`S_usrif_scarh__silencer_Fire1P`), so that a silencer does not change the sounds of the weapon without one; what no accessory changes stays that
of the weapon. The game asks a weapon for each of its sounds by name when it fires, loads or is taken out (`S_<weapon>_<which>`, `SimpleObjectTemplate::createSoundFromTemplate`), and
no weapon that is made has one of its own name: it gets the sound that hangs on its template, and where there is none there that of the weapon with its mesh (`kits::soundOf`).
`BF2_SOUND_LOG=1` writes each sound that was asked for and has no file to `SoundMissing.log`. Files that are included with arguments (`include ../../common/deviation.con "assaultrifle" "iron"`) are read by the console where
they stand; a factor on a value that only they know is applied when the weapon is made.

Every accessory is put on every weapon that takes it once while the level loads (16 ms for 5 accessories on 49 weapons): the engine reads meshes and
sounds only then. After that a weapon is made when somebody first takes it, in 4 to 6 ms, at most 64 on one level. They go with the level.

## Weapons that the mod has with accessories already

`WeaponTemplate.variant bf4_l85a2 reflex bf4_l85a2_reflex` for each of them is enough to have them on the page: nothing is made, and no accessory needs more
than its name, its type and a title. A kit of the mod may have such a weapon from the start. On the page that is the L85A2 with its Reflex on it, which can
be exchanged or taken off; the kit itself stays as the mod has written it. "None of them" is `none` in a wish (`3:bf4_l85a2_reflex+none`).

A mod may have some of them together alone, `WeaponTemplate.variant usrif_m16a4 acog+silencer usrif_m16a4_acog_s`: whoever takes the scope on the page
gets the silencer with it.

## Who decides

The server (`openbf2.kits.accessories`: a file in `Menu/Accessories` says so by itself, and "Accessories" among the match rules). It takes what fits: known accessories with a rail of
that weapon, the first of each type. A client whose mod has other accessories than the server gets none, and sees weapons without them
(`printOf`). A retail client gets and sees the weapon as the mod has it. What is made here has numbers of its own
(`ObjectTemplateManager::OfItsOwn`): the number of a template is its place in the order in which all were made, and a client without these weapons would
take every later one for another.

Kills, scores and scripts count for the weapon of the mod: its number goes over the network, and `templateName` in Python is its name
(`baseOf`).

What a mod has made already and what is made here go together: with `WeaponTemplate.variant m4 acog m4_acog` and a camouflage of `m4`, a player who wants both gets
`m4_acog` with that camouflage. The engine begins with the variant that has most of what he wants (`startOf`).

Bots put them on, too (`openbf2.kits.bots`): of each type nothing, twice as often as any one of them. What an accessory says about
`aiTemplate` tells them how far they shoot with it.

## Commands

| Command | |
|---|---|
| `openbf2.kits.accessories 0/1` | accessories on this server |
| `openbf2.kits.wish "2 3:usrif_scarh+acog+silencer"` | for trying: the class, the place, the weapon and what is on it |

Tests: `bf2_weapon_accessories_check`, `bf2_weapon_rays_check`, `bf2_sight_dot_check`, `bf2_kit_lists_check`. Code: `Game/Kits/Accessories`, `Game/Kits/WeaponVariants`,
`Game/Kits/WeaponRays`, `RendDX9/SightDotDraw.cpp`.
