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
#include "AixCommandFeatures.h"
#include "AixSquadOrders.h"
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
#include "../AIStrategicEntity/AIStrategicObjectManager.h"
#include "../../../../Game/Objects/GameLogicComp/ArmorGLCompTemplate.h"
#include "../../../../Game/Objects/IObjectTemplate.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/BotSquad.h"
#include "../../../AIInterface/BFKnowledge/BFSquad.h"
#include "../../../AIInterface/BFKnowledge/KitTemplate.h"
#include "../../../AIInterface/BFKnowledge/KitTemplateManager.h"

namespace dice { namespace hfe { namespace ai { namespace aixcmd {

// Orders on an object: the commander's map pick, or the AI commander's choice.
inline bool targetsOn()
{
    return featureOn(FeatureMapTargets) || featureOn(FeatureAITargets);
}

// The setting the local client's commander map reads (AixMapPick.h): a client only puts a picked
// object in an order when its own server runs Advanced with MapTargets on.
inline void publishMapTargets()
{
    settings->boolSet(std::string("AIXCommanderAdvanced"), featureOn(FeatureMapTargets));
}

inline void setCommanderAdvanced(bool advanced)
{
    commanderAdvanced() = advanced;
    publishMapTargets();
}

// The command's work: an unknown name or value is logged and changes nothing (never an Error).
inline void setFeature(const std::string& name, const std::string& value)
{
    const int feature = featureFromName(name);
    const int on = switchValue(value);
    if (feature < 0 || on < 0)
    {
        logLine("commanderFeature %s %s: unknown function or value, nothing changes", name.c_str(), value.c_str());
        return;
    }
    featureSwitches()[feature] = on == 1;
    logLine("commanderFeature %s %s%s", featureName(feature), on ? "on" : "off",
            feature >= FeatureTransport ? " (not used yet)" : "");
    publishMapTargets();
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
    // Attribution, for the log only: hits on the object by this squad and by others, the last
    // shooter's squad (0: none known) and when; health gained with and without one of the squad's
    // engineers at work on it (the auto-regeneration and repair stations heal too).
    int hitsBySquad;
    int hitsByOthers;
    int lastHitKey;
    double lastHitAt;
    float lastHealth;
    float gainWithEngineer;
    float gainWithout;

    SquadState() : action(ActionNone), since(0.0), orientedAt(-1000.0), targetInfo(0), targetAction(ActionNone),
                   followedAt(0.0)
    {
        resetAttribution();
        position.x = position.y = position.z = 0.0f;
        goal.x = goal.y = goal.z = 0.0f;
    }

    void resetAttribution()
    {
        hitsBySquad = hitsByOthers = lastHitKey = 0;
        lastHitAt = -1.0;
        lastHealth = -1.0f;
        gainWithEngineer = gainWithout = 0.0f;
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

// A destroyed bridge segment the strategic manager knows (its retail repair plan takes it).
inline bool isDestroyedBridge(Information* info, int side)
{
    AIStrategicObjectManager* const manager = AIStrategicObjectManager::getInstance();
    if (!manager || !info || !info->getAIObject())
        return false;
    Vec3 position = {0.0f, 0.0f, 0.0f};
    float distance = 0.0f;
    return manager->getClosestDestroyedBridgeSegment(info->getPosition(), true, side, position, distance)
           == info->getAIObject();
}

// A wreck an engineer can bring back: ObjectTemplate.armor.canBeRepairedWhenWreck 1, or a destroyed
// bridge segment.
inline bool wreckRepairable(Information* info, int side)
{
    if (!info || !info->getAIObject())
        return false;
    if (isDestroyedBridge(info, side))
        return true;
    world::IObject* const object = info->getAIObject()->getObject();
    const world::IObjectTemplate* const objectTemplate = object ? object->getTemplate() : 0;
    world::ArmorGLCompTemplate* const armor = objectTemplate
        ? static_cast<world::ArmorGLCompTemplate*>(objectTemplate->getComponentFromClassID(world::CID_ArmorGLCompTemplate))
        : 0;
    return armor && armor->getCanBeRepairedWhenWreck();
}

// A destroy or repair order without an object: the side's information about the nearest object it
// can take within kSnapDistance of the point (snapCandidate), soldiers and seats excepted; 0: none.
inline unsigned int nearestOrderObject(int side, OrderAction action, const Vec3& point)
{
    if (!featureOn(FeatureObjectTargets) || (action != ActionDestroy && action != ActionRepair))
        return 0;
    std::vector<unsigned int> handles;
    static_cast<IAIInformationEnvironment*>(AISingletonServer::m_iaiInformationEnvironment)
        ->getAllInformation(handles, side, true, 0, 0);
    unsigned int best = 0;
    float bestDistance = 1.0e9f;
    for (unsigned int i = 0; i < handles.size(); ++i)
    {
        Information* const info = informationManager->getInformation(handles[i]);
        if (!info || !info->isPrimary() || info->isOfType(ITSoldier) || !info->getAIObject())
            continue;
        IPIPhysical* const physical = info->getPhysical();
        if (!physical)
            continue;
        const float fraction = healthFraction(physical->getHealth(), physical->getMaxHealth());
        const float distance = snapCandidate(action == ActionDestroy, side, info->getSide(), fraction,
                                             distanceXZ(info->getPosition(), point),
                                             fraction <= 0.0f && action == ActionRepair && wreckRepairable(info, side));
        if (distance >= 0.0f && distance < bestDistance)
        {
            bestDistance = distance;
            best = handles[i];
        }
    }
    return best;
}

// A squad's order arrived (retail path or ours) with `object` (0: none). Advanced: an order on an object
// records it and sends the squad to the object; any other order from the commander or a human
// leader drops the last one. A bot leader echoing the order to its squad changes nothing.
// Returns true when the order has an object.
inline bool noteOrderTarget(SquadCoordinator* squad, int side, OrderAction action, world::IObject* object,
                            bool commander, Vec3& position)
{
    if (!targetsOn() || !squad)
        return false;
    SquadMember* const leader = squad->getSquadLeader();
    if (!commander && leader && leader->isBot())
        return false;
    SquadState& state = squadStates()[squadKey(squad)];
    const unsigned int previous = state.targetInfo;
    const OrderAction previousAction = state.targetAction;
    state.targetInfo = targetInformation(object, side);
    if (!state.targetInfo && object && previous == 0)
    {
        // A world object without an AI component (no ObjectTemplate.aiTemplate): the bots cannot see it.
        const std::string name = object->getTemplate() ? object->getTemplate()->getName() : std::string("?");
        squadLine(squad, "order on %s: the object has no aiTemplate, the AI cannot take it (add one in the mod)",
                  name.c_str());
    }
    if (!state.targetInfo && !object)
        state.targetInfo = nearestOrderObject(side, action, position);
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
        state.resetAttribution();
        squadLine(squad, "order on an object (%s) at %.0f %.0f", actionName(state.targetAction), position.x, position.z);
    }
    return true;
}

// A hit reached the AI (AICollisionHandler::handleProjectileDamage: weapons with an AI template only).
// Counted for every order on that object: by the ordered squad or by others. The shooter is the
// player's current vehicle or soldier; a vehicle gives its own player id, which may be the driver.
inline void noteDamage(IAIObject* shooter, IAIObject* victim)
{
    if (!targetsOn() || !shooter || !victim || !SquadManager::m_instance || squadStates().empty())
        return;
    int shooterKey = 0;
    const int playerId = shooter->getPlayerId();
    if (playerId >= 0)
    {
        SquadCoordinator* squad = 0;
        SquadManager::m_instance->getSquadFromPlayer(playerId, squad);
        if (squad)
            shooterKey = squadKey(squad);
    }
    for (std::map<int, SquadState>::iterator it = squadStates().begin(); it != squadStates().end(); ++it)
    {
        SquadState& state = it->second;
        if (!state.targetInfo)
            continue;
        Information* const known = informationManager->getInformation(state.targetInfo);
        if (!known || known->getAIObject() != victim)
            continue;
        if (shooterKey && shooterKey == it->first)
            ++state.hitsBySquad;
        else
            ++state.hitsByOthers;
        state.lastHitKey = shooterKey;
        state.lastHitAt = now();
    }
}

// Whether one of the squad's bots is at work on the object (BBPBridgeRepair's target, cleared when
// the plan ends).
inline bool engineerAtWork(SquadCoordinator* squad, unsigned int handle)
{
    for (int i = 0; i < squad->getNumberOfSquadMembers(); ++i)
    {
        SquadMember* const member = squad->getSquadMember(i);
        if (member && member->isBot() && member->getBot() && member->getBot()->getBridgeRepairTarget() == handle)
            return true;
    }
    return false;
}

// Every 2 s, for a squad with an order on an object: the order ends when the object is gone (destroyed,
// or the side lost it) or, for a repair, back to full health; otherwise the goal follows the object.
inline void followTarget(SquadCoordinator* squad)
{
    if (!targetsOn())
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
    if (!known || (physical && physical->getHealth() <= 0.0f
                   && !(state.targetAction == ActionRepair && wreckRepairable(known, squad->getSide() + 1))))
    {
        // A destroyed object's information goes with it: who hit it last tells a destruction by the
        // squad from one by others, and no hit for a long time from an object only forgotten.
        const char* const by = state.lastHitAt < 0.0 ? "no hit seen"
                              : state.lastHitKey == squadKey(squad) ? "last hit by this squad"
                              : state.lastHitKey ? "last hit by another squad"
                                                 : "last hit by a player outside the AI squads";
        squadLine(squad, "order on an object: the object is %s, the order ends; %s %.0f s before, hits: squad %d, others %d",
                  known ? "destroyed" : "gone", by, state.lastHitAt < 0.0 ? 0.0 : t - state.lastHitAt,
                  state.hitsBySquad, state.hitsByOthers);
        state.targetInfo = 0;
        squad->unAssignSquad();
        return;
    }
    if (state.targetAction == ActionRepair && physical)
    {
        const float health = healthFraction(physical->getHealth(), physical->getMaxHealth());
        if (state.lastHealth >= 0.0f && health > state.lastHealth)
        {
            if (engineerAtWork(squad, state.targetInfo))
                state.gainWithEngineer += health - state.lastHealth;
            else
                state.gainWithout += health - state.lastHealth;
        }
        state.lastHealth = health;
    }
    if (state.targetAction == ActionRepair && physical && isRepaired(physical->getHealth(), physical->getMaxHealth()))
    {
        squadLine(squad, "order on an object: repaired, the order ends; +%.0f %% with an engineer at work, +%.0f %% without",
                  100.0f * state.gainWithEngineer, 100.0f * state.gainWithout);
        state.targetInfo = 0;
        squad->unAssignSquad();
        return;
    }
    // An enemy is followed only while the side has contact: no tracking through walls.
    if (known->getSide() != squad->getSide() + 1 && known->getSide() != 0 && !known->hasContact())
        return;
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
    if (aixsquad::ownsGoal(squad))
        return true;   // a squad order's waypoint (AixSquadOrders.h)
    if (!targetsOn())
        return false;
    std::map<int, SquadState>::iterator it = squadStates().find(squadKey(squad));
    return it != squadStates().end() && it->second.targetInfo != 0;
}

// BBFire: the object the bot's squad was ordered to destroy, compared through its AI object.
inline bool isOrderedTarget(Bot* bot, Information* target)
{
    if (!targetsOn() || !bot || !target || !bot->getSquadMember() || !bot->getSquadMember()->getSquad())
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
    if (!targetsOn() || !bot || !bot->getSquadMember() || !bot->getSquadMember()->getSquad())
        return false;
    std::map<int, SquadState>::iterator it = squadStates().find(squadKey(bot->getSquadMember()->getSquad()));
    if (it == squadStates().end() || !it->second.targetInfo || it->second.targetAction != ActionRepair)
        return false;
    Information* const known = informationManager->getInformation(it->second.targetInfo);
    IPIPhysical* const physical = known ? known->getPhysical() : 0;
    if (!physical || isRepaired(physical->getHealth(), physical->getMaxHealth()))
        return false;
    if (physical->getHealth() <= 0.0f && !wreckRepairable(known, bot->getSide()))
        return false;
    if (isDestroyedBridge(known, bot->getSide()))
        return false;   // the retail bridge plan repairs it (the order's requestRepair sends the engineers)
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
    if (!featureOn(FeatureLostOrders) || !SquadManager::m_instance)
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
    // A repair, on an object or not: the squad goes to the point (a move mission), and its engineers
    // repair there (requestRepair: bridges, the ordered object). Retail only set the request, and the
    // squad stayed on its mission.
    const bool targeted = noteOrderTarget(squad, side, routed.action, object, commander, position);
    if (routed.botOrder == 3)
    {
        if (!targeted)
            squadLine(squad, "repair order without an object at %.0f %.0f: the squad goes there", position.x, position.z);
        squad->requestMission(static_cast<BotSquad::OrderType>(2), position, 0, commander);
        squad->requestRepair(position);
    }
    else
        squad->requestMission(static_cast<BotSquad::OrderType>(routed.botOrder), position, 0, commander);
    if (routed.action == ActionMines && !aixmines::onMinesOrder(squad, position))
        squadLine(squad, "mines: no mine AI yet, the squad holds the point");
}

// A bot spawns with `retailKit`. Advanced: one non-leader bot of a squad whose order wants a kit
// that no member has takes it. Returns the kit to spawn with.
inline int spawnKit(Bot* bot, int side, int retailKit)
{
    if (!featureOn(FeatureOrderKits) || !bot || !SquadManager::m_instance)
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
    if (!featureOn(FeatureAITargets) || !IAIMain::m_instance)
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
                if (!physical)
                    continue;
                const bool wreck = physical->getHealth() <= 0.0f;
                if (wreck && (repairGiven || !engineer || (info->getSide() != side && info->getSide() != 0)
                              || !wreckRepairable(info, side)))
                    continue;
                const float distance = distanceXZ(info->getPosition(), at);
                if (!destroyGiven && !wreck && info->getSide() != side && info->getSide() != 0 && info->isOfType(ITGround)
                    && distance < enemyDistance)
                {
                    enemyDistance = distance;
                    bestEnemy = info;
                }
                else if (!repairGiven && engineer && (info->getSide() == side || wreck)
                         && (wreck || needsRepair(physical->getHealth(), physical->getMaxHealth())) && distance < friendDistance)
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
                state.resetAttribution();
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
