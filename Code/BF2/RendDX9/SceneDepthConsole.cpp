// [CHOSEN, not recovered] Client console properties openbf2.contactShadows.* and openbf2.sunRays.* (docs/contact-shadows.md,
// docs/sun-rays.md). Access 1, so the typed in-game console can use them. They change what is drawn on this machine only.

#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/PluginAbi.h"

#include "../Core/ConsoleObjectMacro.h"
#include "../Core/ConsoleObjects.h"
#include "../../RendDX9Abi/PluginEntry.h"
#include "ContactShadows.h"
#include "SunRays.h"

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
