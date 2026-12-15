// [CHOSEN, not recovered] docs/retail-fixes.md: Bots use boats to cross water.

#ifndef AI_AIDLL_AI_AIBOTBEHAVIOUR_BOATUSE_H
#define AI_AIDLL_AI_AIBOTBEHAVIOUR_BOATUSE_H

#include "WaterRules.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/SquadCoordinator.h"
#include "../AIBot/SquadMember.h"
#include "../AIBot/WaypointList.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../AIKnowledge/Information.h"
#include "../AIStrategicEntity/AIStrategicArea.h"
#include "../Main/AISettingsInterfaces.h"
#include "../Main/CommonSingletonServer.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"
#include "../../../../Math/Vec3.h"

#include <map>

namespace dice {
namespace hfe {
namespace ai {
namespace water {

// What each bot did with boats, shared by the change behaviours on foot and aboard.
inline BoatMemory& boatMemory(unsigned int botId)
{
    static std::map<unsigned int, BoatMemory> memory;
    return memory[botId];
}

// A vehicle for which deep water is cheaper than ground (aiSettings.setVehicleMaterialCost), or one
// of type ITNaval.
inline bool isBoat(Information* vehicle)
{
    if (vehicle->isOfType(ITNaval))
        return true;
    if (vehicle->isOfType(ITAir) || vehicle->isOfType(ITSoldier) || !vehicle->getMobile() || !vehicle->getUnit())
        return false;
    const IAISettings* const settings = static_cast<const IAISettings*>(CommonSingletonServer::m_iaiSettings);
    const int type = vehicle->getUnit()->getEquipmentType();
    const float ground = settings->getVehicleMaterialCost(type, static_cast<unsigned char>(1));
    const float deep   = settings->getVehicleMaterialCost(type, static_cast<unsigned char>(4));
    return deep >= 0.0f && deep < ground;
}

// The water on the straight line from `from` to where the bot's squad is sent, or to the bot's own
// goal without an assignment.
inline Crossing crossingAhead(Bot* bot, const Vec3& from)
{
    Vec3 goal = {0.0f, 0.0f, 0.0f};
    SquadMember* const member = bot->getSquadMember();
    SquadCoordinator* const squad = member ? member->getSquad() : 0;
    AIStrategicArea* const area = squad ? squad->getSquadStrategicAreaAssignment() : 0;
    if (area)
        goal = area->getOrderPos(0, bot->getSide());
    else if (!bot->getWaypoints() || !bot->getWaypoints()->getGoalPoint(goal))
        return Crossing();
    const IAITerrain* const terrain = static_cast<const IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
    return measureCrossing(from.x, from.z, goal.x, goal.z, [terrain](float x, float z) {
        return terrain->getWaterLevel(x, z) - terrain->getHeight(x, z);
    });
}

} // namespace water
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIBOTBEHAVIOUR_BOATUSE_H
