// [CHOSEN, not recovered] Console commands openbf2.squads.* (docs/squads.md). Not recovered Battlefield 2 1.50 commands. Both images:
// a dedicated server takes them from its settings, its own console, Python and remote administration.

#include "../../Core/ConsoleObjectMacro.h"

#include "SquadEngine.h"

#include <algorithm>

namespace dice {
namespace hfe {
namespace squads {

namespace {

const char* const kTag = "openbf2.squads.console";

void setChange(int seconds) { rules().change = (std::min)(3600, (std::max)(0, seconds)); }
void setSpawn(int seconds) { rules().spawn = (std::min)(3600, (std::max)(0, seconds)); }
void setIdle(int seconds) { rules().idle = (std::min)(3600, (std::max)(0, seconds)); }

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// openbf2.squads.nameAgain <seconds>: between two leaders whom a squad names itself (60).
BF2_CONSOLE_PROPERTY_FN_NAMED("squads.nameAgain", int, true, rules().change, setChange, kTag)
// openbf2.squads.spawnAfter <seconds>: until a squad may come in at the leader whom it has named (20).
BF2_CONSOLE_PROPERTY_FN_NAMED("squads.spawnAfter", int, true, rules().spawn, setSpawn, kTag)
// openbf2.squads.idleLeader <seconds>: a leader who does nothing for so long may be replaced by a member (180). 0: never.
BF2_CONSOLE_PROPERTY_FN_NAMED("squads.idleLeader", int, true, rules().idle, setIdle, kTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& consoleObjects()
{
    return consoleBindingList(kTag);
}

} // namespace squads
} // namespace hfe
} // namespace dice
