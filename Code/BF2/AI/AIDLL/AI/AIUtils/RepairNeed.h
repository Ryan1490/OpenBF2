// [CHOSEN, not recovered] Ryan1490/OpenBF2#4. The health an engineer looks at before he takes out his wrench.

#ifndef AI_AIDLL_AI_AIUTILS_REPAIRNEED_H
#define AI_AIDLL_AI_AIUTILS_REPAIRNEED_H

#include "FunctionalMobility.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/Information.h"
#include "../Main/InformationManager.h"

namespace dice {
namespace hfe {
namespace ai {

/// The health of a unit, or less: a broken part or a worn system counts also when the vehicle has all its
/// health. The engine knows the vehicle by its primary object, also for a unit that is one of its seats.
/// @param info a unit with a physical plug-in.
/// @param side the side of the bot that looks at it.
inline float healthToRepair(Information* info, int side)
{
    const float health = info->getPhysical()->getHealth();
    Information* vehicle = info;
    if (!info->isPrimary())
        if (Information* const primary = informationManager->getInformation(info->getPrimaryObject(side)))
            vehicle = primary;
    if (!vehicle->getAIObject())
        return health;
    const float condition = functional_mobility::condition(static_cast<int>(vehicle->getObjectId()));
    return condition < health ? condition : health;
}

} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIUTILS_REPAIRNEED_H
