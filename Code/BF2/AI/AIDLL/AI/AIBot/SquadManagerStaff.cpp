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

const int kFull = 6;
const int kStaff = 90;                      // no squad of the game has that number: what is asked about it finds nothing

IAIPlayer* playerOf(int id) { return static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)->getPlayerFromId(id); }

} // namespace

SquadMember* SquadManager::staffMember(int playerId, int side) const
{
    int place = 0;
    return (side == 1 || side == 2) && m_staff[side - 1] ? m_staff[side - 1]->getSquadMember(playerId, place) : 0;
}

// From the squad he is in, if any, to that one; what was known of him there goes.
void SquadManager::moveTo(int playerId, int side, SquadCoordinator* to)
{
    IAIPlayer* const player = playerOf(playerId);
    if (!player)
        return;
    std::vector<SquadCoordinator*>& squads = m_Squads[side - 1];
    std::vector<SquadMember*> old;
    for (unsigned int i = 0; i < squads.size(); ++i)
    {
        int place = 0;
        while (SquadMember* const member = squads[i]->getSquadMember(playerId, place))
        {
            squads[i]->removeSquadMember(place);
            squads[i]->updateSquadLeader();
            old.push_back(member);
        }
    }
    to->addSquadMember(player);
    to->updateSquadLeader();
    forget(playerId, old);
}

// Records nobody has any more. One a bot still points at stays: what he does asks it, wherever he is.
void SquadManager::forget(int playerId, const std::vector<SquadMember*>& old)
{
    Bot* const bot = IBotManager::instance->getBotFromPlayerId(playerId);
    for (std::size_t i = 0; i < old.size(); ++i)
    {
        if (!bot || bot->getSquadMember() != old[i])
            delete old[i];
    }
}

// The smallest squad with a place left, one that has men before an empty one; -1 when all are full.
int SquadManager::roomFor(int side) const
{
    const std::vector<SquadCoordinator*>& squads = m_Squads[side - 1];
    int best = -1, empty = -1;
    for (unsigned int i = 0; i < squads.size(); ++i)
    {
        const int men = squads[i]->getNumberOfSquadMembers();
        if (men >= kFull)
            continue;
        if (men == 0 && empty < 0)
            empty = static_cast<int>(i);
        else if (men > 0 && (best < 0 || men < squads[best]->getNumberOfSquadMembers()))
            best = static_cast<int>(i);
    }
    return best >= 0 ? best : empty;
}

void SquadManager::joinStaff(int playerId, int side)
{
    IAIPlayer* const player = playerOf(playerId);
    if (!player || staffMember(playerId, side))
        return;
    leaveStaff(side);                       // whoever was there
    SquadCoordinator*& staff = m_staff[side - 1];
    if (!staff)
        staff = new SquadCoordinator(side - 1, kStaff);
    moveTo(playerId, side, staff);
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
    // The one at the post goes back among the others; dead, the game takes him in when he is alive again (settle).
    const int best = !bot || bot->isDeactivated() ? -1 : roomFor(side);
    if (best >= 0)
    {
        m_Squads[side - 1][best]->addSquadMember(bot->getPlayer());
        bot->getBotSquad()->joinSquad(best + 1);
        m_Squads[side - 1][best]->updateSquadLeader();
    }
    forget(playerId, std::vector<SquadMember*>(1, was));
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
        const int room = squad > 0 ? squad - 1 : roomFor(side);
        if (room < 0 || room >= static_cast<int>(m_Squads[side - 1].size()))
            return false;
        m_Squads[side - 1][room]->addSquadMember(bot->getPlayer());
        if (squad == 0)
            bot->getBotSquad()->joinSquad(room + 1);
        m_Squads[side - 1][room]->updateSquadLeader();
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
        moveTo(playerId, side, squads[squad - 1]);  // he is in another one there: that is where he is
        return true;
    }
    // Closed or full: one that takes him, those with men in them first. He moves here once the game has let him in there.
    for (int pass = 0; pass < 2; ++pass)
        for (unsigned int i = 0; i < squads.size(); ++i)
        {
            const int men = squads[i]->getNumberOfSquadMembers();
            if (static_cast<int>(i) + 1 == here || men >= kFull || (men > 0) != (pass == 0) || !bot->getBotSquad()->joinSquad(static_cast<int>(i) + 1))
                continue;
            moveTo(playerId, side, squads[i]);
            return true;
        }
    return false;                           // as it was; again in a while
}

} // namespace ai
} // namespace hfe
} // namespace dice
