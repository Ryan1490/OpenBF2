# Weather

Rain, snow, storms, clouds and wind that come and go while a match is played, on the maps as they are.
`[CHOSEN, not recovered]`. The state is in `Game/Weather`, in the game and in the dedicated server; what it does to the
picture is in `Geom/Weather` and `Code/Shaders/openbf2_weather.*`, in the client alone.

By default nothing happens: a map keeps the weather it was made with, no value of the game is touched and nothing is sent.

## Commands

At the server's console, in `ServerSettings.con`, in the scripts of a level or through `rcon exec`. In a player's own game they
work in the console. On somebody else's server they answer that the server decides, and change nothing.

| Command | Default | Effect |
|---|---|---|
| `openbf2.weather.mode` | `original` | `original`: the map's own. `fixed`: `openbf2.weather.kind`, all the time. `dynamic`: one kind after the other, as the climate of the map has it |
| `openbf2.weather.kind` | `clear` | For `fixed`: `clear`, `cloudy`, `overcast`, `lightRain`, `rain`, `storm`, `lightSnow`, `snow`, `blizzard` |
| `openbf2.weather.call <kind> [seconds]` | | Has this weather come, whatever the mode, in so many seconds |
| `openbf2.weather.stop [seconds]` | | Ends that: back to what the mode says |
| `openbf2.weather.climate` | | A climate by name instead of the map's |
| `openbf2.weather.seed` | 0 | The same number gives the same weather at the same time; 0: another one for each match |
| `openbf2.weather.changeTime` | 0 | Seconds that a change takes; 0: one to three minutes, as drawn |
| `openbf2.weather.light` | 1 | Light rain and snow only: 0 never, 1 while a client is here that cannot see the weather, 2 always |
| `openbf2.weather.restarts` | 0 | 1: the weather begins again with each round |
| `openbf2.weather.log` | 0 | Seconds between two lines about it on stderr |
| `openbf2.weather.status` | | What there is now, and what comes next |

What the scripts of a level set ends with the level.

The engine's menu has the same: the weather of a match among its [rules](match-rules.md), a button on the pause page of one's own match, and
the two properties below on the page of the graphics options.

On a client, for its own picture:

| Property | Default | Effect |
|---|---|---|
| `openbf2.weatherLook.drops` | 1 | The share of drops and flakes that is drawn, 0.25 to 1. Fewer are drawn thicker, so that nobody sees further for it |
| `openbf2.weatherLook.surfaces` | 1 | Water and snow on buildings, the ground, vehicles, soldiers and weapons |

## Climates

`openbf2_climates.txt`, beside the program, says which weather a climate has, how often and for how long, and which map has
which climate. A map that is not in it keeps its own weather in the mode `dynamic`. A level can bring a file
`openbf2_weather.txt` of the same form in its directory; no level needs one, and the game of 2005 never looks for it.

## How the state works

- **One state** (`weather::Weather`): what there was before the change, what there is after it, when it began and how long it
  takes, the water and the snow on the ground. It follows from the clock of the match, the seed, the climate and the
  orders. It is plain values without the engine: `Code/Tests/weather_state.cmd`.
- **Nothing jumps.** The wind rises first, the clouds come from where it blows, then rain. The other way round, the rain ends before
  the sky clears. An order in the middle of a change goes on from what there is at that moment.
- **Lightning** is drawn from the seed, one draw for each second of the clock: everybody sees the same bolt at the same
  time and nothing is sent for it.
- **The ground** gets wet in a minute or so and dries slower; snow lies after minutes and melts into water.

## On the network

The server tells the state in 82 bytes: when a client has loaded, when an order or a change begins, and every ten seconds for
clocks that run apart. A client makes up for a small difference slowly.

- A client says that it can show the weather in seven bits of `ClientInfo` that the retail game leaves at zero and never reads. The
  size of the packet stays the same.
- Only such clients are told. A retail client never gets the block, and nobody gets one while the mode is `original` and no order is
  given.
- While a retail client is on the server, rain and snow stay light (`openbf2.weather.light`): it does not see them.
- A client never sends weather. What it receives is checked field by field.
- A demo has the state, and plays the same weather again. In one without weather whoever watches it decides, with the same commands.
- `Code/Tests/weather_wire.cmd` compares the block of `ClientInfo` byte by byte with the one of the original game.

## In the picture

It is drawn with the engine's own shaders ([Engine shaders](engine-shaders.md)). With `+engineShaders 0` or on a card that cannot read a
depth texture, the state runs and nothing is shown.

- **Colours** (`weatherfx::Frame`): sun, sky, fog and water get those of the weather for the length of a picture, then theirs again. The
  distance of the fog does not change. A thermal sight sees through all of it. The pictures and the minimap that the game makes of a
  level ([Maps](maps.md)) show the map's own weather: they are kept for good.
- **Mirrors** (`WeatherMirrors.cpp`): water, windows and vehicles mirror pictures of the sky that the map brings, taken in its own weather.
  Their texels lose colour and light with the clouds, one face per picture, and get back the bytes they had. DXT and 32-bit cube maps,
  48 MB of them at most; the block arithmetic is in `DimTexels.h`, checked by `Code/Tests/weather_mirrors.cmd`.
- **Roofs**: two maps of 2048 texels seen from straight above, 96 metres around the camera and the whole level, from the geometry of
  [Sun shadows](sun-shadows.md). The near one is drawn again when the camera has gone 24 metres, the other one when something was destroyed,
  every eight seconds at most. Vehicles are not in them.
- **Rain and snow**: three boxes of drops around the camera. Each drop has its place in the world and its turn: more of them fall as
  the rain grows, and none appears at once. Whatever is under a roof is not drawn, pixel by pixel.
- **The sky**: clouds over the one the map has, where the stencil says that the sky was drawn.
- **Lightning** has branches and lights the clouds, the fog and the ground. The thunder follows at 340 metres per second, from three
  recordings that `tools/weather/thunder.py` makes out of numbers.
- **Wind**: `windManager.globalWind*` of the map with that of the weather on top, for particles, leaves and grass. The shader of the leaves
  multiplies the wind by the time since the map began, so it is given the mean of the wind so far: a gust speeds them up and does not
  shake them.

## On surfaces

One function, `Weathered` in `openbf2_weather.fxh`, wets a surface and lays snow on it. The shaders of vehicles and weapons, soldiers,
buildings and the ground call it; it is a branch and not another set of permutations, and it is skipped while there is no weather.

- **Metal** gets drops and threads that run down, and the sky shows in them: under clouds no sun makes them glitter; **cloth, earth and concrete** darken; **snow** lies on what looks at the sky.
- Buildings and the ground take what lies in the open, and what the maps of the roofs leave of it.
- Each soldier and each vehicle, with what belongs to it, has its own water and snow (`weatherfx::soak`): they grow under the open sky and
  go under a roof, which a line upwards finds two or three times a second, for eight objects per picture at most. A weapon in the hand is
  as wet as the soldier who holds it. The inside of a vehicle one sits in stays dry.
- With `openbf2.weather.log`, the line of a client ends with `soldier` and three numbers: the water and the snow on what this player holds,
  and the rain that reaches it.
- They reach the shaders as `Soaked`, which `RaShader::applyInstanceParameters` sets itself: a mod lists the parameters of each permutation,
  and none of its lists has this one.

## Not done

Trees, grass, roads and water keep the mod's shaders: they get the light and the wind, but neither drops nor snow. The shaders of the
trees make more of the light than the ground does, so leaves and trunks get no more of theirs than the ground has left of its own. There is no sound of
rain or wind. The retail storm and rain (`weatherManager.*`, `rainManager.*`) are left as they are, for the mods that use them.
