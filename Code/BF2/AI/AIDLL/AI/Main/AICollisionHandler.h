// Handles collisions in the AI module.
// Preserve virtual declaration order. Parameter types are attested by the libaidll.so mangled
// names. [INFERRED] the int return types: the shipped bodies of handleIndirectProjectileHit,
// handleProjectileMiss, shooterUpdate and handleProjectileTimeout set no return value and
// every engine caller discards it; victimUpdate answers 0/1 and BFCollisionHandler tests it.
// [INFERRED] Source placement.

#ifndef AI_AIDLL_AI_MAIN_AICOLLISIONHANDLER_H
#define AI_AIDLL_AI_MAIN_AICOLLISIONHANDLER_H

#include <string>
#include <vector>
#include <list>
#include <set>
#include <map>

#include "AIDllTypes.h"

namespace dice {
namespace hfe {
namespace ai {

// Collision-handler interface. Registration guards the roster static, which may remain
// stale until updateStaticMethods refreshes it.
class IAICollisionHandler
{
public:
    IAICollisionHandler();
    virtual ~IAICollisionHandler();
    virtual void handleProjectileFire(const Vec3&, world::IObject *, const Mat4&, int, IAIObject *, int, int) = 0;
    virtual int handleIndirectProjectileHit(int, IAIObject *, int, const Vec3&, int) = 0;
    virtual int handleIndirectProjectileHit(int, IAIObject *, const Vec3&, int) = 0;
    virtual int handleProjectileDamage(IAIObject *, IAIObject *, const int&, int) = 0;
    virtual int handleProjectileMiss(IAIObject *, int, int, const Vec3&) = 0;
    virtual int victimUpdate(int, int, const Vec3&, IAIObject *, IAIObject *) = 0;
    virtual int shooterUpdate(int, int, world::IObject *, IAIObject *, const Vec3&) = 0;
    virtual int handleProjectileTimeout(int, int, const Vec3&, bool) = 0;
    virtual void handleExplosion(const Vec3& position, float radius) = 0;   // [CHOSEN] docs/bot-brain.md
    virtual void handleFlash(const Vec3& at, float radius, float shortest, float longest) = 0;      // [CHOSEN] docs/bot-soldiers.md
    // [CHOSEN] docs/stun.md, docs/suppression.md. A bomb has stunned the bot of this player for so long.
    virtual void handleStun(int playerId, float seconds) = 0;
    // What the mod says about the round that the next reports are of: how much it presses (1: a rifle; below 0: it says nothing, and the weapon counts), up to
    // which part of his fear, and whether a hit spoils his aim.
    virtual void sayOfRound(float weight, float most, bool jolts) = 0;
};

// AICollisionHandler - sizeof == 4, from BF2AI::init step 10.
class AICollisionHandler : public IAICollisionHandler
{
public:
    AICollisionHandler();
    virtual ~AICollisionHandler();

    // IAICollisionHandler
    virtual void handleProjectileFire(const Vec3&, world::IObject *, const Mat4&, int, IAIObject *, int, int);
    virtual int handleIndirectProjectileHit(int, IAIObject *, int, const Vec3&, int);
    virtual int handleIndirectProjectileHit(int, IAIObject *, const Vec3&, int);
    virtual int handleProjectileDamage(IAIObject *, IAIObject *, const int&, int);
    virtual int handleProjectileMiss(IAIObject *, int, int, const Vec3&);
    virtual int victimUpdate(int, int, const Vec3&, IAIObject *, IAIObject *);
    virtual int shooterUpdate(int, int, world::IObject *, IAIObject *, const Vec3&);
    virtual int handleProjectileTimeout(int, int, const Vec3&, bool);
    virtual void handleExplosion(const Vec3& position, float radius);
    virtual void handleFlash(const Vec3& at, float radius, float shortest, float longest);
    virtual void handleStun(int playerId, float seconds);
    virtual void sayOfRound(float weight, float most, bool jolts);

    // Non-virtual helpers (mangled names in libaidll.so; [INFERRED] access and return spelling:
    // checkIfGrenade and updateBotsOnProjectile set no return value, isC4 materialises a bool).
    void checkIfGrenade(Bot* bot, IAIObject* projectile, const Vec3& position);   // 0x382D00
    bool isC4(IAIObject* object);                                                 // 0x382FE0
    void updateBotsOnProjectile(IAIObject* projectile, const Vec3& position);     // 0x3830B0
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_MAIN_AICOLLISIONHANDLER_H
