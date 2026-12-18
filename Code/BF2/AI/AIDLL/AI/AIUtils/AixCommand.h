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

// What a squad does beyond the retail mission, by (side 1..2, engine squad 1..9).
struct SquadState
{
    OrderAction action;
    Vec3 position;
    double since;
    double orientedAt;     // last time a spawning bot took a kit for this order

    SquadState() : action(ActionNone), since(0.0), orientedAt(-1000.0) { position.x = position.y = position.z = 0.0f; }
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

// Our action ends with the retail mission it rides on (released, done, or replaced).
inline OrderAction actionOf(SquadCoordinator* squad)
{
    std::map<int, SquadState>::iterator it = squadStates().find(squadKey(squad));
    if (it == squadStates().end() || it->second.action == ActionNone)
        return ActionNone;
    if (it->second.action != ActionRepair && squad->getMissionStatus() == 0)
    {
        it->second.action = ActionNone;
        return ActionNone;
    }
    return it->second.action;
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
    if (commander)
        engine->getCommanderOrder(side, squad->getSquadId() + 1, position, 0);
    else
        engine->getSquadOrder(side, squad->getSquadId() + 1, position, 0);
    SquadState& state = squadStates()[squadKey(squad)];
    const double t = now();
    if (state.action == routed.action && t - state.since < 2.0 && distanceXZ(state.position, position) < 1.0f)
        return;    // the same order, for the next member
    state.action = routed.action;
    state.position = position;
    state.since = t;
    squadLine(squad, "receives %s (engine order %d) from the %s at %.0f %.0f", actionName(routed.action), orderId,
              commander ? (humanCommands(side) ? "human commander" : "AI commander") : "squad leader", position.x, position.z);
    if (routed.botOrder == 3)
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
    if (!orientThisBot(wanted, member->isSquadLeader(), withKit, available))
        return retailKit;
    state.orientedAt = t;
    const KitChoice choice = kitChoiceForSlot(wanted);
    squadLine(squad, "bot %d spawns with kit %d instead of %d for the order %s", bot->getBotId(), choice.slot, retailKit,
              actionName(action));
    return choice.slot;
}

// A new round: nothing carries over.
inline void reset()
{
    squadStates().clear();
}

} } } }
