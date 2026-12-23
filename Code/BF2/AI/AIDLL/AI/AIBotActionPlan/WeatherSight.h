// [CHOSEN, not recovered] docs/weather.md, Bots: nobody fires at what the weather hides, not even at an enemy seen a moment ago. Retail asks a
// pilot for the aim and the range only, never for the sight. Weapons that lock on their target are not asked: they do for a player too.
#ifndef AI_AIDLL_AI_AIBOTACTIONPLAN_WEATHERSIGHT_H
#define AI_AIDLL_AI_AIBOTACTIONPLAN_WEATHERSIGHT_H

#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../AIBot/BotMain.h"
#include "../AIKnowledge/Information.h"

namespace dice {
namespace hfe {
namespace ai {

// Always true without a weather.
inline bool weatherShows(Bot* bot, Information* target)
{
    return bot->getPlayer()->sees(target->getPosition());
}

} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIBOTACTIONPLAN_WEATHERSIGHT_H
