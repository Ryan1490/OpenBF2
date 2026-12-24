#pragma once
// [CHOSEN, not recovered] docs/bot-soldiers.md: up a wall by a grappling hook to a roof nothing else leads to, when there is
// something to see from it, and down again along a line. A job of his own, as in GearBrain.h.

#include "BrainContracts.h"

namespace dice {
namespace hfe {
namespace ai {

class Bot;
class BotMain;

namespace brain {

struct SquadPlan;

bool ropeTask(BotMain* bot, const SquadPlan& plan, const Task& given, Task& task);
bool hasRopeJob(Bot* bot);
bool isAtRope(Bot* bot);                    // his hands are busy with it
const char* ropeDoing(Bot* bot);
int ropeToHold(Bot* bot);                   // the weapon, -1 when he has it in his hands or needs none
bool looksAtRope(Bot* bot, Vec3& direction);
void useRope(Bot* bot);                     // each frame while he is at it
// He hangs on a rope or on a line: the keys that take him on. False when he does not.
bool climbsRope(Bot* bot);
void forgetRopes();

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
