// [CHOSEN, not recovered] docs/accessories.md, "Lasers and lamps". What shines from the weapons of the soldiers: accessories with a laser or a lamp.
// Everybody sees it who plays with OpenBF2. The key for flares (c_PIFlareFire), which does nothing on foot in the game, turns it on and off.
#ifndef GAME_KITS_WEAPONRAYS_H
#define GAME_KITS_WEAPONRAYS_H

#include "../../Math/Mat4.h"

namespace dice {
namespace hfe {
namespace world { class IObject; class IPlayer; }
namespace kits {
namespace weaponrays {

// On the server: that key went down. It keeps whether his kit shines (KitContents.h), and tells the others with what is in that (KitContentsEvent.h).
void pressed(world::IPlayer& player);
void levelBegins();
// What he has in his hands on foot, 0: nothing; `on`: it shines.
world::IObject* inHands(world::IPlayer& player, bool& on);
// Something shines from the weapon in his hands that one sees as it is, or, with `infrared`, only through goggles.
bool shining(world::IPlayer& player, bool infrared);

#if !DEDICATED
// Before each picture, once its camera stands. `projection`: of the last picture, for how wide this one is.
void frame(const Mat4& camera, const Mat4* projection, float step);
#endif

} // namespace weaponrays
} // namespace kits
} // namespace hfe
} // namespace dice

#endif // GAME_KITS_WEAPONRAYS_H
