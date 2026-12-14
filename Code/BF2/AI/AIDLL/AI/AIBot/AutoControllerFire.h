#pragma once
// [CHOSEN, not recovered] AIX build: BF2142 autoController fire-plan rules, ported into the BF2 fire patterns.
// BF2142 AIDLL 0x100777a0 (shared fire-plan builder) passes the autoController template's reactionTime (+0x18) as the
// trigger's delay (the double that sets BAPATrigger::m_endTime); retail BF2 BBPFire2d/BBPFire3d pass 0.0.
#include "BotMain.h"
#include "../../../AIInterface/AutoControllerTemplate.h"

namespace dice {
namespace hfe {
namespace ai {

inline double autoControllerTriggerDelay(const Bot* bot)
{
    if (bot && bot->isAutoController()) {
        const world::AutoControllerTemplate* tpl = bot->getAutoControllerTemplate();
        if (tpl && tpl->reactionTime > 0.0f)
            return static_cast<double>(tpl->reactionTime);
    }
    return 0.0;
}

} // namespace ai
} // namespace hfe
} // namespace dice
