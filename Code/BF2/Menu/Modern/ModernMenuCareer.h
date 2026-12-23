// [CHOSEN, not recovered] docs/career.md. What the page of the career shows, on the engine's side.
#ifndef MENU_MODERN_CAREER_H
#define MENU_MODERN_CAREER_H

#include "ModernMenuSpawning.h"

namespace dice {
namespace hfe {
namespace modern {
namespace careering {

modernmenu::CareerScreen screen(const spawning::Help& help, const std::string& mod);
unsigned version();                             // another one: something of it has changed
void remember(const spawning::Help& help, const std::string& mod);          // once in each level: the weapons that the classes can open
bool open(int place, const std::string& mod);   // one more of that class; where no level is loaded, too

} // namespace careering
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // MENU_MODERN_CAREER_H
