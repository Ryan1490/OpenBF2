#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: what the round is about, as the squads read it (BrainContracts.h). The one place
// that knows where it comes from: today the flags of conquest, which are also what a mode without a word of its own gets.

#include "BrainContracts.h"

namespace dice {
namespace hfe {
namespace ai {

class BotMain;
class Information;

namespace brain {

// Every objective, by its id, as it is now. They stay where they are in memory as long as the level lasts.
const std::vector<Objective>& objectives();
const Objective* objective(int id);         // 0 for none
Stake stake();
// The one his squad's order from the strategy is about, -1 without an order or when it is a mere place.
int orderedObjective(BotMain* bot);
// Where the one who has this order goes, in what he goes there with; `own` 0: in anything.
Vec3 orderPlace(const Objective& objective, Information* own, int side);
// Seconds since the flag with that pole went the way of `side` last: somebody keeps it from them. 0 without a flag there.
float stalledFor(const Vec3& pole, int side);
void forgetObjectives();                    // a new map

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
