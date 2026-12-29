# Effects of a mod

`[CHOSEN, not recovered]`. Smoke, fire, sparks, dust: the files of 2005 say how many particles there are, how fast they are and how they fade. The engine reads all of that as it always did, and
a few more lines on the same templates. With them an effect can throw everything out at once, follow a curve, swirl, run along the ground, or begin another effect where it lands; and with
Direct3D 12 the graphics card adds clods and sparks by the thousand and gives smoke light and shade.

A mod turns them on with `openbf2.effects.lines 1` in its `openbf2.con` ([functions of a mod](mod-functions.md)). Without that line, and for every template that has none of them, everything is as in
the original game. That game says that it does not know such a line and goes on: one set of files serves both.

Everything lies in the mod: templates, textures, numbers. The engine has no effect, no texture and no name of its own.

## The lines

They stand on a `SpriteParticleSystem`, as `ObjectTemplate.fx...`. A line may be left out; what is out of bounds is reported in `OpenBF2.log` with its file and line, and does nothing.

```
ObjectTemplate.create SpriteParticleSystem em_shell_clods
ObjectTemplate.textureName objects/effects/textures/clods
ObjectTemplate.emitSpeed 18
ObjectTemplate.gravity -9.8
ObjectTemplate.collisionEnable 1
ObjectTemplate.fx.shape cone 38 0.9
ObjectTemplate.fx.burst 0 45
ObjectTemplate.fx.on hit e_dust_small 0.3 10
```

**Where and when they are born**

| Line | Default | Meaning |
|---|---|---|
| `fx.burst <seconds> <many>` | | So many at once at that time. Several lines add up, eight at the most. `emitFrequency 0` beside it: nothing else is born |
| `fx.perMetre <many>` | 0 | For each metre that it moves, in place of `emitFrequency`: no gaps behind a fast vehicle |
| `fx.shape cone <degrees> [radius]` | | In place of `emitterType`. A spray around `emitDirection`: those from farther out also fly farther out |
| `fx.shape ring <radius> [width]` | | Around `emitDirection`, and away from its middle |
| `fx.shape disc <radius>` | | On a disc, along `emitDirection` |
| `fx.shape line <length>` | | On a line across it |
| `fx.shape camera <wide> [high]` | | In a box around the eye: ash, dust in the air |
| `fx.fromGround <metres>` | 0 | On the ground or the water under the source, and only while it is no higher than that: the dust that the blast of a gun raises, the wash of a rotor |

**How they move**

| Line | Default | Meaning |
|---|---|---|
| `fx.turbulence <m/s2> [metres]` | 0 | Eddies, how hard they pull and how large they are |
| `fx.vortex <turns a second> [metres]` | 0 | They go round the upright axis of the source, slower outside of that radius |
| `fx.hugGround <0 to 1>` | 0 | They stay low and run along the ground, up and down with it |
| `fx.walls <metres>` | 0 | Walls and ceilings stop them, up to 14 m from their source, move away from one that they grow into, and are no larger than the room they are in: the smoke of a shell that bursts in a house fills the house and comes out of its windows. A part of the effect that would lie beyond a ceiling or a wall, seen from where it bursts, begins on this side of it, and so does its light. Clods and sparks bounce off them, also those of `fx.decor` on the graphics card, and so does what a `ParticleSystemEmitter` throws about when the effect that it carries has this line. The room is worked out beside the game in some hundredths of a second and kept for the next effect there; in the open it costs nothing |

**How they look**

| Line | Default | Meaning |
|---|---|---|
| `fx.curve size <time/value> ...` | | In place of `sizeGraph`: up to nine points, time 0 is birth and 1 the end |
| `fx.curve opacity <time/value> ...` | | In place of `transparencyGraph` |
| `fx.stretch <seconds>` | 0 | As long as the way that it flies in this time, and along it: sparks, drops. Its texture is not turned |
| `fx.groundColor <0 to 1>` | 0 | How much of the colour of the ground where it begins it takes on: one shell for every map. `color1` and `color2` say how bright; 0.5 is as bright as that ground |
| `fx.temperature <from> <to>` | | Degrees above absolute zero: the colour and the light of something so hot, in place of `color1` and `color2`. A spark goes from 2700 to 1100 |

**What follows**

`fx.when <dry, wet, rain, snow, day, night, water, air> ...`: only while one of these is so, something is born. With more lines each of them has to be so. `fx.when dry` keeps dust down when it
rains and as long as the ground is wet after it; `fx.when water` is for bubbles, `fx.when rain` for steam on a hot wreck. With `fx.fromGround` `water` and `air` say what lies under the source: spray over a lake and dust over a field.

`fx.drive <count, size, opacity, speed, life> <speed, height, wind, rain, wet, engine, heat, damage, ammo> <from> <to> <least> <most>`: times `least` when the second one is `from` or less, times `most` when it is `to` or more, and
in between in between. `fx.drive count speed 2 15 0 1` raises no dust behind a car that stands and all of it from 15 m/s on; `fx.drive opacity height 3 25 1 0` is the wash of a rotor that goes with its
height. The speed is that of the source in m/s, the height its own over the ground or the water in metres, rain and wet go from 0 to 1. Six lines on a template.

`engine`, `heat`, `damage` and `ammo` are of what the effect hangs on, 0 to 1 as well: how hard the engine of the vehicle works (0 when it is off, a quarter when it only runs), how hot the barrel of the
weapon is (`fx.heat`), how much of its life the vehicle has lost, how full the magazine is. `fx.drive opacity engine 0.2 1 0.1 1` is an exhaust that goes with the throttle.

`fx.on <birth, hit, death> <effect> [chance] [many]`: another `EffectBundle` begins where one is born, touches the ground or is gone; `many` a second at the most (12). Six lines on a template. A
clod that lands raises its own dust.

`fx.beam <metres> [width]`: one picture instead of many, from the source along `emitDirection` to the first thing there, no longer than that: a laser, the light of a lamp in mist, a wire. The top of its
texture lies at the far end. It is there for as long as the source plays; `emitFrequency` does not count, and its colour, its cover and their graphs go by `timeToLive`, again and again. What carries
the effect does not stop it. `fx.fromRay <metres>`: sprites that begin where such a line ends, and none where it meets nothing: the dot of a laser (`emitFrequency 60`, `timeToLive 0.05`), sparks where it cuts.

`fx.mark <decal> [times]` on an `EffectBundle`: when it begins it leaves this `Decal` on the ground under it, so many times as large as its `size`: a crater, soot, a splash. It lies along the slope,
turned by chance. On buildings and vehicles it leaves none; the decals of the materials (`MaterialManager`) come there as before, and on the ground beside this one.

`fx.trail <system>` on a `MeshParticleSystem`: each piece leaves this `SpriteParticleSystem` behind it, as many for each metre as its `fx.perMetre` says (2): debris that smokes. Give that system
`emitFrequency 0`. All the pieces share one source, so fifty of them cost what one does. `fx.on` is there for meshes as well.

With `openbf2.effects.lines 1` what bounces (`collisionEnable`) finds the ground, the roof or the road that lies under its effect when it begins. In 2005 only the effects of an impact and of wheels had one:
the pieces of a vehicle that blew up fell through the ground.

All of these are the same in every renderer.

## Rounds

| Line on a `GenericProjectile` | Default | Meaning |
|---|---|---|
| `tracer.effect <effect>` | | This effect flies with each tracer, beside its mesh, or alone when the round has no `tracerTemplate`. The z axis is the way it flies: `emitDirection 0/0/-1` is behind it |
| `tracer.visibleFrom <metres>` | 0 | Nearer to the muzzle than that nothing of the tracer is seen |
| `tracer.burn <seconds>` | 0 | After that it goes out; 0: never |
| `tracer.ricochet <chance> <effect> [degrees]` | | A tracer that strikes flatter than that (20) begins this effect there with that chance; its y axis is the way that it glances off |

`tracerTemplate`, `tracerInterval`, `tracerScaler` and the others of 2005 count as before. None of this changes where a round flies or what it does.

### Tracers that shine

With `tracer.color` a tracer is a line of light and no longer a mesh: white where it burns however thin it looks, in its own colour around that and towards its tail, with a halo. It looks right from every side: whoever fires sees it leave his
muzzle and go out to his target, whoever stands before it sees a bright point come nearer. It flies all the way to where it strikes, even when that is nearer than one step of the simulation, and
may glance off. With Direct3D 12 and `openbf2.lamps.many 1` it lights the ground and the walls that it flies past ([lamps](lamps.md)).

The lines stand on the tracer itself, once for all rounds that name it (`tracerTemplate p_tracer_y`: `ObjectTemplate.activeSafe Particle p_tracer_y`), or on one `GenericProjectile`, whose own lines
come first. `tracer.visibleFrom` and `tracer.burn` may stand on either.

| Line | Default | Meaning |
|---|---|---|
| `tracer.color <red/green/blue> [bright]` | | Turns it into light, in this colour |
| `tracer.width <centimetres>` | 7 | How thick what burns is, for a round with `tracerSizeModifier 1`. That line of 2005 goes on saying which round is a thin one: 0.2 makes it a third as thick, 2 half as thick again, and its glow and how far it lights go along. Whoever fires sees a hair before a rifle and a beam before the gun of a tank. Far away it is never thinner than a point of the picture |
| `tracer.length <seconds>` | 0.02 | As long as the way that it flies in this time. One's own is longer for a moment, back to the muzzle |
| `tracer.halo <times> [bright]` | 13 0.8 | Its halo: how many times as wide, how bright |
| `tracer.glow <strength> [size]` | 1 1 | Its light spills over whatever is about it in the picture, as in an eye or a lens, as long as one sees where it comes from: how strongly, how far. It carries across a valley, and is stronger in the middle of the day. 0: not at all. That of all tracers is drawn in one small picture: sixty of them at once take 0.4 ms of an RTX 4070 Ti at 3440x1440. Direct3D 11 and 12 |
| `tracer.light <metres> [bright]` | 0 1 | How far, and how brightly, it lights what it flies past: well seen at night, hardly by day; Direct3D 12 |
| `tracer.smoke <seconds> [covers] [metres]` | 0 0.4 0.35 | A thread of smoke behind it from the muzzle on, for shells: it hangs there so long, gets as wide as this and thins out |
| `tracer.flicker <0 to 1>` | 0.15 | How unsteady it burns |
| `tracer.glance <chance> [degrees] [speed] [seconds]` | 0 20 0.4 0.9 | It glances off what it strikes flatter than that angle, with that chance and that part of its speed, falls, and goes out |

A file with these lines has to come after the one that makes the tracer: `activeSafe` finds what is there already. `openbf2.effects.tracer <round or tracer> <x/y/z> <x/y/z> [metres a second] [seconds]`
on the console flies one from a place to another, again after so many seconds, until `openbf2.effects.stop`.

## Of a weapon

| Line on a `GenericFireArm` | Default | Meaning |
|---|---|---|
| `fx.play fire <effect> [x/y/z]` | | With each shot |
| `fx.play hot <effect> [x/y/z]` | | For as long as its barrel is hot: smoke that rises from it after a long burst |
| `fx.heat <shots> [seconds]` | 25 8 | After so many shots in a row it is hot, and so long it takes to cool |

It plays where the muzzle effect of the weapon is, that of first person for whoever holds it, or at `x/y/z` in the space of the weapon. Eight of them on one. `openbf2.effects.barrel <effect> [shots]
[seconds]` in `openbf2.con` gives every weapon without such lines a hot barrel; `0` takes it away.

## With Direct3D 12

The other renderers leave these lines out. What hides somebody hides them everywhere: size, life and cover of a cloud never depend on the renderer.

### On the graphics card

| Line | Default | Meaning |
|---|---|---|
| `fx.decor 1` | 0 | It only decorates: the engine may make more of it, or less. Never for smoke that hides somebody |
| `fx.count <times>` | 1 | So many times as many |
| `fx.solid 1` | 0 | It hides what is behind it, like a stone: its edge is where the texture covers a third |
| `fx.rest <seconds>` | 0 | With `collisionEnable`: so long it lies where it fell, then it goes into the ground |

A template with `fx.decor 1` that is additive or has `fx.solid 1` is moved and drawn by the graphics card. The engine makes the few that its files ask for, with everything said above; the card makes
the others of them, a little different each. Where something follows (`fx.on hit`, `death`), it follows the few. They fall, brake, swirl and blow as the others do, and bounce off what one sees on the screen: ground, walls, vehicles, people. Beyond 60 metres it makes
fewer. There is room for 262,144 of them, 32,768 of one template. Without Direct3D 12 there are the few, and they bounce on the ground under their source, as in 2005.

### Light, movement, soft edges

| Line | Default | Meaning |
|---|---|---|
| `fx.lit <0 to 1>` | 0 | How much of the light of the level it takes, at least; `lightAffectionFactor` counts as well |
| `fx.reliefMap <a> <b>` | | Two textures that say how much light comes through to the eye. `a`: from the right, the left, above, and what it covers; `b`: from below, from the eye, from behind |
| `fx.glow <strength>` | 0 | Flames within the smoke: how brightly they shine that the fourth channel of `b` holds |
| `fx.haze <part>` | 0 | It is not seen and bends what is behind it, by so much of the height of the picture at 10 metres: hot air, the front of a blast. Red and green of its texture say where to (a half is nowhere), blue how much, and alpha is 0: a renderer that does not know the line shows nothing |
| `fx.motionMap <texture> [far]` | 0.05 | How the smoke moves from one picture of its sheet to the next: red across, green down, a half is standing still; `far`: the most of it, of the width of a picture |
| `fx.softEdge <metres>` | 0 | It thins out where it comes so near to something. No more than 0.3 without `fx.decor` |

Smoke with one of these lines also takes the light of the lamps, flashes and fires near by, the eight that count most: a `LightSource` in the same effect lights its smoke from within.

The sheets of `reliefMap` and `motionMap` have as many columns and rows as that of `textureName`. Their pictures are seen whole; of that of `textureName` the game shows the middle, seven tenths of its
width, so that a turned one has no corners. `tools/effects/simulate.py` and `sheet.py` make all four with Blender: a burst of earth, a puff, a fire that goes round and round, a ball of
burning fuel.

## One effect for another

`ObjectTemplate.fx.scale <times>` on an `EffectBundle` that has the other one in it makes a smaller or a larger one of it: `addTemplate e_shell` and `fx.scale 0.35` is a grenade. Its places and
sprites are so many times as large, and what flies is faster and lasts longer by the root of that: small ones are short and dry, large ones slow. Models, trails, sources of
sources with all that they make, debris on the graphics card, `fx.perMetre` and what the air takes away go along; a lamp of the effect reaches farther, but not as many times as far.

`openbf2.effects.replace <old> <new> [meshes]` in `openbf2.con`: wherever the mod asks for `<old>`, on weapons, vehicles, in levels, `<new>` begins. One line changes every shell of a mod, and
taking it away brings the old one back.

Of the old one and the new one the longer life counts, and that of the old one when only one of them ends by itself or when something in the old one acts: a fire of half a minute stays one.

Only what one sees is replaced. The sounds of the old one stay, `S_<old>_Start` unless the new one has its own, and the effects in it that are nothing but sounds; so does what does something in the
game, such as the part of a fire that burns whoever stands in it. With `meshes` at the end the parts of the old one that are models (`MeshParticleSystem`) fly as well: a tank that blows up
throws its own plates and wheels out of a new fire.

A round that explodes begins two effects: its own, `detonation.endEffectTemplate`, and that of the ground or the wall that it strikes, from `MaterialManager`. A grenade in the grass is `e_exp_grenade` and
`e_mexp_grenade_grass`. Take one of them away and the other one still plays; put the same new one in the place of both and it plays twice. With `+` a line is about the two together:

```
openbf2.effects.replace e_exp_grenade+e_mexp_grenade_grass e_my_grenade
openbf2.effects.replace e_exp_artillery+e_mexp_xl_dirt e_my_shell
openbf2.effects.replace e_exp_bomb+e_mexp_xl_dirt e_my_bomb
```

One effect begins, once, upright on what was struck, and the sounds of both stay. So a bomb and a shell need not look the same on the same ground, and on a wall, in water or in the air, where there is no line
for the two, everything is as it was.

## While you make one

In a match of your own computer, from the console:

| Command | Meaning |
|---|---|
| `openbf2.effects.load <file>` | Reads the `ObjectTemplate.` lines of a file that lies anywhere on this computer, and again whenever it is saved. New templates work as well |
| `openbf2.effects.play <effect> [metres] [m/s] [seconds]` | Plays it on the ground before you, 12 metres away. With a speed it comes from behind and flies past. With seconds it begins again and again |
| `openbf2.effects.play <effect> <x/y/z> [any] [seconds]` | Plays it there in the world, and those that were put somewhere before it stay: a lamp here, a fire there. `openbf2.effects.stop` takes them all away |
| `openbf2.effects.stop` | Ends that |
| `openbf2.effects.speed <0 to 4>` | How fast all effects go: 0.1 is slow motion, 0 stands still |
| `openbf2.effects.live` | How many sprites there are now |
| `openbf2.effects.card <0, 1>` | 0: as without Direct3D 12 |

Saving the file is enough: the effect that plays begins anew with what the file says now.

## What hides

An explosion throws up so much dust that nobody sees anything, but the bots of 2005 see through it. With `openbf2.effects.hide 1` in `openbf2.con` they do not, and the names of enemies go as well, for as
long as it hangs there. Nobody follows ten thousand particles for that. When an effect is played for the first time, `Code/BF2/Game/Effects/EffectVeil.cpp` lets some fifty of each of its sources fly by
their own lines (how many, how large, how fast, how long, how much they cover) and keeps a ball for each fifth of a second: where it is, how large and how deep. The four sources that hide most count. A
server has no pictures. `openbf2.effects.cover <texture> <depth>` says how deep one is over its whole card (the mean of -ln(1 - alpha)); one that nobody has said is 0.14, the mean of those of AIX. `ModKit/measure_covers.py
<folder of the mod>` reads the pictures and writes these lines into a file that `openbf2.con` runs. `Sorted` cards hide; `Additive` ones, meshes, trails and what has `fx.decor` or `fx.haze` do not.

| Line, on an `EffectBundle` | Meaning |
|---|---|
| `fx.hides 0` | It never hides anybody |
| `fx.hides 1.5` | So many times as much as its particles say |
| `fx.hides 12/3/4` | A ball of 12 m, for three seconds, gone after four more |

It is the explosion of a round, its own effect and that of the ground, or the one that `openbf2.effects.replace` puts in their place, and what a vehicle or anything else with armour plays when it blows up, a fire
that lasts included. Not yet: the smoke of a damaged engine, the dust of wheels and tracks. Dust does not go through walls, and the wind takes along
what it takes along of the particles. `Code/BF2/Game/Effects/EffectVeils.cpp`; what is left to see is one sum with smoke: `smoke::sight` ([smoke](smoke-volume.md)).

## Dust that fills a place

Sprites know nothing of the room they are in. With `openbf2.smoke.volume 1` an explosion throws up dust of another kind, that is [smoke](smoke-volume.md) in everything: it fills the room that the shell bursts
in, stops at its walls, leaves by the door, throws a shadow, hides the same from everybody in both renderers, and a second shell tears a hole in it.

| Line, on an `EffectBundle` | Meaning |
|---|---|
| `fx.cloud 420` | So many cubic metres of it, up to 1500 |
| `fx.cloud 420 0.7/1.2/6 0.1` | It grows for 0.7 s, stays for 1.2 s and is gone after six more; how warm it is: -1 creeps along the ground, 1 climbs |
| `fx.cloudColor 0.76/0.68/0.56 0.35` | Its colour, and how much it takes of the colour of the ground there (the hue; the lightness stays). Dust is paler than the ground that it comes from: with all of its colour nobody sees it in front of it |

Clods, sparks and the flash stay with the particles; the cards of dust that it takes the place of are the modder's to take out. `fx.scale` makes it larger with the rest. An effect that is made of others has the
dust of the first of them that says so. What its particles hide by `openbf2.effects.hide` does not count on top of it, unless `fx.hides` says how much. No more than twelve of them hang in a level at a time, and nobody
is shown one farther than 400 m away. The server and each player work it out for themselves, from the same place and the same numbers.

## Room

The original has room for 1000 sprites, trails apart; a fight asks for more and smoke is missing. The engine has eight times that. `openbf2.effects.room <1 to 16>` changes it from the next level on, 0
is the engine's own choice. `openbf2.effects.fast 0` draws them the way of 2005, for a comparison; the picture is the same. See also [retail fixes](retail-fixes.md), "Smoke that is missing in a fight",
"The trail of what comes from behind" and "A fire that one turns back to".

`OPENBF2_EFFECTS_TRACE=1` in the environment writes a line a second: how many there are, the most in this second, how many were refused.

## Where it lives

| File | What |
|---|---|
| `Code/BF2/Game/Effects/EffectBook` | Every line of an effect, those of 2005 as well: arguments, bounds, unit, help. It depends on nothing of the engine; an editor compiles it as it is |
| `Code/BF2/Game/Effects/EffectStore` | What the mod says about each template |
| `Code/BF2/Game/Effects/EffectEngine`, `EffectBench` | The console, reading again, playing |
| `Code/BF2/RendMisc/EffectLines.h` | What of that the renderer gets, by events of category 11 |
| `Code/BF2/Geom/ParticleSystem/ParticleLines*.inl` | Birth, movement, curves |
| `Code/BF2/Geom/ParticleSystem/ParticleCard.inl`, `CardParticles`; `Code/Shaders/openbf2_cardparticles.*` | On the graphics card |
| `Code/BF2/Geom/ParticleSystem/ParticleLook.inl`; `Code/Shaders/openbf2_particles.fx` | Light, movement, soft edges |
| `Code/BF2/Geom/ParticleSystem/ParticleHaze.inl`; `Code/Shaders/openbf2_haze.fx` | Hot air |
| `Code/BF2/Platform/Gfx11/CardPrograms.h` | Programs that the card runs without drawing, for any part of the engine |

The faster drawing (`ParticleRendererFast.inl`) comes from BF2CE, GPL-3.0.
