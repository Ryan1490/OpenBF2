// [CHOSEN, not recovered] docs/navmesh.md. The bots' rows of the options page: a navigation mesh of its own for every map of the mod,
// or for one of them. Windows client only.
#ifndef MENU_MODERN_BOTS_H
#define MENU_MODERN_BOTS_H

#include "ModernMenuUi.h"

namespace dice {
namespace hfe {
namespace modern {
namespace bots {

bool isShown();                                             // not in a mod whose bots go by another mesh
void add(std::vector<modernmenu::SettingRow>& rows);        // each time the rows are shown
bool step(const std::string& name, int direction);          // false when that row is not one of these
std::string notice(std::string& about);                     // how far it is, as the other notices: the name of a text, and its "#"

} // namespace bots
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // MENU_MODERN_BOTS_H
