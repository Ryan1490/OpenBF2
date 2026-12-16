// [CHOSEN, not recovered] Bot fire log (BotFire.log): every projectile a bot fires at the target its AI
// chose is followed until it ends; one line per shot gives the range, the target's speed and
// acceleration, the weapon's deviation, the projectile's closest approach to the target and whether it
// damaged it. Off unless BF2_FIRE_LOG names categories (BotFireLogMath.h). Server side; retail BF2 has
// no such log. The AI image publishes each bot's target (IAIGameEffector::setBotFireTarget).

#ifndef GAME_GAMESERVER_BOTFIRELOG_H
#define GAME_GAMESERVER_BOTFIRELOG_H

#include "../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace world {
class IObject;
class IPlayer;
}

namespace firelog {

bool enabled();
// The bot's current target, null when it has none (or aims at something the log does not follow).
void setTarget(world::IPlayer* shooter, world::IObject* target);
// FireComp::setupProjectile: a projectile left the firearm with this velocity; deviation in degrees.
void shot(world::IPlayer* shooter, world::IObject* firearm, world::IObject* projectile,
          const Vec3& velocity, float deviation);
// GameLogicDamage::serverGiveDamage: damage reached object (the armour's owner) from source.
void damage(world::IObject* owner, world::IObject* source);
// Once per server frame: the shots in flight are followed, the ended ones written.
void update();
// Level unload: everything forgotten.
void reset();

} // namespace firelog
} // namespace hfe
} // namespace dice

#endif // GAME_GAMESERVER_BOTFIRELOG_H
