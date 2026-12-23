// [CHOSEN, not recovered] docs/arsenal.md. Reads out of the templates of the mod what a weapon does (WeaponFacts.h), the way the engine will use it: the
// damage goes through the materials of the level, onto the body of a soldier of the other side.
#ifndef GAME_ARSENAL_WEAPONREADER_H
#define GAME_ARSENAL_WEAPONREADER_H

#include "WeaponFacts.h"

namespace dice {
namespace hfe {
namespace world { class IObjectTemplate; }
namespace arsenal {

Facts factsOf(const world::IObjectTemplate* weapon, int enemy);         // `enemy`: the side that it is used against
const Scale& scaleOf(int team);                 // of what the kits of that side can hold on this level
void forget();                                  // the templates go

} // namespace arsenal
} // namespace hfe
} // namespace dice

#endif // GAME_ARSENAL_WEAPONREADER_H
