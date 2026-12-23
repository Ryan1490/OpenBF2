#include "SetSquadLeaderEvent.h"

#include "../../Core/IBase.h"
#include "../../Scene/Object/PlayerManager.h"    // whether a bot leads
#include "../GameLogic/SquadManager/ISquadManager.h" // typed SquadManager dispatch
#include "../Objects/IPlayer.h"
#include "SquadEvents.h"                         // who the sender is, and what he may do

namespace dice {
namespace hfe {

extern IBase* squadManager;                      // ds:0x8ACBFA4 - Core/Globals.cpp (IBase*, no layout)

namespace {
// .rodata dword GESetSquadLeader (0x888A684) = 28.
const int GESetSquadLeader = 28;

// [INFERRED] The squad setter's final flag suppresses broadcast. Client execution
// suppresses an echo; server execution broadcasts the authoritative change.
} // namespace

int SetSquadLeaderEvent::getType() const
{
    return GESetSquadLeader;
}

// executeClient - 0x807B5E0, 77 B. Apply the server's decision locally, suppressing the echo.
// Argument order taken from the raw pushes at 0x807B60D..0x807B628 - see the header's warning.
void SetSquadLeaderEvent::executeClient()
{
    if (squadManager)
        static_cast<ISquadManager*>(squadManager)->setSquadLeader(
            m_team, m_squadId, m_playerId, true);                                      // +0x38
}

// Requests leadership for the sending connection, ignoring the packet's player ID.
// Allows a member of the squad while it has no leader, a bot leads it, or he leads it himself.
// Returns true even when the request is ignored or the squad manager is absent.
bool SetSquadLeaderEvent::executeServer(int connectionId)
{
    if (!squadManager)
        return true;

    const int leader = static_cast<ISquadManager*>(squadManager)->getSquadLeader(
        m_team, m_squadId);                                                        // +0x3C

    // [CHOSEN, not recovered] Retail fix "The server checks who asks for a squad change"
    // (docs/retail-fixes.md). Retail (bf2_w32ded.exe 0x53BBB0) asks only whether the squad has no
    // leader: any player of either team becomes it, but the member whom the server itself offers a
    // bot's squad (HUD 36) is refused.
    world::IPlayer* const leading =
        leader >= 0 ? world::playerManager->getPlayerFromId(leader) : 0;
    squadrights::Sender sender;
    if (squadrights::mayLead(squadevents::senderOf(connectionId, sender), m_team, m_squadId, leader,
                             leading && leading->getIsAIPlayer()))
        static_cast<ISquadManager*>(squadManager)->setSquadLeader(
            m_team, m_squadId, connectionId, false);                           // +0x38

    return true;
}

} // namespace hfe
} // namespace dice
