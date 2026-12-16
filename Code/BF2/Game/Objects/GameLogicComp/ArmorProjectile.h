// [CHOSEN, not recovered] Destructible projectiles. Retail ArmorGLComp::isInvunerable (ELF 0x821C070)
// makes every GenericProjectile invulnerable, so mines, C4 and bombs with an armor component can
// never be destroyed. Here a projectile with armor can be, under the per-template rules below.
// The policies live beside the recovered template so its layout stays unchanged; a template
// that sets none of them gets the defaults.
#pragma once
#include <cmath>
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
    float inFlightHitRadius = 0;        // armor.inFlightHitRadius, 0 = the collision mesh only
    bool detonateOnDestroy = true;      // armor.detonateOnDestroy, 0 = disappears
};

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

inline bool inFlight(bool attached, float speed) { return !attached && speed > 1.0f; }

inline bool validMask(int v) { return v >= 0 && v <= (DirectHits | Explosions); }
inline bool validRadius(float v) { return std::isfinite(v) && v >= 0; }

// Does the segment a->b pass within r of the sphere centred on c (the origin by default)?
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

struct Registry {
    std::unordered_map<const ArmorGLCompTemplate*, Policy> models;
    const Policy& policy(const ArmorGLCompTemplate* t) const {
        static const Policy defaults;
        auto found = models.find(t);
        return found == models.end() ? defaults : found->second;
    }
};
inline Registry& registry() { static Registry instance; return instance; }

// Set while GameLogicExplosion hands out its queued damage: tells a blast from a direct hit.
inline bool& explosionDamage() { static bool active = false; return active; }
struct ExplosionScope {
    ExplosionScope() { explosionDamage() = true; }
    ~ExplosionScope() { explosionDamage() = false; }
};
}
} } }
