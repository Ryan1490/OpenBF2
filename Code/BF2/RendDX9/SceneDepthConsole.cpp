// [CHOSEN, not recovered] Client console properties openbf2.contactShadows.* and openbf2.sunRays.* (docs/contact-shadows.md,
// docs/sun-rays.md, docs/lamps.md). Access 1, so the typed in-game console can use them. They change what is drawn on this machine only.

#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/PluginAbi.h"

#include "../Core/ConsoleObjectMacro.h"
#include "../Core/ConsoleObjects.h"
#include "../../RendDX9Abi/PluginEntry.h"
#include "ContactShadows.h"
#include "SunRays.h"
#include "../Geom/Lamps/Lamps.h"

namespace dice {
namespace hfe {
namespace dx9rend {

namespace {

const char kSceneDepthConsoleTag[] = "renderer.sceneDepth";

void setContactEnabled(bool value)   { contactshadows::settings().enabled = value; }
void setContactStrength(float value) { contactshadows::settings().strength = value; }
void setRaysEnabled(bool value)      { sunrays::settings().enabled = value; }
void setRaysStrength(float value)    { sunrays::settings().strength = value; }
void setRaysShade(float value)       { sunrays::settings().shade = value; }
void setRaysDust(float value)        { sunrays::settings().dust = value; }
void setRaysRange(float value)       { sunrays::settings().range = value; }
void setLampsEnabled(bool value)     { geom::lamps::settings().enabled = value; }
void setLampsWalls(bool value)       { geom::lamps::settings().walls = value; }
void setLampsMovers(bool value)      { geom::lamps::settings().movers = value; }
void setLampsDynamic(bool value)      { geom::lamps::settings().dynamic = value; }
void setLampsFlash(float value)      { geom::lamps::settings().flash = value < 0.0f ? 0.0f : value > 10.0f ? 10.0f : value; }
void setLampsReach(float value)      { geom::lamps::settings().reach = value < 0.1f ? 0.1f : value > 4.0f ? 4.0f : value; }
void setLampsBounce(float value)     { geom::lamps::settings().bounce = value < 0.0f ? 0.0f : value > 4.0f ? 4.0f : value; }
void setLampsBrighter(float value)   { geom::lamps::settings().brighter = value < 1.0f ? 1.0f : value > 100.0f ? 100.0f : value; }
void setLampsInside(float value)     { geom::lamps::settings().brighterInside = value < 1.0f ? 1.0f : value > 100.0f ? 100.0f : value; }
void setLampsLog(int value)          { geom::lamps::settings().log = value; }

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// 1: a soft shade where things touch the ground or a wall.
BF2_CONSOLE_PROPERTY_FN_NAMED("contactShadows.enabled", bool, true, contactshadows::settings().enabled, setContactEnabled,
                              kSceneDepthConsoleTag)
// How dark, 0 to 1.
BF2_CONSOLE_PROPERTY_FN_NAMED("contactShadows.strength", float, true, contactshadows::settings().strength, setContactStrength,
                              kSceneDepthConsoleTag)
// 1: the haze of a level takes the light of the sun, and stays darker in shadows. Needs the sun's shadows.
BF2_CONSOLE_PROPERTY_FN_NAMED("sunRays.enabled", bool, true, sunrays::settings().enabled, setRaysEnabled, kSceneDepthConsoleTag)
// How much of the haze shows the light, 0 to 10.
BF2_CONSOLE_PROPERTY_FN_NAMED("sunRays.strength", float, true, sunrays::settings().strength, setRaysStrength, kSceneDepthConsoleTag)
// How much darker the haze is in a shadow, 0 to 1.
BF2_CONSOLE_PROPERTY_FN_NAMED("sunRays.shade", float, true, sunrays::settings().shade, setRaysShade, kSceneDepthConsoleTag)
// Haze that the fog of the level leaves out: the share of the view it takes in 100 metres, 0 to 0.9.
BF2_CONSOLE_PROPERTY_FN_NAMED("sunRays.dust", float, true, sunrays::settings().dust, setRaysDust, kSceneDepthConsoleTag)
// Metres in front of the camera, 50 to 4000.
BF2_CONSOLE_PROPERTY_FN_NAMED("sunRays.range", float, true, sunrays::settings().range, setRaysRange, kSceneDepthConsoleTag)

// 1: with Direct3D 12 and a mod that has openbf2.lamps.many, all lamps, flashes and fires light what is about them.
BF2_CONSOLE_PROPERTY_FN_NAMED("lamps.enabled", bool, true, geom::lamps::settings().enabled, setLampsEnabled, kSceneDepthConsoleTag)
// 1: walls hold their light back.
BF2_CONSOLE_PROPERTY_FN_NAMED("lamps.walls", bool, true, geom::lamps::settings().walls, setLampsWalls, kSceneDepthConsoleTag)
// 1: soldiers and vehicles, too.
BF2_CONSOLE_PROPERTY_FN_NAMED("lamps.movers", bool, true, geom::lamps::settings().movers, setLampsMovers, kSceneDepthConsoleTag)
// 1: no light map counts; probes say how much of the sky a place sees, and all lamps are worked out.
BF2_CONSOLE_PROPERTY_FN_NAMED("lamps.dynamic", bool, true, geom::lamps::settings().dynamic, setLampsDynamic, kSceneDepthConsoleTag)
// How strong flashes are, 0 to 10, and how far they go, 0.1 to 4 times as far.
BF2_CONSOLE_PROPERTY_FN_NAMED("lamps.flash", float, true, geom::lamps::settings().flash, setLampsFlash, kSceneDepthConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("lamps.reach", float, true, geom::lamps::settings().reach, setLampsReach, kSceneDepthConsoleTag)
// How much of the light that walls and ground throw back is shown, 0 to 4; by how many times it may make a surface brighter, under the open sky and under a roof.
BF2_CONSOLE_PROPERTY_FN_NAMED("lamps.round", float, true, geom::lamps::settings().bounce, setLampsBounce, kSceneDepthConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("lamps.brighter", float, true, geom::lamps::settings().brighter, setLampsBrighter, kSceneDepthConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("lamps.brighterInside", float, true, geom::lamps::settings().brighterInside, setLampsInside, kSceneDepthConsoleTag)
// 1: a line a second about them in stderr.
BF2_CONSOLE_PROPERTY_FN_NAMED("lamps.log", int, true, geom::lamps::settings().log, setLampsLog, kSceneDepthConsoleTag)

bool registerSceneDepthConsoleObjects()
{
    return mainConsoleObjects->registerConsoleObjects(consoleBindingList(kSceneDepthConsoleTag));
}

bool unregisterSceneDepthConsoleObjects()
{
    return mainConsoleObjects->unregisterConsoleObjects(consoleBindingList(kSceneDepthConsoleTag));
}

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
