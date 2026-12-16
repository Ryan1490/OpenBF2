// [CHOSEN, not recovered] docs/retail-fixes.md: Weapons say what bots use them for.
// weaponTemplate.weaponType and the settings that go with it. Plain data, tested by
// Code/Tests/gadget_rules.cpp.

#ifndef AI_AIINTERFACE_BFKNOWLEDGE_WEAPONUSE_H
#define AI_AIINTERFACE_BFKNOWLEDGE_WEAPONUSE_H

#include <cctype>
#include <string>

namespace dice {
namespace hfe {
namespace ai {

enum WeaponRole
{
    WRUndeclared, WRDefault, WRHealing, WRRepair, WRAmmo, WRRevive, WRC4, WRSmoke, WRAntiTank, WRGrenade, WRSniper,
    WRCount
};

inline const char* weaponRoleName(WeaponRole role)
{
    static const char* const names[WRCount] = {"", "Default", "Healing", "Repair", "Ammo", "Revive", "C4", "Smoke",
                                               "AntiTank", "Grenade", "Sniper"};
    return role >= 0 && role < WRCount ? names[role] : "";
}

// WRUndeclared for a name nobody knows.
inline WeaponRole weaponRoleFromName(const std::string& name)
{
    for (int role = WRDefault; role < WRCount; ++role)
    {
        const char* const known = weaponRoleName(static_cast<WeaponRole>(role));
        std::string::size_type i = 0;
        while (i < name.size() && known[i]
               && std::tolower(static_cast<unsigned char>(name[i])) == std::tolower(static_cast<unsigned char>(known[i])))
            ++i;
        if (i == name.size() && !known[i])
            return static_cast<WeaponRole>(role);
    }
    return WRUndeclared;
}

struct WeaponUse
{
    WeaponRole role = WRUndeclared;

    struct { float delay = 25.0f, squadDelay = 10.0f, targetDelay = 15.0f, friendlyRadius = 10.0f;
             int minEnemies = 1, keep = 0; bool onlyHidden = true; } grenade;
    struct { float revive = 4.0f, cross = 3.0f, flag = 2.0f, retreat = 1.0f;     // 0 = never
             float squadDelay = 45.0f, waitTime = 4.0f; } smoke;
    struct { bool moveAfterShot = true, flank = false; int maxShooters = 2; } antiTank;
    struct { float radius = 40.0f; int maxEnemies = -1; } revive;                // -1 = any number
    struct { float below = 0.75f, radius = 75.0f; } heal;
    struct { float below = 0.49f, radius = 75.0f; } ammo;
    struct { bool overwatch = true, priority = true; int shotsBeforeMove = 4; float moveDistance = 15.0f; } sniper;

    // ai::WeaponType for the rest of the AI, from what WeaponObject::init guessed. Smoke is a type that
    // no retail behaviour fires.
    int engineType(int guessed) const
    {
        switch (role)
        {
        case WRUndeclared: return guessed;
        case WRHealing:
        case WRRepair:     return 1;
        case WRAmmo:       return 2;
        case WRRevive:     return 3;
        case WRC4:         return 4;
        case WRSmoke:      return 5;
        default:           return 0;
        }
    }
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIINTERFACE_BFKNOWLEDGE_WEAPONUSE_H
