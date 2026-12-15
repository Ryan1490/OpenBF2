// Package C (ai-w1-c-actions): recovered from libaidll.so 1.5.3153 (ia-32); ELF addresses on every body.

// static init: ELF 0x1F24B0 (__tcf_0 0x1F2510, _GLOBAL__I 0x1F2540): <iostream>'s Init object only.
#include <iostream>

#include "BAPConWeaponHasLockOnTarget.h"

#include "BAPActionInline.h"
#include "../AIBot/BotMain.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"

namespace dice {
namespace hfe {
namespace ai {

// ELF 0x1F2350 (C1)
BAPConWeaponHasLockOnTarget::BAPConWeaponHasLockOnTarget(BAPVariable<WeaponInfo*>* weapon, unsigned int unused)
{
    m_weapon = weapon;
    m_target = unused;
}

// ELF 0x1F23B0 (D0 0x1F23D0): base only.
BAPConWeaponHasLockOnTarget::~BAPConWeaponHasLockOnTarget()
{
}

// ELF 0x1F2410: `getLockedTarget()->getInformation(bot->getSide())` (IAIObject +0xB8) resolves.
// [CHOSEN, not recovered] Retail fix (docs/retail-fixes.md, guided fire before the lock): the
// retail body tests only that the firearm designates an object, which it does from the start of
// the acquisition (TargetComp::setTargetObject with locked false), so bots fired unguided
// missiles; and it ignored the plan's target. The lock must be complete, and the locked object
// must be the plan's target or share its primary object (a vehicle and its seats).
bool BAPConWeaponHasLockOnTarget::evaluate(Bot* bot)
{
    WeaponInfo* const weapon = m_weapon->m_value;
    if (!weapon->hasTargetLocked())
        return false;
    IAIObject* target = weapon->getLockedTarget();
    if (!target)
        return false;
    const int side = bot->getSide();
    const unsigned int lockedHandle = target->getInformation(side);
    Information* const locked = bapinline::info(lockedHandle);
    if (!locked)
        return false;
    if (lockedHandle == m_target)
        return true;
    Information* const wanted = bapinline::info(m_target);
    if (!wanted)
        return false;
    Information* const lockedPrimary = locked->isPrimary() ? locked : bapinline::info(locked->getPrimaryObject(side));
    Information* const wantedPrimary = wanted->isPrimary() ? wanted : bapinline::info(wanted->getPrimaryObject(side));
    return lockedPrimary != 0 && lockedPrimary == wantedPrimary;
}

// ELF 0x1F24A0
BAPConditionType BAPConWeaponHasLockOnTarget::getConditionType() const
{
    return BAPCTWeaponHasLockOnTarget;
}

} // namespace ai
} // namespace hfe
} // namespace dice
