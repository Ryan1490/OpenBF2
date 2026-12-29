#pragma once
// [CHOSEN, not recovered] docs/bot-soldiers.md: what a soldier does with what he carries besides his gun, after what
// the mod says it is (weaponTemplate.weaponType): mines on the way the enemy comes by, a charge that waits for him, a look
// through the binoculars. A job of his own between two orders, done as a TaskWork is (WorkBrain.h).

#include "BrainContracts.h"

namespace dice {
namespace hfe {
namespace ai {

class Bot;
class BotMain;

namespace brain {

struct SquadPlan;

// What he is about to do with it, as a task; false = nothing. `given`: what his squad has for him.
bool gearTask(BotMain* bot, const SquadPlan& plan, const Task& given, Task& task);
bool hasGearJob(Bot* bot);
// A sniper leaves a claymore where one comes up to him: he stands there and puts it down here (docs/bot-snipers.md).
bool minesTheWayUp(BotMain* bot, const Vec3& stand, const Vec3& aim);
bool isAtGear(Bot* bot);                    // he is there and uses it
const char* gearDoing(Bot* bot);            // in a word, 0 without a job
bool lookAtGear(Bot* bot, Vec3& at);
int gearToHold(Bot* bot);                   // the weapon, -1 when he has it in his hands
int gearPosture(Bot* bot);                  // a Posture, -1 = any
void useGear(Bot* bot);                     // each frame while he is at it
bool springsTrap(Bot* bot);                 // somebody is on his charge: that comes before anything but his own life
// How much further he sees with what he holds before his eyes, towards `at`; 1 without it.
float seesFurther(Bot* bot, const Vec3& at);
float reachThrough(Bot* bot, float times);  // how much farther he sees through a glass: never through the fog
float viewReach(Bot* bot);                  // the same for how far his eyes go at all
void forgetGear();

// From the mine manager of the original: one of either kind has come to rest somewhere, or is gone.
void mineLies(unsigned int id, bool vehicles, const Vec3& at);
void mineGone(unsigned int id);

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
