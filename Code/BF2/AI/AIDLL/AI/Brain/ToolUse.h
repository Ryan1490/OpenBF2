#pragma once
// [CHOSEN, not recovered] docs/bot-commander.md, docs/bot-soldiers.md: what WorkBrain and GearBrain both ask about a weapon.

#include <cmath>
#include <vector>

#include "BrainWorld.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIUtils/IgnoreListPredicate.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../Main/CommonSingletonServer.h"
#include "../../../AIInterface/BFKnowledge/BFObjectEnvironment.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../AIInterface/BFKnowledge/IWeapon.h"
#include "../../../../IO/Input/PlayerInput.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

inline IPIArmament* armsOf(Information* own) { return own && own->hasArmament() ? own->getArmament() : 0; }

inline bool isKey(int key) { return key >= 0 && key < static_cast<int>(io::PINone); }

inline WeaponInfo* weaponOf(Information* own, int index)
{
    IPIArmament* const arms = armsOf(own);
    return !arms || index < 0 || index >= static_cast<int>(arms->getWeapons().size())
               ? 0 : WeaponInfoManager::m_instance->getInformation(arms->getWeapon(index));
}

inline int countOfWeapons(Information* own)
{
    IPIArmament* const arms = armsOf(own);
    return arms ? static_cast<int>(arms->getWeapons().size()) : 0;
}

// Rounds in it and for it (both of the original's counts are that); a large number when it never runs dry.
inline int roundsOf(const WeaponInfo* weapon) { return weapon->getAmmo() < 0 ? 100000 : weapon->getAmmo(); }
// And in the magazine that is in it.
inline int loadedOf(const WeaponInfo* weapon) { return weapon->getWeapon() ? weapon->getWeapon()->getAmmoInMag(0) : 0; }

inline bool hitsBefore(const Vec3& from, const Vec3& to, IAIObject* self, Vec3& hit)
{
    std::vector<IAIObject*> ignored(1, self);
    IgnoreListPredicate predicate(ignored);
    hit = to;
    return static_cast<IAIObjectEnvironment*>(CommonSingletonServer::m_iaiObjectEnvironment)->collideLineWithWorld(from, to, &predicate, &hit);
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
