// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/7
#pragma once
#include "BundlePlayer.h"
#include "../../Game/Objects/IObjectComponent.h"

#if !DEDICATED && defined(BF2_ANIM_COMPARE) && BF2_ANIM_COMPARE
#include "AnimationCompare.h"
#define BF2_CHECK_DISPATCH 1
#else
#define BF2_CHECK_DISPATCH 0
#endif

namespace dice { namespace anim {

#if BF2_CHECK_DISPATCH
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
#endif

// Keep the original cursor, callback order and post-callback bundle refresh.
template<class Receiver>
inline Bundle* dispatchEvents(BundlePlayer& player, Receiver* object
#if BF2_CHECK_DISPATCH
                              , compare::Events& events
#endif
                              )
{
    Bundle* bundle = player.m_bundle;
#if BF2_CHECK_DISPATCH
    if (object)
        referenceEvents(player, events);
#endif
    for (auto it = player.m_eventIt; it != bundle->m_events.end(); it = player.m_eventIt)
    {
        if (it->first > player.m_time)
            break;
        if (object)
        {
            const auto& event = it->second;
            if (event.m_type == 1 || event.m_type == 2)
            {
                const int message = event.m_id + (event.m_type == 1 ? 54 : 44);
#if BF2_CHECK_DISPATCH
                events.observe({it->first, event.m_type, event.m_id, unsigned(message)});
#endif
                object->handleMessage(static_cast<hfe::world::TemplateMessage>(message), 0, false);
            }
            bundle = player.m_bundle;
        }
        ++player.m_eventIt;
    }
    return bundle;
}

}}
