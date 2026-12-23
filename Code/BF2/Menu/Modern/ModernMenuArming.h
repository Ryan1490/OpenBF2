// [CHOSEN, not recovered] docs/arsenal.md. What the page of the weapons shows and does, on the engine's side: what a weapon does with those things on it,
// where they are on the picture of it, and what is behind it.
#ifndef MENU_MODERN_ARMING_H
#define MENU_MODERN_ARMING_H

#include "ModernMenuGame.h"
#include "ModernMenuSpawning.h"
#include "../../RendMisc/ShownThing.h"

namespace dice {
namespace hfe {
namespace modern {
namespace arming {

bool offered();                                 // the mod has not taken the page away
bool open();                                    // it has the screen: pageOf
void turnTo(int page);                          // 2: this one
modernmenu::ArsenalSheet sheet(const modernmenu::ArsenalThing& thing, const spawning::Help& help);
modernmenu::ArsenalSpot  spot(const std::string& type);         // of the thing that stands there now
std::string behind(const std::string& chosen);                  // "soft", "clear" or "dark"; empty: only asked
void frame(bool there);                         // the page has the screen: something else lies behind the weapon
Backdrop backdropNow();
arsenal::Scale scale();

} // namespace arming
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // MENU_MODERN_ARMING_H
