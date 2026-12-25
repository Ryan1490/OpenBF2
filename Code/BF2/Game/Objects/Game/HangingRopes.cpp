// [CHOSEN, not recovered] docs/bot-soldiers.md

#include "HangingRopes.h"

#include <algorithm>
#include <map>

#include "../../../Core/Ids.h"
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../GameLogic/Player.h"
#include "../GenericFireArmTemplate.h"
#include "../GrapplingHookRopeTemplate.h"
#include "../IObject.h"
#include "../IObjectTemplateComponent.h"
#include "../ObjectTemplate.h"
#include "../ThrownFireCompTemplate.h"
#include "GrapplingHookRope.h"
#include "Zipline.h"

namespace dice {
namespace hfe {
namespace world {

void hangingRopes(std::vector<HangingRope>& out)
{
    out.clear();
    for (std::map<int, GrapplingHookRope*>::const_iterator it = grapplingHookRopeMap.begin(); it != grapplingHookRopeMap.end(); ++it)
    {
        HangingRope one;
        one.id = it->first;
        if (it->second && it->second->hangs(one))
            out.push_back(one);
    }
    for (std::map<int, Zipline*>::const_iterator it = ziplineMap.begin(); it != ziplineMap.end(); ++it)
    {
        HangingRope one;
        one.id = it->first;
        one.line = true;
        if (it->second && it->second->hangs(one.low, one.high, one.riders))
            out.push_back(one);
    }
}

HangsOn hangsOn(const IPlayer* player)
{
    IObject* const vehicle = player ? const_cast<IPlayer*>(player)->getVehicle() : 0;
    const unsigned int id = vehicle && vehicle->getTemplate() ? vehicle->getTemplate()->getClassID() : 0;
    return id == CID_GrapplingHookRopeContainerTemplate ? HangsOnRope : id == CID_ZiplineContainerTemplate ? HangsOnLine : HangsOnNothing;
}

bool ropeThrowOf(const std::string& weapon, RopeThrow& how)
{
    IObjectTemplate* const arm = weapon.empty() ? 0 : objectTemplateManager->getTemplate(weapon);
    GenericFireArmTemplate* const fires =
        arm ? static_cast<GenericFireArmTemplate*>(arm->queryImplementation(CID_GenericFireArmTemplate)) : 0;
    IObjectTemplate* const round = fires ? fires->getProjectileTemplate() : 0;
    if (!round || round->getClassID() != CID_GrapplingHookRopeTemplate)
        return false;
    static_cast<const GrapplingHookRopeTemplate*>(round)->throwsAs(how);
    IObjectTemplateComponent* const fire = arm->queryComponent(IID_IWeaponFireCompTemplate);
    if (fire && fire->getClassID() == CID_ThrownFireCompTemplate)
        how.swing = std::max(static_cast<ThrownFireCompTemplate*>(fire)->getPullbackTime(),
                             static_cast<ThrownFireCompTemplate*>(fire)->getTimeToReachMaxStrengthSlow());
    return true;
}

} // namespace world
} // namespace hfe
} // namespace dice
