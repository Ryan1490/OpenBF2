// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/7
#pragma once
#include "BundlePlayer.h"
#include "AnimationCompare.h"

namespace dice { namespace anim {

// Read the initial due prefix only. Never advance the player's iterator here.
inline void referenceEvents(const BundlePlayer& player, compare::Events& events)
{
    const auto end = player.m_bundle->m_events.end();
    for (auto it = player.m_eventIt; it != end && !(it->first > player.m_time); ++it)
    {
        const auto& event = it->second;
        if (event.m_type != 1 && event.m_type != 2)
            continue;
        const unsigned offset = event.m_type == 1 ? 54u : 44u;
        if (!events.expect({it->first, event.m_type, event.m_id, unsigned(event.m_id) + offset}))
            break;
    }
}

}}
