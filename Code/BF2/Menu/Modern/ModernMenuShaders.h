// [CHOSEN, not recovered] docs/graphics-settings.md, "Renderer and shaders". The shaders that the engine makes ahead: how far it is,
// for the main menu, and the row of the options page that has them all made again. Windows client only.
#ifndef MENU_MODERN_SHADERS_H
#define MENU_MODERN_SHADERS_H

#include "ModernMenuGame.h"
#include "ModernMenuUi.h"

namespace dice {
namespace hfe {
namespace modern {
namespace shaders {

modernmenu::ShaderWork work();                                          // nothing where the engine makes none ahead
void add(std::vector<modernmenu::SettingRow>& rows, bool inMatch);      // each time the rows are shown
bool step(const std::string& name, bool inMatch);                       // false when that row is not this one
std::string notice(std::string& about);                                 // as bots::notice

} // namespace shaders
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // MENU_MODERN_SHADERS_H
