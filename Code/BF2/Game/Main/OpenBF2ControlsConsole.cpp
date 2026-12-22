// [CHOSEN, not recovered] Client console properties openbf2.controls.* (Game/GameClient/InputComfort.h). Not recovered
// Battlefield 2 1.50 commands. Client images only; the dedicated server does not register them. docs/controls.md

#include "../../Core/ConsoleObjectMacro.h"

#if !DEDICATED

#include "../../IO/Input/RawMouse.h"
#include "../GameClient/InputComfort.h"

namespace dice {
namespace hfe {

namespace {
const char* const kControlsConsoleTag = "openbf2.controls.console";
}

// Access 1, so the typed in-game console can use them.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// openbf2.controls.parachuteOnJump 0/1: the jump key opens the parachute in a fall (1, the default).
BF2_CONSOLE_PROPERTY_FN_NAMED("controls.parachuteOnJump", bool, true, input_comfort::settings().parachuteOnJump,
                              input_comfort::setParachuteOnJump, kControlsConsoleTag)
// openbf2.controls.holdToAim 0/1: aim as long as the key is held (1) or change it at each press (0, retail).
BF2_CONSOLE_PROPERTY_FN_NAMED("controls.holdToAim", bool, true, input_comfort::settings().holdToAim,
                              input_comfort::setHoldToAim, kControlsConsoleTag)
// openbf2.controls.crouchToggle 0/1: one press crouches until the next one. BF2CE has the same command.
BF2_CONSOLE_PROPERTY_FN_NAMED("controls.crouchToggle", bool, true, input_comfort::settings().crouchToggle,
                              input_comfort::setCrouchToggle, kControlsConsoleTag)
// openbf2.controls.sprintToggle 0/1: one press sprints until the soldier stops, lies down, fires or aims.
BF2_CONSOLE_PROPERTY_FN_NAMED("controls.sprintToggle", bool, true, input_comfort::settings().sprintToggle,
                              input_comfort::setSprintToggle, kControlsConsoleTag)
// openbf2.controls.aimSpeed <factor>: of the mouse while aiming on foot, 0.1 to 5; 1 is retail.
BF2_CONSOLE_PROPERTY_FN_NAMED("controls.aimSpeed", float, true, input_comfort::settings().aimSpeed,
                              input_comfort::setAimSpeed, kControlsConsoleTag)
// openbf2.controls.rawMouse 0/1: read the mouse through Windows' raw input instead of DirectInput.
BF2_CONSOLE_PROPERTY_FN_NAMED("controls.rawMouse", bool, true, io::raw_mouse::wanted(), io::raw_mouse::want,
                              kControlsConsoleTag)

// openbf2.controls.windowsKey 0/1: outside of the full screen the Windows key works (1, the default) or not (0, retail).
BF2_CONSOLE_PROPERTY_FN_NAMED("controls.windowsKey", bool, true, input_comfort::settings().windowsKey,
                              input_comfort::setWindowsKey, kControlsConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2ControlsConsoleObjects()
{
    return consoleBindingList(kControlsConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !DEDICATED
