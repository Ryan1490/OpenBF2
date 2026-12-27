// [CHOSEN, not recovered] docs/camera-shake.md. The lines of the options that set what shakes the view, while a match runs on this computer: for whoever makes a mod. Windows client only.
#ifndef MENU_MODERN_SHAKE_H
#define MENU_MODERN_SHAKE_H

#include "ModernMenuUi.h"

namespace dice {
namespace hfe {
namespace modern {
namespace shaking {

void add(std::vector<modernmenu::SettingRow>& rows);        // nothing without openbf2.feel.workshop 1
bool step(const std::string& name, int direction, bool& shows);     // false when that row is not one of these; shows: the game behind the page is to be seen now
bool slide(const std::string& name, float fraction, bool done, bool& shows);
std::string notice(std::string& about);

} // namespace shaking
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // MENU_MODERN_SHAKE_H
