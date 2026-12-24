// [CHOSEN, not recovered] See SquadEvents.h and docs/retail-fixes.md.
#include "SquadEvents.h"

#include <list>

#include "../../Core/IBase.h"
#include "../../Core/System.h"                            // g_system->getExactTime
#include "../../Scene/Object/PlayerManager.h"
#include "../Common/ClientEventRefusal.h"
#include "../Common/GameEvent.h"
#include "../GameLogic/SquadManager/ISquadInfo.h"
#include "../GameLogic/SquadManager/SquadManager.h"
#include "../GameLogic/SquadManager/Team.h"               // CommanderManager::getProposedCommander
#include "../IGame.h"
#include "../Objects/IPlayer.h"
#include "IssueSquadOrderEvent.h"
#include "SetAcceptOrderEvent.h"

namespace dice {
namespace hfe {

extern IBase* squadManager;                      // ds:0x8ACBFA4 - Core/Globals.cpp (IBase*, no layout)

namespace squadevents {

namespace {

// The connection of GameServer::recordDemo. No player has it, but a bot may have the number.
const int kDemoConnection = 129;

ISquadManager* squads()
{
    return static_cast<ISquadManager*>(squadManager);
}

// An order that is gone is told too: the client may still have it from an earlier stay in the team.
// Neither event is announced to the player, only PostRemoteEvent is.
void sendOrder(int connectionId, int team, int squad, SquadOrder* order, int kind, int request)
{
    GameEvent* event = 0;
    if (order)
        event = new IssueSquadOrderEvent(team, squad, order, static_cast<OrderType>(kind));
    else
        event = new SetAcceptOrderEvent(team, squad, false, static_cast<OrderType>(kind),
                                        static_cast<SquadOrderType>(request));
    game->sendGameEventIfConnected(connectionId, event);
}

} // namespace

const squadrights::Sender* senderOf(int connectionId, squadrights::Sender& sender)
{
    world::IPlayer* const player = world::playerManager->getPlayerFromId(connectionId);
    if (!player)
        return 0;
    sender.id    = player->getId();
    sender.team  = player->getTeam();
    sender.squad = player->getSquadId();
    sender.leads = player->getIsSquadLeader();
    return &sender;
}

bool mayRun(int connectionId, int eventType)
{
    bool talks = false;
    switch (eventType)
    {
    case 16: case 17:                            // JoinSquadEvent, LeaveSquadEvent
    case 19:                                     // CommanderEvent
    case 22: case 23: case 24:                   // ChangeSquadName-, SetPrivateSquad-, IssueSquadOrderEvent
    case 25: case 27: case 28:                   // Invite-, SetAcceptOrder-, SetSquadLeaderEvent
    case 50:                                     // RequestEvent
        break;
    case 20: case 29: case 49:                   // RadioMessage-, Spotted-, PythonCommandEvent
    case 35: case 38:                            // VoipOnOff-, VoipPlayerMuteEvent
        talks = true;                            // the server queues each radio message, and tells the others of most of these
        break;
    default:
        return true;
    }

    // One for each connection number. The next player with the number finds it refilled.
    static squadrights::Allowance s_allowances[2][256];
    if (s_allowances[talks][static_cast<unsigned char>(connectionId)].take(g_system->getExactTime()))
        return true;

    static bool reported = false;
    reportRefusedClientEvent(reported, "squad and commander requests, radio and calls", "too many", connectionId,
                             eventType);
    return false;
}

bool isAskedToCommand(int team, int playerId)
{
    if (!squadManager)
        return false;
    Team* const owner = static_cast<SquadManager*>(squads())->getTeam(team);
    return owner && owner->m_commanderManager.getProposedCommander() == playerId;
}

void sendToTeam(int team, GameEvent* event)
{
    // sendGameEventIfConnected gives back one reference each time, connected or not.
    const std::list<world::IPlayer*>& players = world::playerManager->getPlayers();
    for (std::list<world::IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
    {
        if ((*it)->getIsAIPlayer() || (*it)->getTeam() != team)
            continue;
        event->addRef();
        game->sendGameEventIfConnected((*it)->getId(), event);
    }

    world::IPlayer* const namesake = world::playerManager->getPlayerFromId(kDemoConnection);
    if (!namesake || namesake->getIsAIPlayer())
    {
        event->addRef();
        game->sendGameEventIfConnected(kDemoConnection, event);
    }
    event->release();
}

void sendOrders(int connectionId, int team, int squad)
{
    ISquadInfo* const info = squadManager && squad != 0 ? squads()->getSquadInfo(team, squad) : 0;
    if (!info)
        return;
    sendOrder(connectionId, team, squad, info->getSquadOrders(), squadrights::kSquadOrder, 0);
    sendOrder(connectionId, team, squad, info->getCommanderOrders(), squadrights::kCommanderOrder, 0);
    for (int request = 0; request < 4; ++request)
        sendOrder(connectionId, team, squad, info->getRequest(static_cast<SquadOrderType>(request)),
                  squadrights::kRequest, request);
}

void sendTeamOrders(int connectionId, int team)
{
    for (int squad = 1; squad <= 9; ++squad)
    {
        if (world::playerManager->getNrOfPlayersInSquad(team, squad) > 0)
            sendOrders(connectionId, team, squad);
    }
}

} // namespace squadevents
} // namespace hfe
} // namespace dice
