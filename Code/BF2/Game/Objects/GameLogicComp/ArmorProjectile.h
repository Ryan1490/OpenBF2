// [CHOSEN, not recovered] Destructible projectiles. Retail ArmorGLComp::isInvunerable (ELF 0x821C070)
// makes every GenericProjectile invulnerable, so mines, C4 and bombs with an armor component can
// never be destroyed. Here a projectile with armor can be, under the per-template rules below.
// The policies live beside the recovered template so its layout stays unchanged; a template
// that sets none of them gets the defaults.
#pragma once
#include <cmath>
#include <set>
#include <unordered_map>

namespace dice { namespace hfe { namespace world {
class ArmorGLCompTemplate;
class IObject;
class IArmorGLComp;
class IPlayer;
namespace projectile_armor {

// Engine side, GameLogicDamage.cpp: true when the projectile owning this armor refuses the hit.
bool refusesDamage(IObject* owner, IArmorGLComp* armor, int team, IPlayer* attacker);

enum Source { DirectHits = 1, Explosions = 2 };

struct Policy {
    bool destructibleInFlight = true;   // armor.destructibleInFlight
    int inFlightDamageFrom = DirectHits | Explosions;   // armor.inFlightDamageFrom
    bool friendlyDamageInFlight = false; // armor.friendlyDamageInFlight
    bool detonateOnDestroy = true;      // armor.detonateOnDestroy, 0 = disappears
    int aiTarget = -1;                  // armor.aiTarget, for every object: 0 no bot ever takes it for a target, 1 those of the
                                        // other side shoot at it when they see it, -1 nothing said: as the game does
};

// Whether they shoot at a thing that lies or stands there. `beacon`: radarAITarget of its Ability component says so.
inline bool wantedByBots(const Policy& p, bool beacon) { return p.aiTarget < 0 ? beacon : p.aiTarget == 1; }

// At rest (laid, stuck) the game's own damage and friendly-fire rules decide.
inline bool allowsDamage(const Policy& p, bool flying, bool explosion, bool friendly)
{
    if (!flying)
        return true;
    if (!p.destructibleInFlight)
        return false;
    if (!(p.inFlightDamageFrom & (explosion ? Explosions : DirectHits)))
        return false;
    return !friendly || p.friendlyDamageInFlight;
}

// A stuck projectile's physics is disabled but keeps the speed it had when it stuck: only a
// running, awake body counts as moving.
inline bool inFlight(bool attached, bool physicsRunning, float speed)
{
    return !attached && physicsRunning && speed > 1.0f;
}

inline bool validMask(int v) { return v >= 0 && v <= (DirectHits | Explosions); }

// Broad phase of the target pass: does the segment a->b pass within r of the sphere centred on c?
inline bool segmentHitsSphere(float ax, float ay, float az, float bx, float by, float bz,
                              float r, float cx = 0, float cy = 0, float cz = 0)
{
    if (!(r > 0))
        return false;
    const float dx = bx - ax, dy = by - ay, dz = bz - az;
    const float fx = ax - cx, fy = ay - cy, fz = az - cz;
    const float len2 = dx * dx + dy * dy + dz * dz;
    float t = 0;
    if (len2 > 0) {
        t = -(fx * dx + fy * dy + fz * dz) / len2;
        t = t < 0 ? 0 : (t > 1 ? 1 : t);
    }
    const float px = fx + t * dx, py = fy + t * dy, pz = fz + t * dz;
    return px * px + py * py + pz * pz <= r * r;
}

// An explosion's grid query never returns a template with createNotInGrid (every AIX bomb), so
// GameLogicExplosion also walks the live list below: such a projectile counts when its centre
// lies strictly inside the blast radius (offset d from the blast).
inline bool blastReaches(float dx, float dy, float dz, float radius)
{
    return radius > 0 && dx * dx + dy * dy + dz * dz < radius * radius;
}

// Closest approach to the origin of the relative path a->b during one tick: t in [0, 1] along
// it, and the squared distance there.
inline float closestApproach(float ax, float ay, float az, float bx, float by, float bz, float& t)
{
    const float dx = bx - ax, dy = by - ay, dz = bz - az;
    const float len2 = dx * dx + dy * dy + dz * dz;
    t = 0;
    if (len2 > 0) {
        t = -(ax * dx + ay * dy + az * dz) / len2;
        t = t < 0 ? 0 : (t > 1 ? 1 : t);
    }
    const float px = ax + t * dx, py = ay + t * dy, pz = az + t * dz;
    return px * px + py * py + pz * pz;
}

// Proximity fuse (detonation.triggerOnProjectiles 1): an armored projectile sets it off when
// both sides are known and differ, and it is flying at least at triggerVictimMinSpeed.
inline bool fuseAccepts(int ownTeam, int targetTeam, bool targetFlying, float targetSpeed, float minSpeed)
{
    return ownTeam > 0 && targetTeam > 0 && ownTeam != targetTeam && targetFlying
        && !(targetSpeed < minSpeed);
}

// detonation.triggerOnProjectiles per detonation template; absent = off, as in retail.
struct Fuses {
    std::unordered_map<const void*, bool> models;
    bool onProjectiles(const void* t) const {
        auto found = models.find(t);
        return found != models.end() && found->second;
    }
};
inline Fuses& fuses() { static Fuses instance; return instance; }

struct Registry {
    std::unordered_map<const ArmorGLCompTemplate*, Policy> models;
    const Policy& policy(const ArmorGLCompTemplate* t) const {
        static const Policy defaults;
        auto found = models.find(t);
        return found == models.end() ? defaults : found->second;
    }
};
inline Registry& registry() { static Registry instance; return instance; }

// Every live projectile that carries armor, on server and client alike. Retail never lets two
// projectiles meet (every GenericProjectileTemplate has collision group 8), and a stuck projectile
// leaves the collision walk altogether (stickAbsolute clears flag 0x100; stick makes it a child
// outside its host's response chain). ResponsePhysicsManager therefore runs one extra pass for each
// moving Point / RotationalPoint object against this list, through the response's own
// checkObjectVsObject: the impact then takes the ordinary collision path. Projectiles without
// armor never enter, so they keep passing through each other as in retail.
inline std::set<IObject*>& targets() { static std::set<IObject*> live; return live; }

// And every other object whose armor says aiTarget 1. Server and client; only the bots of the server ask.
inline std::set<IObject*>& marked() { static std::set<IObject*> live; return live; }

// Set while GameLogicExplosion hands out its queued damage: tells a blast from a direct hit.
inline bool& explosionDamage() { static bool active = false; return active; }
struct ExplosionScope {
    ExplosionScope() { explosionDamage() = true; }
    ~ExplosionScope() { explosionDamage() = false; }
};
}
} } }
