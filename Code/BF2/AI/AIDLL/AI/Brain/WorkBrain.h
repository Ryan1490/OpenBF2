#pragma once
// [CHOSEN, not recovered] docs/bot-commander.md: the hands on an installation: a charge at theirs, a wrench on ours. The
// shipped behaviours cannot do it, for no installation has an aiTemplate: to the shipped AI it does not exist.

#include "BrainContracts.h"

namespace dice {
namespace hfe {
namespace ai {

class Bot;
class BotMain;

namespace brain {

bool hasTool(Bot* bot, MissionKind kind);   // a charge for MissionDestroy, a wrench for MissionRepair
bool workTask(BotMain* bot, Task& task);    // for one who has it, close to what has to be done; TaskWork
bool isAtWork(Bot* bot);                    // he stands there and uses it
bool lookAtWork(Bot* bot, Vec3& at);
int toolToHold(Bot* bot);                   // the weapon, -1 when he has it in his hands
void useTool(Bot* bot);                     // each frame while he is at it
void forgetWork();

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
