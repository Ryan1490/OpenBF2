// [CHOSEN, not recovered] Client console properties openbf2.controls.* (Game/GameClient/InputComfort.h) and
// openbf2.view.* (ViewField.h). Not recovered
// Battlefield 2 1.50 commands. Client images only; the dedicated server does not register them. docs/controls.md

#include "../../Core/ConsoleObjectMacro.h"

#if !DEDICATED

#include "../../IO/Input/RawMouse.h"
#include "../Feel/DeathEngine.h"
#include "../Feel/FeelEngine.h"
#include "../Feel/ShakeEngine.h"
#include "../GameClient/InputComfort.h"
#include "../GameClient/ViewField.h"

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

// openbf2.view.soldier, land, sea, plane, helicopter, free: how much of the field of view of the mod is seen, 0.6 to 1 (retail).
#define BF2_VIEW_SHARE(name, place)                                                                                                          \
    BF2_CONSOLE_PROPERTY_FN_NAMED("view." #name, float, true, viewfield::share(viewfield::place),                                            \
                                  [](float value) { viewfield::setShare(viewfield::place, value); }, kControlsConsoleTag)
BF2_VIEW_SHARE(soldier, OnFoot)
BF2_VIEW_SHARE(land, OnLand)
BF2_VIEW_SHARE(sea, AtSea)
BF2_VIEW_SHARE(plane, InPlane)
BF2_VIEW_SHARE(helicopter, InHelicopter)
BF2_VIEW_SHARE(free, FreeCamera)
#undef BF2_VIEW_SHARE
// openbf2.view.freePace 0.1 to 10, openbf2.view.freeLook 0.1 to 5: how fast the free camera flies and turns; 1 is retail.
BF2_CONSOLE_PROPERTY_FN_NAMED("view.freePace", float, true, viewfield::pace(), viewfield::setPace, kControlsConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("view.freeLook", float, true, viewfield::look(), viewfield::setLook, kControlsConsoleTag)

// openbf2.view.shake 0 to 100: how much of the shaking of the view the player wants (docs/camera-shake.md); 100 is what the mod says.
BF2_CONSOLE_PROPERTY_FN_NAMED("view.shake", int, true, feel::amount(), feel::setAmount, kControlsConsoleTag)

// openbf2.view.blur, openbf2.view.ringing 0 to 100: how much of the blur of a bomb and of suppression, and how loud what rings in his ears is (docs/stun.md).
BF2_CONSOLE_PROPERTY_FN_NAMED("view.blur", int, true, feel::blur(), feel::setBlur, kControlsConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("view.ringing", int, true, feel::ringing(), feel::setRinging, kControlsConsoleTag)
// openbf2.view.death 2, 1, 0: the view of who falls and dies as the mod has it, without the shock and the leaning, or with nothing that moves by itself (docs/death-camera.md).
BF2_CONSOLE_PROPERTY_FN_NAMED("view.death", int, true, feel::deathManner(), feel::setDeathManner, kControlsConsoleTag)
// openbf2.feel.wholeBlur 0/1: who plays in a match on this computer cannot make that blur less for himself.
BF2_CONSOLE_PROPERTY_FN_NAMED("feel.wholeBlur", bool, true, feel::wholeBlur(), feel::setWholeBlur, kControlsConsoleTag)

// openbf2.feel.workshop 0/1: the options have lines that set the numbers of whatever has shaken the view, in a match on this computer. For whoever makes a mod.
BF2_CONSOLE_PROPERTY_FN_NAMED("feel.workshop", bool, true, feel::workshop(), feel::setWorkshop, kControlsConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2ControlsConsoleObjects()
{
    return consoleBindingList(kControlsConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !DEDICATED
