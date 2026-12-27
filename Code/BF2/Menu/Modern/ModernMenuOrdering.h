// [CHOSEN, not recovered] docs/orders.md. The wheel of the orders on the engine's side: what he looks at when he opens it, who is meant, and what is sent. It
// takes the place of the rose that the mod has for a leader and for a commander; a member keeps his. pages/field.rml draws it.
#ifndef MENU_MODERN_ORDERING_H
#define MENU_MODERN_ORDERING_H

#include "ModernMenuGame.h"
#include "../../Game/Orders/OrderWheel.h"
#include "ModernMenuSpawning.h"

namespace dice {
namespace hfe {
namespace modern {
namespace ordering {

void begins();                                  // tells the HUD (Menu/OwnWheel.h) who stands in for its rose
bool open();
void closes();                                  // without an order
void frame();                                   // once for every picture
// An order that is not from the wheel: orders::Deed or orders::Means, the other one -1. `who`: a bot of his squad, a squad for a commander, -1: all of his
// squad, or the squad that is nearest.
bool gives(const dice::hfe::orders::Aim& aim, int deed, int means, int who);
bool gives(double x, double z, int deed, int means, const std::vector<int>& bots, const modernmenu::MapCard* card);         // Game::squadOrder
bool asks(int means);                           // orders::Means: a leader asks the commander for that, where he looks to at this moment
std::string placeCalled(const std::string& told, const modernmenu::MapCard* card);         // by the name that the bots have for it
modernmenu::FieldWheel wheel(const std::shared_ptr<const modernmenu::MapCard>& card, const spawning::Help& help);

} // namespace ordering
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // MENU_MODERN_ORDERING_H
