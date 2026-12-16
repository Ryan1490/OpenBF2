// [CHOSEN, not recovered] Pure helpers of the bot fire log (BotFireLog.cpp): no engine type, tested by
// Code/Tests/bot_fire_log.cpp. Retail BF2 has no such log.

#ifndef GAME_GAMESERVER_BOTFIRELOGMATH_H
#define GAME_GAMESERVER_BOTFIRELOGMATH_H

#include <cctype>
#include <cmath>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace firelog {

struct V3
{
    float x, y, z;
};

// Shooter categories, the bits of BF2_FIRE_LOG.
enum Category
{
    kAutoController = 1,
    kGunner = 2,    // a vehicle seat that is not an aircraft's driver
    kSoldier = 4,   // on foot
    kPilot = 8,     // driver of a jet (VCAir) or a helicopter (VCHelicopter)
    kAll = 15
};

// BF2_FIRE_LOG: absent, empty, 0 or not a number = off; a number = the category bits; "all" = all.
inline int parseMask(const char* value)
{
    if (!value || !*value)
        return 0;
    if ((value[0] == 'a' || value[0] == 'A') && (value[1] == 'l' || value[1] == 'L')
        && (value[2] == 'l' || value[2] == 'L') && !value[3])
        return kAll;
    if (!std::isdigit(static_cast<unsigned char>(value[0])))
        return 0;
    return static_cast<int>(std::strtol(value, 0, 10)) & kAll;
}

// driverVehicleCategory: the root vehicle's category when the shooter sits in its driver seat, else -1.
inline int category(bool autoController, bool onFoot, int driverVehicleCategory)
{
    if (autoController)
        return kAutoController;
    if (onFoot)
        return kSoldier;
    if (driverVehicleCategory == 2 || driverVehicleCategory == 3)
        return kPilot;
    return kGunner;
}

inline const char* categoryName(int c)
{
    switch (c)
    {
    case kAutoController: return "autoController";
    case kSoldier:        return "soldier";
    case kPilot:          return "pilot";
    default:              return "gunner";
    }
}

inline float length(const V3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

// Closest distance to the origin of the segment a -> b (the projectile's position relative to the
// target at two successive updates, the relative motion taken as linear in between); s in [0, 1].
inline float segmentClosest(const V3& a, const V3& b, float& s)
{
    const V3 d = {b.x - a.x, b.y - a.y, b.z - a.z};
    const float dd = d.x * d.x + d.y * d.y + d.z * d.z;
    s = 0.0f;
    if (dd > 1e-12f)
    {
        s = -(a.x * d.x + a.y * d.y + a.z * d.z) / dd;
        s = s < 0.0f ? 0.0f : (s > 1.0f ? 1.0f : s);
    }
    const V3 p = {a.x + d.x * s, a.y + d.y * s, a.z + d.z * s};
    return length(p);
}

// |v1 - v0| / dt, 0 without time.
inline float acceleration(const V3& v0, const V3& v1, float dt)
{
    if (dt <= 0.0f)
        return 0.0f;
    const V3 d = {v1.x - v0.x, v1.y - v0.y, v1.z - v0.z};
    return length(d) / dt;
}

} // namespace firelog
} // namespace hfe
} // namespace dice

#endif // GAME_GAMESERVER_BOTFIRELOGMATH_H
