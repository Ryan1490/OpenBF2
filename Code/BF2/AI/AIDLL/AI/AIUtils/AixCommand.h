#pragma once
// [CHOSEN, not recovered] AIX build: the Advanced commander (aiSettings.setCommanderSystem).
// Legacy, the default: nothing here changes retail. Advanced: the defend loop is held, the orders
// retail drops (destroy, mines, attack a flag, commander repair) reach bot squads, and a bot that
// spawns may take the kit its squad's order needs. Decisions: AixCommandMath.h; log: Commander.log.
#include <map>
#include <vector>

#include "AixCommandLog.h"
#include "AixCommandMath.h"
#include "AixMinesOrder.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/BFInformationEnvironment.h"
#include "../Main/InformationManager.h"
#include "../Main/CommonSingletonServer.h"
#include "../../../AIInterface/BFKnowledge/BFCommander.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../AIInterface/BFKnowledge/InformationType.h"
#include "../../../../Core/Ids.h"
#include "../../../../Core/SettingsRepostitory.h"
#include "../../../../Game/Objects/IObject.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/BotSquad.h"
#include "../../../AIInterface/BFKnowledge/BFSquad.h"
#include "../../../AIInterface/BFKnowledge/KitTemplate.h"
#include "../../../AIInterface/BFKnowledge/KitTemplateManager.h"

namespace dice { namespace hfe { namespace ai { namespace aixcmd {

// aiSettings.setCommanderSystem Legacy|Advanced. Legacy (false) by default: a mod without the line
// keeps the retail commander.
inline bool& commanderAdvanced()
{
    static bool advanced = false;
    return advanced;
}

// The command sets both: this module's flag, and the setting the local client's commander map reads
// (AixMapPick.h) - a client only puts a picked object in an order when its own server runs Advanced.
inline void setCommanderAdvanced(bool advanced)
{
    commanderAdvanced() = advanced;
    settings->boolSet(std::string("AIXCommanderAdvanced"), advanced);
}

// What a squad does beyond the retail mission, by (side 1..2, engine squad 1..9).
struct SquadState
{
    OrderAction action;
    Vec3 position;
    double since;
    double orientedAt;     // last time a spawning bot took a kit for this order
    // An order on an object (the commander picked it on the map, or the AI commander chose it):
    // the side's information about it, what the squad does with it, and the goal that follows it.
    unsigned int targetInfo;
    OrderAction targetAction;
    Vec3 goal;
    double followedAt;

    SquadState() : action(ActionNone), since(0.0), orientedAt(-1000.0), targetInfo(0), targetAction(ActionNone),
                   followedAt(0.0)
    {
        position.x = position.y = position.z = 0.0f;
        goal.x = goal.y = goal.z = 0.0f;
    }
};

inline std::map<int, SquadState>& squadStates()
{
    static std::map<int, SquadState> states;
    return states;
}

inline int squadKey(SquadCoordinator* squad) { return (squad->getSide() + 1) * 16 + squad->getSquadId() + 1; }

inline const char* actionName(OrderAction action)
{
    switch (action)
    {
    case ActionAttack: return "attack";
    case ActionDefend: return "defend";
    case ActionMove: return "move";
    case ActionRepair: return "repair";
    case ActionDestroy: return "destroy";
    case ActionMines: return "mines";
    default: return "none";
    }
}

// Our action ends with the retail mission it rides on (released, done, or replaced). An order on an
// object counts too: destroying it wants anti-tank, repairing it an engineer (spawnKit).
inline OrderAction actionOf(SquadCoordinator* squad)
{
    std::map<int, SquadState>::iterator it = squadStates().find(squadKey(squad));
    if (it == squadStates().end())
        return ActionNone;
    if (it->second.targetInfo && (it->second.targetAction == ActionDestroy || it->second.targetAction == ActionRepair))
        return it->second.targetAction;
    if (it->second.action == ActionNone)
        return ActionNone;
    if (it->second.action != ActionRepair && squad->getMissionStatus() == 0)
    {
        it->second.action = ActionNone;
        return ActionNone;
    }
    return it->second.action;
}

// The side's information about an order's object, or 0 (no object, or no AI object behind it). The
// commander saw it on the map, so the side knows it from now on.
inline unsigned int targetInformation(world::IObject* object, int side)
{
    if (!object)
        return 0;
    // The engine's own idiom (AIObjectPrimaryReal): the AI object is the world object's AI component.
    IAIObject* const aiObject = static_cast<IAIObject*>(object->getAIComponent());
    if (!aiObject)
        return 0;
    unsigned int handle = aiObject->getInformation(side);
    if (!handle)
        handle = aiObject->forceGetInformation(side, true);
    return informationManager->getInformation(handle) ? handle : 0;
}

// A squad's order arrived (retail path or ours) with `object` (0: none). Advanced: an order on an object
// records it and sends the squad to the object; any other order from the commander or a human
// leader drops the last one. A bot leader echoing the order to its squad changes nothing.
// Returns true when the order has an object.
inline bool noteOrderTarget(SquadCoordinator* squad, int side, OrderAction action, world::IObject* object,
                            bool commander, Vec3& position)
{
    if (!commanderAdvanced() || !squad)
        return false;
    SquadMember* const leader = squad->getSquadLeader();
    if (!commander && leader && leader->isBot())
        return false;
    SquadState& state = squadStates()[squadKey(squad)];
    const unsigned int previous = state.targetInfo;
    const OrderAction previousAction = state.targetAction;
    state.targetInfo = targetInformation(object, side);
    if (!state.targetInfo)
        return false;
    Information* const known = informationManager->getInformation(state.targetInfo);
    // An attack on a vehicle or an object is an order to destroy it.
    state.targetAction = action == ActionAttack ? ActionDestroy : action;
    position = known->getPosition();
    // The same order reaches every member: the first one logs it.
    if (previous != state.targetInfo || previousAction != state.targetAction)
    {
        state.goal = position;
        state.followedAt = now();
        squadLine(squad, "order on an object (%s) at %.0f %.0f", actionName(state.targetAction), position.x, position.z);
    }
    return true;
}

// Every 2 s, for a squad with an order on an object: the order ends when the object is gone (destroyed,
// or the side lost it) or, for a repair, back to full health; otherwise the goal follows the object.
inline void followTarget(SquadCoordinator* squad)
{
    if (!commanderAdvanced())
        return;
    std::map<int, SquadState>::iterator it = squadStates().find(squadKey(squad));
    if (it == squadStates().end() || !it->second.targetInfo)
        return;
    SquadState& state = it->second;
    const double t = now();
    if (t - state.followedAt < 2.0)
        return;
    state.followedAt = t;
    if (squad->getMissionStatus() == 0 && state.targetAction != ActionRepair)
    {
        squadLine(squad, "order on an object: the mission ended, the object is dropped");
        state.targetInfo = 0;
        return;
    }
    Information* const known = informationManager->getInformation(state.targetInfo);
    IPIPhysical* const physical = known ? known->getPhysical() : 0;
    if (!known || (physical && physical->getHealth() <= 0.0f))
    {
        // A destroyed object's information goes with it: "gone" is mostly a destruction.
        squadLine(squad, "order on an object: the object is %s, the order ends",
                  known ? "destroyed" : "gone (destroyed or forgotten)");
        state.targetInfo = 0;
        squad->unAssignSquad();
        return;
    }
    if (state.targetAction == ActionRepair && physical && isRepaired(physical->getHealth(), physical->getMaxHealth()))
    {
        squadLine(squad, "order on an object: repaired, the order ends");
        state.targetInfo = 0;
        squad->unAssignSquad();
        return;
    }
    const Vec3 position = known->getPosition();
    if (squad->getMissionStatus() != 2 || !followMoves(state.goal.x, state.goal.z, position.x, position.z))
        return;
    Vec3 goal = position;
    SquadMember* const leader = squad->getSquadLeader();
    if (!leader || !squad->getRandomValidPosition(leader, goal, 30.0f))
        return;
    state.goal = position;
    squad->aixMoveGoal(goal);
}

// Whether an accepted mission keeps its own goal instead of the closest area's centre (acceptMission).
inline bool keepsOwnGoal(SquadCoordinator* squad)
{
    if (!commanderAdvanced())
        return false;
    std::map<int, SquadState>::iterator it = squadStates().find(squadKey(squad));
    return it != squadStates().end() && it->second.targetInfo != 0;
}

// BBFire: the object the bot's squad was ordered to destroy, compared through its AI object.
inline bool isOrderedTarget(Bot* bot, Information* target)
{
    if (!commanderAdvanced() || !bot || !target || !bot->getSquadMember() || !bot->getSquadMember()->getSquad())
        return false;
    std::map<int, SquadState>::iterator it = squadStates().find(squadKey(bot->getSquadMember()->getSquad()));
    if (it == squadStates().end() || !it->second.targetInfo || it->second.targetAction != ActionDestroy)
        return false;
    Information* const known = informationManager->getInformation(it->second.targetInfo);
    return known && known->getAIObject() && known->getAIObject() == target->getAIObject();
}

// BBBridgeRepair: an engineer of a squad ordered to repair an object, within 100 m of it, repairs it.
inline bool repairTargetFor(Bot* bot, const Vec3& botPosition, unsigned int& handle, Vec3& stand, Vec3& end)
{
    if (!commanderAdvanced() || !bot || !bot->getSquadMember() || !bot->getSquadMember()->getSquad())
        return false;
    std::map<int, SquadState>::iterator it = squadStates().find(squadKey(bot->getSquadMember()->getSquad()));
    if (it == squadStates().end() || !it->second.targetInfo || it->second.targetAction != ActionRepair)
        return false;
    Information* const known = informationManager->getInformation(it->second.targetInfo);
    IPIPhysical* const physical = known ? known->getPhysical() : 0;
    if (!physical || physical->getHealth() <= 0.0f || isRepaired(physical->getHealth(), physical->getMaxHealth()))
        return false;
    const Vec3 target = known->getPosition();
    if (distanceXZ(target, botPosition) > 100.0f)
        return false;
    const RepairSpot spot = repairSpot(target.x, target.z, botPosition.x, botPosition.z, physical->getRadius());
    handle = it->second.targetInfo;
    stand.x = spot.standX;
    stand.y = target.y;
    stand.z = spot.standZ;
    end.x = spot.endX;
    end.y = target.y;
    end.z = spot.endZ;
    return true;
}

// An engine order retail drops reached the AI (AIEventListener, ECAI 8 commander / 9 squad leader),
// once per member of the squad: the first member's call does the work.
inline void receiveLostOrder(int playerId, int orderId, bool commander)
{
    if (!commanderAdvanced() || !SquadManager::m_instance)
        return;
    RoutedOrder routed;
    if (!routeLostOrder(orderId, commander, routed))
        return;
    SquadCoordinator* squad = 0;
    const int side = SquadManager::m_instance->getSquadFromPlayer(playerId, squad);
    if (!squad)
        return;
    Vec3 position;
    position.x = position.y = position.z = 0.0f;
    IBFSquad* const engine = static_cast<IBFSquad*>(CommonSingletonServer::m_iBFSquad);
    if (!engine)
        return;
    world::IObject* const object = commander ? engine->getCommanderOrder(side, squad->getSquadId() + 1, position, 0)
                                             : engine->getSquadOrder(side, squad->getSquadId() + 1, position, 0);
    SquadState& state = squadStates()[squadKey(squad)];
    const double t = now();
    if (state.action == routed.action && t - state.since < 2.0 && distanceXZ(state.position, position) < 1.0f)
        return;    // the same order, for the next member
    state.action = routed.action;
    state.position = position;
    state.since = t;
    squadLine(squad, "receives %s (engine order %d) from the %s at %.0f %.0f", actionName(routed.action), orderId,
              commander ? (humanCommands(side) ? "human commander" : "AI commander") : "squad leader", position.x, position.z);
    // An order on an object: the squad goes to it (a repair too: to the object, then BBBridgeRepair).
    if (noteOrderTarget(squad, side, routed.action, object, commander, position) && routed.botOrder == 3)
    {
        squad->requestMission(static_cast<BotSquad::OrderType>(2), position, 0, commander);
        squad->requestRepair(position);
    }
    else if (routed.botOrder == 3)
        squad->requestRepair(position);
    else
        squad->requestMission(static_cast<BotSquad::OrderType>(routed.botOrder), position, 0, commander);
    if (routed.action == ActionMines && !aixmines::onMinesOrder(squad, position))
        squadLine(squad, "mines: no mine AI yet, the squad holds the point");
}

// A bot spawns with `retailKit`. Advanced: one non-leader bot of a squad whose order wants a kit
// that no member has takes it. Returns the kit to spawn with.
inline int spawnKit(Bot* bot, int side, int retailKit)
{
    if (!commanderAdvanced() || !bot || !SquadManager::m_instance)
        return retailKit;
    SquadMember* const member = bot->getSquadMember();
    SquadCoordinator* const squad = SquadManager::m_instance->getSquadFromPlayer(bot->getPlayerId(), side);
    if (!member || !squad)
        return retailKit;
    const OrderAction action = actionOf(squad);
    // A vehicle or a commander asset to destroy: anti-tank hurts both (commander assets: later).
    const int wanted = kitForAction(action, true);
    if (wanted == KitNone || wanted == retailKit)
        return retailKit;
    const std::vector<IKitTemplate*>& templates =
        static_cast<IKitTemplateManager*>(CommonSingletonServer::m_iKitTemplateManager)->getAllTemplates();
    const bool available = static_cast<unsigned int>(wanted) < templates.size() && templates[wanted];
    SquadState& state = squadStates()[squadKey(squad)];
    const double t = now();
    const int withKit = squad->hasMemberWithKit(static_cast<KitType>(wanted)) || t - state.orientedAt < 20.0 ? 1 : 0;
    if (!orientThisBot(wanted, retailKit, member->isSquadLeader(), withKit, available,
                       squad->hasMemberWithKit(static_cast<KitType>(KitMedic))))
        return retailKit;
    state.orientedAt = t;
    const KitChoice choice = kitChoiceForSlot(wanted);
    squadLine(squad, "bot %d spawns with kit %d instead of %d for the order %s", bot->getBotId(), choice.slot, retailKit,
              actionName(action));
    return choice.slot;
}

// The AI commander, Advanced, every 20 s per side: one squad near a known enemy vehicle (within 250 m)
// is ordered to destroy it - an attack order on the vehicle, through the engine like the commander's
// own orders; one squad with an engineer near a friendly vehicle or object under half health (within
// 200 m) is sent to repair it. A squad that already has an order on an object is left alone.
inline void commanderTargets(std::vector<SquadCoordinator*>* squadsBySide)
{
    static double next[2] = {0.0, 0.0};
    if (!commanderAdvanced() || !IAIMain::m_instance)
        return;
    const double t = now();
    for (int side = 1; side <= 2; ++side)
    {
        if (t < next[side - 1] || humanCommands(side))
            continue;
        next[side - 1] = t + 20.0;
        std::vector<unsigned int> handles;
        static_cast<IAIInformationEnvironment*>(AISingletonServer::m_iaiInformationEnvironment)
            ->getAllInformation(handles, side, true, 0, 0);
        std::vector<SquadCoordinator*>& squads = squadsBySide[side - 1];
        bool destroyGiven = false;
        bool repairGiven = false;
        for (unsigned int s = 0; s < squads.size() && !(destroyGiven && repairGiven); ++s)
        {
            SquadCoordinator* const squad = squads[s];
            if (!squad || squad->getNumberOfSquadMembers() < 2 || keepsOwnGoal(squad))
                continue;
            Vec3 at;
            squad->getSquadPosition(at);
            const bool engineer = squad->hasMemberWithKit(static_cast<KitType>(KitEngineer));
            Information* bestEnemy = 0;
            Information* bestFriend = 0;
            unsigned int bestFriendHandle = 0;
            float enemyDistance = 250.0f;
            float friendDistance = 200.0f;
            for (unsigned int h = 0; h < handles.size(); ++h)
            {
                Information* const info = informationManager->getInformation(handles[h]);
                if (!info || !info->getUnit() || info->isOfType(ITSoldier) || !info->getAIObject())
                    continue;
                IPIPhysical* const physical = info->getPhysical();
                if (!physical || physical->getHealth() <= 0.0f)
                    continue;
                const float distance = distanceXZ(info->getPosition(), at);
                if (!destroyGiven && info->getSide() != side && info->getSide() != 0 && info->isOfType(ITGround)
                    && distance < enemyDistance)
                {
                    enemyDistance = distance;
                    bestEnemy = info;
                }
                else if (!repairGiven && engineer && info->getSide() == side
                         && needsRepair(physical->getHealth(), physical->getMaxHealth()) && distance < friendDistance)
                {
                    friendDistance = distance;
                    bestFriend = info;
                    bestFriendHandle = handles[h];
                }
            }
            if (bestEnemy)
            {
                destroyGiven = true;
                squadLine(squad, "AI commander: destroy %s %.0f m away", bestEnemy->getAIObject()->getName().c_str(),
                          enemyDistance);
                static_cast<IBFCommander*>(CommonSingletonServer::m_iBFCommander)
                    ->giveAttackOrder(bestEnemy->getPosition(), squad->getSquadId() + 1, side, bestEnemy->getAIObject());
            }
            else if (bestFriend)
            {
                repairGiven = true;
                squadLine(squad, "AI commander: repair %s %.0f m away, health %.0f %%",
                          bestFriend->getAIObject()->getName().c_str(), friendDistance,
                          100.0f * healthFraction(bestFriend->getPhysical()->getHealth(),
                                                  bestFriend->getPhysical()->getMaxHealth()));
                Vec3 position = bestFriend->getPosition();
                SquadState& state = squadStates()[squadKey(squad)];
                state.targetInfo = bestFriendHandle;
                state.targetAction = ActionRepair;
                state.goal = position;
                state.followedAt = t;
                squad->requestMission(static_cast<BotSquad::OrderType>(2), position, 0, true);
                squad->requestRepair(position);
            }
        }
    }
}

// A new round: nothing carries over.
inline void reset()
{
    squadStates().clear();
}

} } } }
