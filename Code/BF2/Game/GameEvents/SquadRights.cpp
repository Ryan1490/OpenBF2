// [CHOSEN, not recovered] See SquadRights.h and docs/retail-fixes.md.
#include "SquadRights.h"

namespace dice {
namespace hfe {
namespace squadrights {

bool mayRemove(const Sender* sender, int connectionId, int team, int squad, int playerId)
{
    if (!sender)
        return false;
    if (playerId == connectionId)
        return true;
    return sender->leads && sender->team == team && sender->squad == squad;
}

bool mayInvite(bool senderLeads, int connectionId, int playerId, bool invite)
{
    return senderLeads || (!invite && playerId == connectionId);
}

bool mayLead(const Sender* sender, int team, int squad, int leader, bool leaderIsBot)
{
    if (!sender || squad == 0 || sender->team != team || sender->squad != squad)
        return false;
    return leader == -1 || leader == sender->id || leaderIsBot;
}

// A request is a slot of Squad::m_requests, which has four. The client ends the game for a leader's
// order on a place that OrderMarker has no mark for: it has them for 4 to 9. It shows none for a
// commander's order below 4. 10, a control point, exists only with its object.
bool isKnownOrder(int kind, int orderId, bool hasTarget)
{
    if (kind == kRequest)
        return orderId >= 0 && orderId <= 3;
    if (kind != kSquadOrder && kind != kCommanderOrder)
        return false;
    return orderId >= (kind == kCommanderOrder ? 0 : 4) && orderId <= (hasTarget ? 10 : 9);
}

bool Allowance::take(double now)
{
    if (m_started && now > m_last)
        m_left += (now - m_last) * kPerSecond;
    if (m_left > kBurst)
        m_left = kBurst;
    m_last = now;
    m_started = true;
    if (m_left < 1.0 - 1e-6)
        return false;
    m_left -= 1.0;
    return true;
}

} // namespace squadrights
} // namespace hfe
} // namespace dice
