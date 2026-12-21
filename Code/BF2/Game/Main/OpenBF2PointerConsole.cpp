// [CHOSEN, not recovered] Client console properties openbf2.hud.pointer.* (Menu/HudPointerSettings.h).
// Not a recovered Battlefield 2 1.50 command. Client images only; the dedicated server does not
// register them.
//
// A separate translation unit with its own list, so it does not depend on the rest of openbf2.*.

#include "../../Core/ConsoleObjectMacro.h"

#if !DEDICATED

#include "../../Menu/HudPointerSettings.h"

namespace dice {
namespace hfe {

namespace {
const char* const kPointerConsoleTag = "openbf2.pointer.console";
}

// Access 1, so the typed in-game console can use them.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// openbf2.hud.pointer.perFrame 0/1: move the HUD pointer every frame (1, the default) or once per
// tick (0, retail). speed and screenPixels apply while it is 1.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.pointer.perFrame", bool, true, hud_pointer::settings().perFrame,
                              hud_pointer::setPerFrame, kPointerConsoleTag)
// openbf2.hud.pointer.speed <factor>: pointer travel per mouse count.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.pointer.speed", float, true, hud_pointer::settings().speed,
                              hud_pointer::setSpeed, kPointerConsoleTag)
// openbf2.hud.pointer.screenPixels 0/1: speed 1.0 is one screen pixel per count (1) or retail travel
// (0, the default).
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.pointer.screenPixels", bool, true, hud_pointer::settings().screenPixels,
                              hud_pointer::setScreenPixels, kPointerConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2PointerConsoleObjects()
{
    return consoleBindingList(kPointerConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !DEDICATED
