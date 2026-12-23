// [CHOSEN, not recovered] docs/bot-commander.md: the squad of the bot at the post of commander, and bots without a squad.
// The seat of the commander for a bot follows BF2CE (AndreasLauvhjell, cd6737255, GPL-3.0); there the bot stays a member of
// an ordinary squad of the AI and is lifted out of it for every change, here he has one to himself.

#include "SquadManager.h"

#include "BotMain.h"
#include "BotSquad.h"
#include "SquadCoordinator.h"
#include "SquadMember.h"
#include "../Brain/CommanderBrain.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/IBotManager.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/AIPlayerFactory.h"
#include "../../../AIInterface/BFKnowledge/BFSquad.h"
#include "../../../../Game/Command/CommandDesk.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

const int kStaff = 90;                      // no squad of the game has that number: what is asked about it finds nothing

IAIPlayer* playerOf(int id) { return static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)->getPlayerFromId(id); }

} // namespace

SquadMember* SquadManager::staffMember(int playerId, int side) const
{
    int place = 0;
    return (side == 1 || side == 2) && m_staff[side - 1] ? m_staff[side - 1]->getSquadMember(playerId, place) : 0;
}

void SquadManager::joinStaff(int playerId, int side)
{
    IAIPlayer* const player = playerOf(playerId);
    if (!player || staffMember(playerId, side))
        return;
    std::vector<SquadCoordinator*>& squads = m_Squads[side - 1];
    for (unsigned int i = 0; i < squads.size(); ++i)
    {
        int place = 0;
        if (squads[i]->getSquadMember(playerId, place))
        {
            squads[i]->removeSquadMember(place);
            squads[i]->updateSquadLeader();
        }
    }
    SquadCoordinator*& staff = m_staff[side - 1];
    if (!staff)
        staff = new SquadCoordinator(side - 1, kStaff);
    while (staff->getNumberOfSquadMembers() > 0)
        staff->removeSquadMember(0);
    staff->addSquadMember(player);
    staff->m_squadLeaderIndex = 0;          // the game knows no leader of it
    staff->getSquadMember(0)->setIsSquadLeader(true);
}

void SquadManager::leaveStaff(int side)
{
    SquadCoordinator* const staff = m_staff[side - 1];
    if (!staff || staff->getNumberOfSquadMembers() < 1)
        return;
    SquadMember* const was = staff->getSquadMember(0);
    const int playerId = was->getPlayerId();
    Bot* const bot = IBotManager::instance->getBotFromPlayerId(playerId);
    staff->removeSquadMember(0);
    if (!bot || bot->isDeactivated())
        return;
    // The one at the post goes back among the others; dead, the game takes him in when he is alive again (settle).
    std::vector<SquadCoordinator*>& squads = m_Squads[side - 1];
    int best = -1;
    for (unsigned int i = 0; i < squads.size(); ++i)
        if (squads[i]->getNumberOfSquadMembers() > 0 && squads[i]->getNumberOfSquadMembers() < 6
            && (best < 0 || squads[i]->getNumberOfSquadMembers() < squads[best]->getNumberOfSquadMembers()))
            best = static_cast<int>(i);
    if (best < 0)
        addSquadMember(playerId, side);
    else
    {
        squads[best]->addSquadMember(bot->getPlayer());
        bot->getBotSquad()->joinSquad(best + 1);
        squads[best]->updateSquadLeader();
    }
    if (bot->getSquadMember() != was)
        delete was;
}

int SquadManager::movable(SquadCoordinator* squad, int side) const
{
    int last = squad->getNumberOfSquadMembers() - 1;
    if (!brain::commands(side))
        return last;
    // Never a player, nor a bot his leader wants to keep.
    while (last >= 0 && (!squad->getSquadMember(last)->isBot() || brain::desk()->isKept(squad->getSquadMember(last)->getPlayerId())))
        --last;
    return last;
}

bool SquadManager::settle(int playerId, int side, int squad)
{
    Bot* const bot = IBotManager::instance->getBotFromPlayerId(playerId);
    if (!bot || staffMember(playerId, side))
        return false;
    SquadMember* const member = getSquadMember(playerId, side);
    if (!member)
    {
        addSquadMember(playerId, side);
        return true;
    }
    const int here = member->getSquad()->getSquadId() + 1;
    if (here == squad)
        return false;
    std::vector<SquadCoordinator*>& squads = m_Squads[side - 1];
    if (squad == 0 && bot->getBotSquad()->joinSquad(here))
        return true;
    if (squad > 0 && squad <= static_cast<int>(squads.size()))
    {
        // He is in another one there: that is where he is.
        int place = 0;
        SquadCoordinator* const was = member->getSquad();
        if (was->getSquadMember(playerId, place))
            was->removeSquadMember(place);
        was->updateSquadLeader();
        squads[squad - 1]->addSquadMember(bot->getPlayer());
        squads[squad - 1]->updateSquadLeader();
        return true;
    }
    // Closed or full: one that takes him.
    for (unsigned int i = 0; i < squads.size(); ++i)
    {
        if (static_cast<int>(i) + 1 == here || squads[i]->getNumberOfSquadMembers() < 1 || squads[i]->getNumberOfSquadMembers() >= 6)
            continue;
        int place = 0;
        SquadCoordinator* const was = bot->getSquadMember()->getSquad();
        if (was->getSquadMember(playerId, place))
        {
            was->removeSquadMember(place);
            was->updateSquadLeader();
        }
        if (bot->getBotSquad()->joinSquad(static_cast<int>(i) + 1))
        {
            if (!getSquadMember(playerId, side))
            {
                squads[i]->addSquadMember(bot->getPlayer());
                squads[i]->updateSquadLeader();
            }
            return true;
        }
    }
    if (!getSquadMember(playerId, side))
        squads[here - 1]->addSquadMember(bot->getPlayer());         // as it was; again in a while
    return false;
}

} // namespace ai
} // namespace hfe
} // namespace dice
