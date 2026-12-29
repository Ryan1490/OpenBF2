# Weather

Rain, snow, storms, fog, sand, clouds and wind that come and go while a match is played, on the maps as they are.
`[CHOSEN, not recovered]`. The state is in `Game/Weather`, in the game and in the dedicated server; what it does to the
picture is in `Geom/Weather` and `Code/Shaders`, in the client alone.

By default nothing happens: a map keeps the weather it was made with, no value of the game is touched and nothing is sent.

- [Commands](#commands), [the weather of a map](#the-weather-of-a-map) and [how finely it is drawn](#how-finely-it-is-drawn)
- [A weather of one's own](#a-weather-of-ones-own): kinds, climates, sounds, textures, materials, effects and shaders of a mod
- [How the state works](#how-the-state-works), [on the network](#on-the-network), [bots](#bots)
- [In the picture](#in-the-picture), [what one hears](#what-one-hears), [tests](#tests)

## Commands

At the server's console, in `ServerSettings.con`, in the mod's `openbf2.con`, in the scripts of a level or through `rcon exec`. In
a player's own game they work in the console, until others join it: from then on what its host types is refused, for the host plays too. The
rules of the match, scripts, Python and remote administration still set its weather. On somebody else's server they answer that the server
decides, and change nothing.

| Command | Default | Effect |
|---|---|---|
| `openbf2.weather.mode` | `original` | `original`: the map's own. `fixed`: `openbf2.weather.kind`, all the time. `dynamic`: one kind after the other, as the climate of the map has it |
| `openbf2.weather.kind` | `clear` | For `fixed`: `clear`, `cloudy`, `overcast`, `lightRain`, `rain`, `storm`, `lightSnow`, `snow`, `blizzard`, `fog`, `sandstorm`, or one of the mod's |
| `openbf2.weather.call <kind> [seconds]` | | Has this weather come, whatever the mode, in so many seconds; without them in one to three minutes, or in `changeTime`. `0`: at once, and the ground is wet, white or dry as after a while of it. In a match only: before one, `mode` and `kind` say what it begins with |
| `openbf2.weather.stop [seconds]` | | Ends that: back to what the mode says, in the same way |
| `openbf2.weather.then <kind> <when> [minutes] [again]` | | [What comes in the course of the round](#what-comes-in-the-course-of-a-round). `none`: nothing any more; without words: what there is |
| `openbf2.weather.climate` | | A climate by name instead of the map's |
| `openbf2.weather.seed` | 0 | The same number gives the same weather at the same time; 0: another one for each match |
| `openbf2.weather.changeTime` | 0 | Seconds that a change takes; 0: one to three minutes, as drawn |
| `openbf2.weather.light` | 1 | Light rain and snow only: 0 never, 1 while a client is here that cannot see the weather, 2 always |
| `openbf2.weather.from` | -1 | Degrees where the wind and the weather come from: 0 north, 90 east. -1: as the climate has it, or drawn for each match |
| `openbf2.weather.maps` | 1 | 0: what a map [sets itself](#the-weather-of-a-map) does not count. From the next map on |
| `openbf2.weather.restarts` | 0 | 1: the weather begins again with each round |
| `openbf2.weather.log` | 0 | Seconds between two lines about it on stderr. On a client or who hosts, the first time that the ground is wet or white, also which materials of the mod are snow, mud and puddles |
| `openbf2.weather.status` | | What there is now, what comes next, and which materials of the mod are snow, mud and puddles |

What the scripts of a level set ends with the level. A night map keeps its own weather, whatever is set: its
[shaders](engine-shaders.md#night-maps) know of no other. `call` says so there, and the mode that was set goes on with the next level.

The engine's menu has the weather of a match among its [rules](match-rules.md): what the map sets, its original sky without any weather, one
that changes, or one kind for the whole match. A program started for tests (`BF2_MENU_TESTS` in its environment) has a button for it on the
pause page too, and its console is never refused.

## What comes in the course of a round

Snow, and after ten minutes a storm of it for five:

```
openbf2.weather.mode fixed
openbf2.weather.kind snow
openbf2.weather.then blizzard 10 5
```

| | |
|---|---|
| `then blizzard 10` | From the tenth minute of the round to its end |
| `then blizzard 10 5` | For five minutes, then back to what the match began with |
| `then blizzard 10 5 again` | And again after ten minutes without it, as long as the round goes on |
| `then blizzard +10` | Ten minutes after the line before it has come; for the first one, after the beginning of the round |
| `then again +5` | No weather: five minutes after the line before, all of it begins anew, with what the match began with. Shares of the tickets do not come a second time |
| `then storm 50%` | Once a side is down to half of the most tickets that it had in this round. `50% 5`: for five minutes. This comes once |

Up to 16 of these lines; the last one that has come is the one that is there. A short one comes and goes in a quarter of its time, a minute at most, the others as `changeTime`
says. Each round begins anew. The lines work in every mode, also over a map's own weather, and wherever the others do: in the settings of a server, the script of a mod
and `openbf2_weather.con` of a map. Only the server knows of them: a client hears of each weather when it comes. `status` has the minute of the round and the lines.

What the lines of `openbf2.con` of a mod say about the weather counts where nobody has chosen anything. A dedicated server reads its own settings before that file, and they stay
(`weather::modLines`): the line `openbf2.weather.mode original`, which a mod needs so that a match can have another weather, does not take the server's away.

The page of a new match has one of these below its weather: what comes, when, for how long, and whether it comes back ([match-rules.md](match-rules.md)). Chosen there, those of the
map do not count.

## The weather of a map

A map says which weather it has, and makes each kind fit its light and its colours, with the lines that one types in the console. They stand in
**`openbf2_weather.con`, beside its `Init.con` in `server.zip`**. Only this engine opens that file, so the map stays the same for the original
game. The server reads all of it and tells its players the weather, with its strength and its colours: for these they need nothing. The pictures
and the sounds that the file names are not sent. A player has them from the same file in the archive of his own copy of the map, never from one
that lies open beside it, and without it those of the mod or of the engine. What is chosen in the menu for a match comes before it.

```
openbf2.weather.mode dynamic
openbf2.weather.often clear 3
openbf2.weather.often sandstorm 1
openbf2.weather.hold 5 10

rem a desert: its storm of sand has the colour of its ground, and rain leaves the light warm
openbf2.weather.sandColor sandstorm 0.78/0.62/0.42
openbf2.weather.hazeColor rain 0.55/0.5/0.44
openbf2.weather.mapColor all 0.6
```

All of the commands above work there, and these. They are for the map that is loaded: they end with it.

| Command | |
|---|---|
| `openbf2.weather.<part> [<weather>\|all] [<value>]` | One part of a weather, from the table below. Without a name: of the one that is there. Without a value: what it is now. `default` takes back what was set |
| `openbf2.weather.often <weather> <number>` | How often it comes in the mode `dynamic`, 0 for never. The first of these lines begins a climate of the map's own |
| `openbf2.weather.hold <minutes> [<at most>]` | How long one stays in that mode |
| `openbf2.weather.save` | Writes all that is set now as the `openbf2_weather.con` of this map, into `Levels/<map>` of the mod. A file that is there stays: the new one is `openbf2_weather_2.con` |

| Part | Value | |
|---|---|---|
| `cloud` `rain` `snow` `storm` `fog` `sand` | 0 to 1 | How much of each |
| `lightning` | 0 to 60 | Flashes a minute |
| `wind` | 0 to 60 | Metres per second, on top of the map's |
| `mapColor` | 0 to 1 | How much the air and the light keep the hue of the map's own fog and sun. 0: clouds are grey and fog is white, 1: all in the colour of the map |
| `brightness` | 0.25 to 2 | Of the light and of all the colours that are worked out |
| `hazeColor` | a colour | Of the horizon, the distance and the mist on the ground |
| `cloudColor` | a colour | Of a closed sky, from below |
| `lightColor` | a colour | Times the light that is left: `1/1/1` changes nothing, `1/0.9/0.75` is warm. Without one a storm of sand has the light in the colour of the sand |
| `snowColor` | a colour | Of what lies on the ground and of the flakes: ash is `0.35/0.33/0.32` |
| `sandColor` | a colour | Of a storm of sand, and of the horizon in it |
| `color` | a colour | The haze, the clouds and the sand in one |

A colour is `red/green/blue`, 0 to 1 or 0 to 255, or `none`: then the engine works it out from the fog and the sun of the map, as it does without
any of these lines. One is as bright as one sees it by day; a map with a night sky has it as dark as its own. The clear weather has no colours: it is
the sky that the map was made with.

**While one looks at it.** In a game of one's own on the map, `openbf2.weather.call storm 0` brings a weather at once and each of these lines
shows within two seconds. The file can lie open too, as `mods/<mod>/Levels/<map>/openbf2_weather.con` beside the archives: each time that it
is saved in a text editor the match goes by it a second later, without loading the map again. What is wrong with a line stands in the console. When
all is right it goes into `server.zip`; where both are there, the open one is read last. A `call` or a `stop` in the file is obeyed too, each time that
it is read. A dedicated server goes on reading it. The game of a host does not while others play with him: he plays too, and could change the weather
to suit himself. No more than 256 KB of the file count, and no more than 1,000 letters of a line.

**In the editor** (`BF2Editor.exe`) the panel *Level settings* has a group *Weather* for the map and one for each kind, with colours to pick. The view
shows the weather that is being changed or chosen, at once, *In the view now* any other one. Saving the level writes the file; a level that is packed in
archives, as those of the game are, cannot be saved otherwise, but its weather can: the file lies beside them. The ground that the editor makes
editable has the shader of the original editor, without water, snow and the shade of single clouds. It has the light that the clouds leave on the
whole, and mist and sand as if they were the same everywhere. Buildings, trees, roads and sky show all of it.

## How finely it is drawn

On a client, for its own picture. **None of them changes how far one sees**: a player whose card is spared sees no further than the
others.

| Property | Default | Values |
|---|---|---|
| `openbf2.weatherLook.clouds` | 2 | 0 a sheet of clouds; 1, 2, 3 clouds in volume, ever finer |
| `openbf2.weatherLook.cloudShade` | 1 | The shade of the clouds on the ground, on things and on people |
| `openbf2.weatherLook.ground` | 3 | Water and snow on things: 1 colours alone, 2 relief, puddles and splashes, 3 rings of drops, clouds and buildings in the puddles, 4 the same finer |
| `openbf2.weatherLook.tracks` | 2 | Of soles, wheels and explosions in the snow: 0 none, 1 within 25 metres, 2 within 40, 3 within 80 |
| `openbf2.weatherLook.fog` | 4 | The mist on the ground: 1 even, 2 thicker in hollows, 3 in banks that the wind carries, 4 with the light of the sun in it |
| `openbf2.weatherLook.drops` | 1 | The share of drops and flakes that is drawn, 0.25 to 1. Fewer are drawn thicker |
| `openbf2.weatherLook.surfaces` | 1 | 0: no water and no snow on anything |

## A weather of one's own

A mod says what its weather is made of in two scripts, as it does for everything else. The original game runs neither of these lines in a match, so
one mod serves both; without them the engine has what it brings itself.

| | |
|---|---|
| `Sound/ModGameSounds.con` in the archive of `Common` (`Sounds_server.zip`, `Common_server.zip`) | Its sounds, among the others of the mod |
| `Weather/Weather.con` in the archive of `Common` (`Common_server.zip`) | Textures, kinds, materials, climates, and the settings that its maps begin with |

The textures and the sounds lie where they are, by the way that every script has for them: `common/terrain/textures/detail/snow.dds`,
`common/sound/thunderclap.ogg`. Nothing has to be copied for the weather.

**While one is at it** both can lie open: `mods/<mod>/Common/Weather/Weather.con` and `mods/<mod>/Common/Sound/ModGameSounds.con`. In a game of one's own
and on a dedicated server these go before those of the archives, and the match that is running reads them again as soon as they are saved, with their
textures and sounds. Not while others play against who hosts the match, nor on another server. `rem` begins a remark, `beginrem` and `endrem` stand around
a longer one. A line that makes no sense is left out; the console and stderr say which and why.

### Its sounds

```
Sound.addSound S_Weather_Thunder_Near
ObjectTemplate.soundFilename "common/sound/thunderclap.ogg"
ObjectTemplate.volume 0.9

Sound.addSound S_Weather_Rain_Heavy
ObjectTemplate.volume 0.6
```

| Name | Heard |
|---|---|
| `S_Weather_Thunder_Near`, `_Middle`, `_Far` | Thunder up to 700 metres away, up to 2200, and beyond. It comes from its place: best mono, without silence before it |
| `S_Weather_Rain_Light`, `_Heavy` | Rain around, one over the other |
| `S_Weather_Rain_Roof`, `_Metal` | On a roof and on sheet metal over one's head |
| `S_Weather_Wind_Light`, `_Strong`, `S_Weather_Sand` | |
| `S_Weather_Step_Snow`, `_Prone_Snow` | A step in the snow that the weather has laid; best mono |

`soundFilename`: one of several files with commas between them is drawn each time. Without it the sound is the engine's own. `volume`: 0 is silence, up to
4. `pitch`: 0.1 to 4. All others are the engine's to set: whether it goes round, and how far it carries. Rain, wind and sand go round and are heard for
minutes: half a minute at least. Any other name that begins with `S_Weather_` is a sound for the kinds of the mod.

### The rest

The commands of [the console](#commands) and of [a map](#the-weather-of-a-map), on all maps of the mod. What a map, the settings of a server or somebody at
the console says later counts more. All but `addClimate` and `mapClimate` work in the `openbf2_weather.con` of a map too, for that map alone, and at the
console, where one sees at once what they do. Without a value they answer what there is; `default` takes back what a map has said.

| Command `openbf2.weather.` | Default | |
|---|---|---|
| `snowTexture <file.dds>` | the engine's | What lies on the ground, on roofs, vehicles, soldiers and weapons: any picture of snow that goes on at its edges. The engine makes it white, however grey or blue it is. How high it lies is its alpha if that says anything, or else what is brighter is higher |
| `snowSize <metres>` | 3 | That this picture covers |
| `snowRelief <0 to 4>` | 1 | Of its spots and its shapes: 0 is smooth |
| `flakeTexture <file.dds>` | the engine's | What falls as snow: colour and alpha. Several pictures side by side, each as wide as high, are used in turn |
| `dropTexture`, `sandTexture` | the engine's | A drop of falling rain and a grain of flying sand, upright, in the same way |
| `wetTexture` | the engine's | Drops on metal and glass: red and green the way that the surface leans, blue where a drop is, alpha a soft noise |
| `snowMaterial`, `mudMaterial`, `puddleMaterial "<name>[,<name>...]"` | found by name | The material of the mod that the ground becomes: the first one that there is |
| `softMaterials`, `hardMaterials`, `neverMaterials "<name>[,<name>...]"` | found by name | Ground that turns to mud; roads and rock; what nothing lies on |
| `addKind <name> [<like this one>]` | | A new kind of weather, with all that the other one has. There is room for 21 besides the engine's eleven |
| `cloud`, `rain`, `snow`, `storm`, `fog`, `sand`, `lightning`, `wind`, and the colours `<kind>` `<value>` | | As for [a map](#the-weather-of-a-map) |
| `loop <kind> <sound> [volume]` | | Heard while it lasts: an `S_Weather_` of the mod, or a file. Four at most; `loop <kind> none` takes them away |
| `effect <kind> <EffectBundle> [metres]` | | Around the camera, so many metres over it, and not under a roof. Four at most; `none` takes them away |
| `strike <kind> <EffectBundle>` | | Played where a bolt hits the ground or a roof; or `none` |
| `sound <S_Weather_...> <file>[,<file>...] [volume]` | | For one map or at the console: a mod has them in `ModGameSounds.con`. `none` is silence |
| `addClimate <name>`, then `often <kind> <number>` and `hold <minutes> [<minutes>]` | | A climate for the mode `dynamic` |
| `mapClimate <directory of a map> <climate>` | | Which of the maps has it |

```
openbf2.weather.snowTexture "common/terrain/textures/detail/snow.dds"
openbf2.weather.snowSize 5

openbf2.weather.addKind dustWall sandstorm
openbf2.weather.wind dustWall 20
openbf2.weather.color dustWall 0.72/0.52/0.34
openbf2.weather.loop dustWall S_Weather_Howl 0.8
openbf2.weather.effect dustWall e_dust_near 2

openbf2.weather.addClimate wasteland
openbf2.weather.often clear 3
openbf2.weather.often dustWall 1
openbf2.weather.hold 5 10
openbf2.weather.mapClimate my_desert_map wasteland
```

What falls as `snow` lies on the ground, what falls as `rain` wets it, whatever a mod makes them look like: ash is `snow` with other textures, best in the
script of the one map that has it.

Without a word about them the materials are these:

| | |
|---|---|
| Snow | `Snow`, `PR_snow_ground`; else a ground with `snow` in its name: with steps first, then the one that most other materials do something to |
| Mud | `Mud_wet`, `Mud` |
| Puddle | `Water_puddle`, `Puddle` |
| Soft, hard, never | By the words in the names: `grass`, `dirt`, `sand`; `asphalt`, `concrete`, `rock`; `armor`, `human`, `glass`... |

They are found by their names alone, for every mod numbers them as it likes: snow is 114 in Aix_Extended, 116 in Forgotten Hope 2 and 187 in Project
Reality. `openbf2.weather.status` says at its end which ones were found.

While snow lies, a step, a wheel, a rotor, a bullet and an explosion sound and look as this mod has them for its snow; the same goes for mud and
puddles. Where the mod has nothing for a pair of materials, it stays with the ground that the map has there. **It is sound and picture
alone**: damage, grip, penetration and the bots go by the material of the map.

What is thrown up from snow has the light of the snow on the ground (`SnowInAir.cpp`): what is white on a clear day is as white as that. Mods
paint it several times as white as a screen can be, and under clouds it would stay so. An effect is one of snow when its name has `snow` in it
and one of its two colours is grey, the other black or no further from grey than a warm white; how bright its picture is counts too. Earth, rock
and fire of an explosion in the snow keep their colours. The game draws the lower end of each puff darker, black when the effect has
`selfShadowIntensity 0`. On a clear day the white that is cut off hides that; here the lower end is raised until the puff is as bright as a whole
as it is then.

In the lowest quality of the effects the shaders of the game give smoke no light at all, those of some mods the light of the sun to every effect.
Its colours make up for it while there is a weather: smoke, dust and trails are as much darker than on a clear day as in the other qualities.
Which light a shader takes is asked of the shader itself, so that it holds for any mod.

**Shaders.** A mod can bring its own versions of the engine's: [Engine shaders](engine-shaders.md#shaders-of-a-mod).

**On by default.** `openbf2.weather.mode dynamic` in `Weather/Weather.con`.

`openbf2_climates.txt`, beside the program, has the climates for the maps of the game, its expansions and some mods: `climate <name>`, under it how often
each kind comes, `hold` with the minutes that one stays, `wind`, a factor for all of them, and `from`, the degrees where it comes from; then
`map <directory> <climate>`. A map that is not in it keeps its own weather in the mode `dynamic`.

## How the state works

- **One state** (`weather::Weather`): what there was before the change, what there is after it, when it began and how long it
  takes, the water and the snow on the ground. It follows from the clock of the match, the seed, the climate and the
  orders. It is plain values without the engine.
- **The colours of a kind** come and go with it (`Levels::paints`), mixed by how much of each there is. Snow that lies on the ground keeps the colour
  that it fell with.
- **Nothing jumps.** The wind rises first, the clouds come from where it blows, then rain. The other way round, the rain ends before
  the sky clears. An order in the middle of a change goes on from what there is at that moment.
- **A front.** A change comes over the horizon on the side of the wind and leaves on the other one (`levelsAt`). The ground gets wet
  behind it.
- **Lightning** is drawn from the seed, one draw for each second of the clock: everybody sees the same bolt at the same
  time and nothing is sent for it.
- **The ground** gets wet in a minute or so and dries slower, its hollows last; snow lies after minutes and melts into water.
- **How far one sees** follows from the state alone: `sightIn` for what is everywhere (rain, snow, haze), `mistIn` for the mist and `sandIn`
  for the sand that lie on the ground, or on the water where there is some, thicker in hollows. From a hill or a plane one looks over them.
  The picture and the bots use the same numbers.
- **A storm of sand** comes as a wall (`Weather::wall`), some hundred metres high. It shows over the horizon, crosses the map in half of the
  time that the change takes, and leaves over the other horizon. The air before it stays clear; behind it one sees sixty metres. The light
  there has the colour of the sand and four fifths of the strength of a clear day, an eighth of the sun's own: next to no shadows.
- **A closed cover of clouds** (`layerIn`) hangs 380 to 480 metres over the highest ground of the map, low enough to fly into. Among the
  clouds one sees 150 metres; above them, 420 metres further up, it does not rain and the sun shines (`levelsAt` for a `Place`). A storm is
  2,200 metres deep. Clouds with gaps between them stay above whoever flies.

## On the network

The server tells the state in 164 bytes: when a client has loaded, when an order or a change begins, and every ten seconds for
clocks that run apart. A client makes up for a small difference slowly; the seconds that it takes to load the map count at once.

- A client says that it is one of ours, and whether it can show the weather, in seven bits of `ClientInfo` that the retail game leaves at
  zero and never reads. The size of the packet stays the same. One that draws none of it, for its graphics card, for want of a compiler or for
  `+engineShaders 0`, counts as a retail client in all that follows, and in nothing else: it gets the kits of the server (docs/kits.md).
- Only such clients are told. A retail client never gets the block, and nobody gets one while the mode is `original` and no order is
  given.
- While a retail client is on the server, rain and snow stay light, there is neither fog nor sand, and the clouds stay out of reach
  (`openbf2.weather.light`): it does not see them. What it finds there when it comes goes away in a minute; what comes after it is light
  from its first drop, however soon it was called.
- A client never sends weather. What it receives is checked field by field.
- Kinds travel by their names. A client whose mod lacks one has its rain, wind and fog all the same, without its sounds and effects.
- A demo has the state, and plays the same weather again. In one without weather whoever watches it decides, with the same commands.

## Bots

A bot sees no further than the player beside it: `AIPlayer::getViewDistance` asks `weather::sightFrom` for the place and the height of its
eyes, and `AIPlayer::sees` asks `weather::sees` for what stands between it and each enemy that it looks at: the wall of a storm of sand that has
not come to the bot yet, or the clouds that a plane flies in. It is asked at every look, beside the smoke (`sightBlocked` of `BotSenses.cpp`), so
that nobody is followed out of sight, and once more at the trigger (`WeatherSight.h`): a pilot keeps the target of a run without seeing it.
Weapons that lock on by themselves and places marked for bombs work in any weather, as for a player. Without weather nothing changes. The dedicated server learns the heights of the
map for that when a mist or a closed cover comes, in a third of a millisecond of each step for some seconds.

For the player beside it the same rule decides whether the name of an enemy shows (`weatherfx::findable`). The dot of a laser and the glare of a
lamp ([Accessories](accessories.md#lasers-and-lamps)) lose as much on their way as whoever holds them.

## In the picture

It is drawn with the engine's own shaders ([Engine shaders](engine-shaders.md)). With `+engineShaders 0`, on a card that cannot read a
depth texture, on one that has no room for shaders as long as the engine's or without the `d3dcompiler_47.dll` of Windows, the state runs and
nothing is shown: half of a weather would let its player see further than the others. Nothing of it is heard, thrown up or blown about there
either, and in a match that such a computer hosts or joins rain and snow stay light, as for a retail client: it tells the server when it joins
(`weatherfx::tellIfSeen`, as soon as the renderer has begun, for there is no picture yet then). `openbf2.weather.status` ends with "not
shown on this computer" there, and `RendDX9Rebuilt.log` says which of them it is.

What it needs is made behind the loading screen of a map that has a weather. On the others only the shaders are read; the first order for one there
has the clouds made beside the game, at half of the cores, for a second or so. All of it is given back at the end of the level.

- **Colours** (`weatherfx::Frame`): sun, sky, fog and water get those of the weather for the length of a picture, then theirs again. Who is under
  water sees the map's own, as dark as the day has become, and no mist, snow or drops. They follow
  from those of the map: clouds take the blue out of a day, but not out of a night (`Colours::night`, from the brightness of its fog), and where
  the horizon is almost white they are darker than it. A thermal sight sees through all of it (of a mod whose
  shaders know one by a fog without red). The commander's live view from above does not: the game takes the fog of the level out of it, and
  nothing else. What falls there is part of the match for him as well, and a storm takes his eyes away. The pictures and the minimap that the
  game makes of a level ([Maps](maps.md)) show the map's own weather: they are kept for good.
- **Clouds** (`CloudField`, `CloudPictures`, `openbf2_clouds.fx`): a layer over the sky that the map has, cut out of noise and lit by the sun, the
  sky and lightning. The way through the layer takes steps as long as the next cloud may be away, or their edges would be combs. A picture of
  the whole sky is worked out a piece at a time, out of sight, and the last two are moved along until it is ready. Their shade lies on
  the ground, on things and on people. For who flies close to them there is a second picture, of what lies below the horizon (`drawBelow`): it
  is drawn with a depth of its own, so that the clouds hide the ground and a plane above them hides the clouds. Along
  the horizon the two go over into each other. Up there the air is that of a clear day: the clouds fade with their distance into the colour
  that the map has at its horizon (`seeFar`), while the rain below closes the sky by itself. The volume of the mist has the clouds within
  250 metres.
- **Mirrors** (`WeatherMirrors.cpp`): water, windows and vehicles mirror pictures of the sky that the map brings, taken in its own weather.
  Their texels lose colour and light with the clouds, one face per picture, and get back the bytes they had. DXT and 32-bit cube maps,
  48 MB of them at most; the block arithmetic is in `DimTexels.h`. What hangs over the water hides the sky and the sun from the water too. Water
  that stands on a map as an object glitters in a sun of its own, which clouds dim as they do the other (`staticMeshDimGlitter`).
- **Mist** (`AirPictures`, `openbf2_air.fx`): a volume before the camera, 150 to 900 metres deep, that holds how much of the mist lies before each
  place and which light comes from it. Surfaces, water and the sky look it up (`ThroughAir`). Smoke, sparks and what else shaders of the mod draw is
  thinned out by the engine instead (`throughMist`). Beyond the volume the mist is even. Seen from above it goes over into the colour of the
  horizon with the distance, later than the ground does and by the square: with the ground's own slope a mist that shines in the sun
  ended in a white arc. At its finest the shadows of the sun lie in it, eight
  looks for each cell, and the eight lamps, fires and explosions that count most for the camera light it around them (`lampsNear`).
  The thicker the air, the less of the shadows is left in it: none in a storm of sand, or the shade of each tree and of each cloud would go
  over the whole picture. Its wisps begin 9 metres away and are all there at 69: what is close to the eye lies over the whole picture, which went lighter and darker
  with each of them that one ran through. A slice of the volume is up to some metres deep. It looks for the wisps in three places and for a
  roof in eight, over its depth and 6 metres at least, or the foot of a wall would blink as the slices go over it.
- **Roofs**: two maps of 2048 texels seen from straight above, 96 metres around the camera and the whole level, from the geometry of
  [Sun shadows](sun-shadows.md). The near one is drawn again when the camera has gone 24 metres. Of the other one only the part where something
  was destroyed is, every eight seconds at most. Vehicles are not in them.
- **Beside a roof** (`ShelterPictures`) the wind carries rain and snow in, so a shed on posts has no line across its floor. The level is looked
  at from sixteen sides, up to 42 degrees from straight above: one look for each picture, and again when the camera has gone 24 metres or
  something was destroyed. Every place on the ground within 96 metres gets the share of the looks that see it, or that see a place 1.4 metres
  over it: a floor may have been built there. Twice that share is what lies there: all of it right under the edge, none further in than nine
  tenths of the height of the roof, none where a wall holds it. The less there is, the more the ground shows through the snow, so that it ends as
  powder does and not in an edge of its own. It is there from detail 2 of `openbf2.weatherLook.ground` on, for who is less than 80 metres up,
  and reaches a man's height over the ground; on the floors above that the edge of the roof stays a line.
- **Rain and snow**: three boxes of drops around the camera. Each drop has its place in the world and its turn: more of them fall as
  the rain grows, and none appears at once. Whatever is under a roof is not drawn, pixel by pixel.
- **Splashes** (`WeatherSplashes`): in the rain a small crown stands wherever a drop hits the ground or the sea within 15 m before the camera, for
  a seventh of a second, 1200 at once in a storm. The heights are those of the map: the roof of a house and the deck of a ship have none.
- **Lightning** has branches and lights the clouds, the mist and the ground.
- **Wind**: `windManager.globalWind*` of the map with that of the weather on top, for particles, leaves and grass. The shader of the leaves
  multiplies the wind by the time since the map began, so it is given the mean of the wind so far: a gust speeds them up and does not
  shake them.

### On surfaces

`WeatheredOpen` in `openbf2_weather.fxh` wets what lies in the open and lays snow on it: buildings, the ground, roads, trees and grass.
`Weathered` does it for vehicles, weapons and soldiers. They are a branch and not another set of permutations, and are skipped while there
is no weather.

- **Metal** gets drops and threads that run down, and the sky shows in them; **cloth, earth and concrete** darken; **snow** lies on what looks at
  the sky, in patches first, and the ground shows through as long as there is little of it. Grass sinks into it, what
  is taller stands out of it, and under a roof it stays dry. At a shore the waves take the snow, up to a knee above the water, and none lies on the bed.
- **The snow itself** is a texture, `openbf2_snow.dds`, made out of numbers by `tools/weather/snow.py`, or that of a mod (`whiten` in
  `SurfacePictures.cpp`). It is read in three sizes: as it is, seven times as large without what is small in it, and near by once more five times
  as fine, for its grains alone. `whiten` takes the strength of broad patches back to that of snow and leaves the grains as they are: they are what
  makes it sharp, and many a dark picture has little else. Its heights are read as close to each other as the screen shows them, down to half an inch.
  So snow has as much detail in a pixel, at one's feet and twenty metres away, as the ground that the map has there without it.
- **The light on snow** (`SnowLight`) is not that of the map: its ground, its buildings, its trees and what moves have one each, for paints of
  their own, and the same snow would be grey on one and glaring on the next. What it gets from the sky follows from how bright the sky is
  over the horizon now, or by night from the light of the ground, as the sky of such a map is black (`WeatherData[29]`). How much of it a place
  sees the maps have in blue in their maps of the light: 0.8 to 1 in the open on those of the original game, of Forgotten Hope 2 and of Project
  Reality.
- **Puddles** stand in the hollows of the ground (`WeatherLand`, `WeatherPattern`), with rings of drops, and mirror the sky. What stands on
  the level shows in them, dark before it (`SkyBeyond`): the way of the reflection is followed up to 260 metres over the map of the roofs.
  That one knows heights alone, so a bridge is mirrored as a wall. The film of water between them, on earth, roads and roofs, is no mirror: it
  shines with the sky that the place sees in the light of the map. Followed like that of a puddle, it sparkled along slopes and drew the houses
  on the mud with sharp edges.
- **Tracks** (`WeatherTracks`, `TrackPictures`): what goes through the snow is drawn into a picture around the camera, and fresh snow fills it. Each
  client has its own, the last 32,768 of them. Bullets leave a hole there (`struck`) in the place of the decal of the mod, which is of the
  earth below, brown or black, and lay on top; one with `snow` in its name stays. An explosion throws the snow off the ground (`blown`) if it
  does damage: bullets explode too in some mods, metres wide and without any.
- Each soldier and each vehicle, with what belongs to it, has its own water and snow (`weatherfx::soak`): they grow under the open sky and
  go under a roof, which a line upwards finds two or three times a second, for eight objects per picture at most. A weapon in the hand is
  as wet as the soldier who holds it. The inside of a vehicle one sits in stays dry, if it has a roof: of five lines upwards from around the
  eyes three or more meet the vehicle itself. A cage of pipes is no roof, so a buggy is white and wet to its driver too.
- With `openbf2.weather.log`, the line of a client ends with `soldier` and three numbers: the water and the snow on what this player holds,
  and the rain that reaches it.
- They reach the shaders as `Soaked`, which `RaShader::applyInstanceParameters` sets itself: a mod lists the parameters of each permutation,
  and none of its lists has this one.

## What one hears

`WeatherSound.cpp`. The recordings are made out of numbers by `tools/weather/sounds.py`; a mod can replace each of them. The loops last half a
minute to a minute, so that none is known by heart after the third time, and are `.ogg`, which the game plays piece by piece out of its memory.
A long recording that goes round for ever holds most of a second ahead (`StreamingSample::refill`, for the sounds of maps and mods too): with
the fifth of a second that retail holds, the rain broke off at each hitch of the picture.

- **Rain** outside, on the roof one stands under, on sheet metal and on the vehicle one sits in. **Wind** and **sand** find their way in.
- **Thunder** as late as it is far away, at 340 metres per second.
- **Steps** in snow for a mod that has no material for it.
- Snow on the ground and thick air **swallow** what comes from far away, 60 % of it at most, by the obstruction that the engine has for walls.

**What it silences.** Nothing sings in rain, snow, sand or a gale, and what a place sounds like goes under in it. The game has one recording for a place, birds and all,
so that one steps back to a tenth while the weather is loud, and comes back with fair weather (`Sound/SoundEngine/SoundCategory.h`, `inWeather`). Birds and insects by
themselves fall silent. What is inside goes on, and what is by the water: the names of the recordings say which those are (`hangar`, `tunnel`, `sea`), and one with
`_storm` in it is a storm already. `sound.setProperty "weather-hush" 0` in the `Settings/Sound.con` of a mod leaves everything as it was, 0.5 takes half of that away.

## Tests

Plain programs without the game, in `Code/Tests`: `weather_hush`, `weather_plan`, `weather_state.cmd` (the state, client and server), `weather_file.cmd` (what a mod and a map say),
`weather_wire.cmd` (the block of `ClientInfo`, byte by byte with the one of the original game), `weather_names.cmd` (which material of a mod is
its snow), `weather_mirrors.cmd`, `weather_soaking.cmd`, `weather_land.cmd`, `weather_splashes.cmd`. With a graphics card, as bitmaps to look at:
`weather_look.cmd` (clouds) and `weather_ground.cmd` (ground, snow, tracks, mist).

## Not done

- The retail storm and rain (`weatherManager.*`, `rainManager.*`) are left as they are, for the mods that use them.
- Rain and snow do not change how a vehicle drives, how far a grenade rolls or how a bullet flies.
