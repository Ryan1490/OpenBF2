// [CHOSEN, not recovered] Console commands openbf2.combat.* (docs/combat.md). Not recovered Battlefield 2 1.50 commands. Both images: a dedicated
// server takes them from its settings, its own console, Python and remote administration.
#include "../../Core/ConsoleObjectMacro.h"

#include "CombatEngine.h"

#include <algorithm>

namespace dice {
namespace hfe {
namespace combat {

namespace {

const char* const kTag = "openbf2.combat.console";

void setNumbers(bool on) { rules().numbers = on; }
void setView(int seconds) { rules().view = seconds < 0 ? -1 : (std::min)(60, seconds); }

void hitHim(float damage) { tryHit(damage < 0.0f ? -damage : damage, damage < 0.0f, true); }
void hitMe(float damage) { tryHit(damage < 0.0f ? -damage : damage, damage < 0.0f, false); }

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// openbf2.combat.damageNumbers <0|1>: the server tells who hits somebody how much it was (1). Never without sv.hitIndicator.
BF2_CONSOLE_PROPERTY_FN_NAMED("combat.damageNumbers", bool, true, rules().numbers, setNumbers, kTag)
// openbf2.combat.killerView <seconds>: so long the dead may look at the one who has killed him (5). 0: not at all. -1: until he is back.
BF2_CONSOLE_PROPERTY_FN_NAMED("combat.killerView", int, true, rules().view, setView, kTag)

// [TEMP] openbf2.combat.tryHit <damage>, openbf2.combat.tryTake <damage>: CombatEngine.h, tryHit. Below 0: into the head.
BF2_CONSOLE_PROPERTY_FN_NAMED("combat.tryHit", float, true, 0.0f, hitHim, kTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("combat.tryTake", float, true, 0.0f, hitMe, kTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("combat.tryBurst", int, true, 0, tryBurst, kTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& consoleObjects()
{
    return consoleBindingList(kTag);
}

} // namespace combat
} // namespace hfe
} // namespace dice
