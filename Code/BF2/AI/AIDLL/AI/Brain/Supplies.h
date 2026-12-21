#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: who runs short of ammunition, or is badly hurt, goes to a crate, a bag or a vehicle
// that has some, when it is not far out of his way, and then back to his squad.

#include "BrainContracts.h"

namespace dice {
namespace hfe {
namespace ai {

class BotMain;

namespace brain {

// For one on foot who is on his way there, or stands beside it.
bool supplyTask(BotMain* bot, const Vec3& objective, bool hasObjective, bool busy, Task& task);
void forgetSupplies();

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
