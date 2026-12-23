// [CHOSEN, not recovered] Client console properties openbf2.weatherLook.* (docs/weather.md). Access 1, so the typed in-game
// console can use them. They change what is drawn on this machine only.

#ifdef BF2_IMAGE_RENDDX9

#include "../../../RendDX9Abi/PluginAbi.h"

#include "../../Core/ConsoleObjectMacro.h"
#include "../../Core/ConsoleObjects.h"
#include "../../../RendDX9Abi/PluginEntry.h"
#include "WeatherFx.h"

namespace dice {
namespace hfe {
namespace geom {

namespace {

const char kWeatherLookConsoleTag[] = "geom.weatherLook";

void setClouds(int value)      { weatherfx::settings().clouds = value < 0 ? 0 : value > 3 ? 3 : value; }
void setCloudShade(bool value) { weatherfx::settings().cloudShade = value; }
void setDrops(float value)    { weatherfx::settings().drops = value; }
void setSurfaces(bool value)  { weatherfx::settings().surfaces = value; }
void setGround(int value)      { weatherfx::settings().ground = value < 1 ? 1 : value > 4 ? 4 : value; }
void setTracks(int value)      { weatherfx::settings().tracks = value < 0 ? 0 : value > 3 ? 3 : value; }
void setFog(int value)         { weatherfx::settings().fog = value < 1 ? 1 : value > 4 ? 4 : value; }

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// 0: a sheet of clouds. 1, 2, 3: clouds in volume, ever finer.
BF2_CONSOLE_PROPERTY_FN_NAMED("weatherLook.clouds", int, true, weatherfx::settings().clouds, setClouds, kWeatherLookConsoleTag)
// 1: they cast a shade on the ground, on things and on people.
BF2_CONSOLE_PROPERTY_FN_NAMED("weatherLook.cloudShade", bool, true, weatherfx::settings().cloudShade, setCloudShade, kWeatherLookConsoleTag)
// The share of the drops and flakes that are drawn, 0.25 to 1. Fewer are drawn thicker: it does not open the view.
BF2_CONSOLE_PROPERTY_FN_NAMED("weatherLook.drops", float, true, weatherfx::settings().drops, setDrops, kWeatherLookConsoleTag)
// 1: water and snow on buildings, the ground, vehicles, soldiers and weapons.
BF2_CONSOLE_PROPERTY_FN_NAMED("weatherLook.surfaces", bool, true, weatherfx::settings().surfaces, setSurfaces, kWeatherLookConsoleTag)
// How finely: 1 colours alone, 2 relief and puddles, 3 rings of drops and the clouds in the puddles, 4 more of both.
BF2_CONSOLE_PROPERTY_FN_NAMED("weatherLook.ground", int, true, weatherfx::settings().ground, setGround, kWeatherLookConsoleTag)
// Of soles, wheels and explosions in the snow: 0 none, 1 within 25 metres, 2 within 40, 3 within 80.
BF2_CONSOLE_PROPERTY_FN_NAMED("weatherLook.tracks", int, true, weatherfx::settings().tracks, setTracks, kWeatherLookConsoleTag)
// The mist on the ground: 1 even, 2 thicker in hollows, 3 in banks that the wind carries, 4 with the light of the sun in it. One sees
// as far with each of them.
BF2_CONSOLE_PROPERTY_FN_NAMED("weatherLook.fog", int, true, weatherfx::settings().fog, setFog, kWeatherLookConsoleTag)

bool registerWeatherLookConsoleObjects()
{
    return mainConsoleObjects->registerConsoleObjects(consoleBindingList(kWeatherLookConsoleTag));
}

bool unregisterWeatherLookConsoleObjects()
{
    return mainConsoleObjects->unregisterConsoleObjects(consoleBindingList(kWeatherLookConsoleTag));
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
