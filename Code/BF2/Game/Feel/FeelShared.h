// [CHOSEN, not recovered] docs/stun.md. What the files of this folder share among themselves.
#ifndef GAME_FEEL_FEELSHARED_H
#define GAME_FEEL_FEELSHARED_H

#include "FeelRules.h"
#include "../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace world { class IObject; class IPlayer; }

namespace feel {

bool  isSoldier(world::IObject* object);
bool  isOpen(world::IObject* seat);             // a seat without a roof; on foot, on a ladder and under a parachute there is none either
Vec3  chest(world::IPlayer& player);            // of his body, which he must have
bool  covered(const Vec3& at, world::IPlayer& player);      // something solid stands between him and what burst there
float stunned(const Stun& stun, const Vec3& at, world::IPlayer& player, world::IPlayer* shooter, bool friendsHurt);     // stunShare, or 0
bool  serverRuns(int player);

} // namespace feel
} // namespace hfe
} // namespace dice

#endif // GAME_FEEL_FEELSHARED_H
