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

void setDrops(float value)    { weatherfx::settings().drops = value; }
void setSurfaces(bool value)  { weatherfx::settings().surfaces = value; }

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// The share of the drops and flakes that are drawn, 0.25 to 1. Fewer are drawn thicker: it does not open the view.
BF2_CONSOLE_PROPERTY_FN_NAMED("weatherLook.drops", float, true, weatherfx::settings().drops, setDrops, kWeatherLookConsoleTag)
// 1: water and snow on buildings, the ground, vehicles, soldiers and weapons.
BF2_CONSOLE_PROPERTY_FN_NAMED("weatherLook.surfaces", bool, true, weatherfx::settings().surfaces, setSurfaces, kWeatherLookConsoleTag)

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
