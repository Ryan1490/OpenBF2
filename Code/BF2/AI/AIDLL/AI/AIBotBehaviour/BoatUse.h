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
#include "../AIPathFinding/NavMesh/QuadTree.h"
#include "../AIPathFinding/NavMesh/WalkAreas.h"
#include "../AIStrategicEntity/AIStrategicArea.h"
#include "../Main/AISettingsInterfaces.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/IAIPathfinding.h"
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

// Whether a soldier gets from one point to the other without swimming, on the infantry's mesh.
// Unknown when one of them is not on ground a soldier can walk on.
enum LandLink { LandUnknown, LandJoined, LandCut };
inline LandLink landLink(const Vec3& from, const Vec3& to)
{
    const IAIPathfinding* const pathfinding = IAIPathfinding::instance;
    unsigned int polygon[2], island[2];
    if (!pathfinding || pathfinding->getNumberOfMaps() < 1
        || !pathfinding->getPolygon(from, 0, polygon[0], island[0], 1)
        || !pathfinding->getPolygon(to, 0, polygon[1], island[1], 1))
        return LandUnknown;
    const QuadTree* const mesh[2] = {static_cast<const QuadTree*>(pathfinding->getQuadTree(0, island[0])),
                                     static_cast<const QuadTree*>(pathfinding->getQuadTree(0, island[1]))};
    if (!mesh[0] || !mesh[1])
        return LandUnknown;
    const unsigned int area[2] = {mesh[0]->getWalkArea(polygon[0]), mesh[1]->getWalkArea(polygon[1])};
    if (area[0] == walk::kNoArea || area[1] == walk::kNoArea)
        return LandUnknown;
    return island[0] == island[1] && area[0] == area[1] ? LandJoined : LandCut;
}
inline bool joinedByLand(const Vec3& from, const Vec3& to) { return landLink(from, to) == LandJoined; }

// The water on the straight line from `from` to where the bot's squad is sent, or to the bot's own
// goal without an assignment. None when the bot can walk there: Wake's lagoon lies between two
// points of one island.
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
    const LandLink link = landLink(from, goal);
    if (link == LandJoined)
        return Crossing();
    const IAITerrain* const terrain = static_cast<const IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
    Crossing crossing = measureCrossing(from.x, from.z, goal.x, goal.z, [terrain](float x, float z) {
        return terrain->getWaterLevel(x, z) - terrain->getHeight(x, z);
    });
    crossing.cut = link == LandCut;
    return crossing;
}

} // namespace water
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIBOTBEHAVIOUR_BOATUSE_H
