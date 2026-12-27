// [CHOSEN, not recovered] Client console properties openbf2.sunShadows.* (docs/sun-shadows.md). Access 1, so
// the typed in-game console can use them. They change what is drawn on this machine only.

#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/PluginAbi.h"

#include "../Core/ConsoleObjectMacro.h"
#include "../Core/ConsoleObjects.h"
#include "../../RendDX9Abi/PluginEntry.h"
#include "SunShadows.h"
#include "../GeomMisc/MenuRend/SharpIcons.h"

namespace dice {
namespace hfe {
namespace geom {

namespace {

const char kSunShadowsConsoleTag[] = "geom.sunShadows";

void setEnabled(bool value)        { sunshadows::settings().enabled = value; }
void setSize(int value)            { sunshadows::settings().size = value; }
void setNearRange(float value)     { sunshadows::settings().nearRange = value; }
void setFarRange(float value)      { sunshadows::settings().farRange = value; }
void setSoldierRange(float value)  { sunshadows::settings().soldierRange = value; }
void setFarInterval(int value)     { sunshadows::settings().farInterval = value; }
void setLightmapGate(float value)  { sunshadows::settings().lightmapGate = value; }
void setGroundCasts(bool value)    { sunshadows::settings().groundCasts = value; }
void setGrowsWithView(bool value)  { sunshadows::settings().growsWithView = value; }
void ignoreSupported(bool)         {}

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// 1: the whole level casts shadows; 0: moving objects alone, as in the retail game, and the lightmaps.
BF2_CONSOLE_PROPERTY_FN_NAMED("sunShadows.enabled", bool, true, sunshadows::settings().enabled, setEnabled,
                              kSunShadowsConsoleTag)
// The small icons of the map in the HUD are made larger with clean edges when they are read. The game sets it by openbf2.hud.sharpIcons of the mod.
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.sharpIcons", bool, true, sharpicons::on(), sharpicons::turn, kSunShadowsConsoleTag)
// Side of each map in texels: 1024, 2048, 4096 or 8192.
BF2_CONSOLE_PROPERTY_FN_NAMED("sunShadows.size", int, true, sunshadows::settings().size, setSize,
                              kSunShadowsConsoleTag)
// Metres ahead of the camera the near map reaches, 20 to 200.
BF2_CONSOLE_PROPERTY_FN_NAMED("sunShadows.nearRange", float, true, sunshadows::settings().nearRange, setNearRange,
                              kSunShadowsConsoleTag)
// Metres ahead of the camera the far map reaches in a level seen to 600 metres, up to 1000.
BF2_CONSOLE_PROPERTY_FN_NAMED("sunShadows.farRange", float, true, sunshadows::settings().farRange, setFarRange,
                              kSunShadowsConsoleTag)
// Metres up to which soldiers cast one; at most 40 on somebody else's server.
BF2_CONSOLE_PROPERTY_FN_NAMED("sunShadows.soldierRange", float, true, sunshadows::settings().soldierRange,
                              setSoldierRange, kSunShadowsConsoleTag)
// The far map is drawn every n-th frame, 1 to 10.
BF2_CONSOLE_PROPERTY_FN_NAMED("sunShadows.farInterval", int, true, sunshadows::settings().farInterval,
                              setFarInterval, kSunShadowsConsoleTag)
// Where a whole area of a lightmap is darker than 1 / gate, it stays dark; 0 ignores the lightmaps' sun.
BF2_CONSOLE_PROPERTY_FN_NAMED("sunShadows.lightmapGate", float, true, sunshadows::settings().lightmapGate,
                              setLightmapGate, kSunShadowsConsoleTag)
// 1: the hills cast into the maps too, from the next level on.
BF2_CONSOLE_PROPERTY_FN_NAMED("sunShadows.groundCasts", bool, true, sunshadows::settings().groundCasts,
                              setGroundCasts, kSunShadowsConsoleTag)
// 1: farRange grows in a level that is seen further than 600 metres.
BF2_CONSOLE_PROPERTY_FN_NAMED("sunShadows.growsWithView", bool, true, sunshadows::settings().growsWithView,
                              setGrowsWithView, kSunShadowsConsoleTag)

// Whether the shaders in use read the maps and the card can draw them; without that nothing here has an effect.
BF2_CONSOLE_PROPERTY_FN_NAMED("sunShadows.supported", bool, true, sunshadows::possible(), ignoreSupported,
                              kSunShadowsConsoleTag)

bool registerSunShadowsConsoleObjects()
{
    return mainConsoleObjects->registerConsoleObjects(consoleBindingList(kSunShadowsConsoleTag));
}

bool unregisterSunShadowsConsoleObjects()
{
    return mainConsoleObjects->unregisterConsoleObjects(consoleBindingList(kSunShadowsConsoleTag));
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
