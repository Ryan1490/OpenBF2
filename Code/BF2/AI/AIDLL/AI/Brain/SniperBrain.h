#pragma once
// [CHOSEN, not recovered] docs/bot-snipers.md: what a sniper does. Who one is the mod says, by aiTemplate.addType ITSniper on the AI of
// his soldier; without that line nothing here is ever asked. He takes a nest high up and some way off, shoots through his scope and by
// nothing else, leaves the nest after a few shots, and gets out of it by a line when it is found.

#include "BrainContracts.h"

namespace dice {
namespace hfe {
namespace ai {

class Bot;
class BotMain;
class Information;

namespace brain {

struct SquadPlan;

bool isSniper(Bot* bot);                    // he is one, and has a rifle for it with rounds
bool isNested(Bot* bot);                    // he has a nest, or is on his way: his squad does not wait for him
bool isInNest(Bot* bot);
// His nest, as a task; false: he goes with the others. `given`: what his squad has for him.
bool sniperTask(BotMain* bot, const SquadPlan& plan, const Task& given, Task& task);
bool nestReport(BotMain* bot, int task, ReportState state, const char* why);        // true: that was about his nest
// The kit he comes back with: enough of them on his side, and not too many (Sniper.perSide). `kit`: the choice of the original.
int kitFor(Bot* bot, int kit);

// Whether there is somebody for his scope now. `rests`: he has a place and is there.
// On his way only somebody who is a danger to him, or close.
bool marksOne(BotMain* bot, Information* own, float pressure, bool rests, bool threatened);
int snipersRifle(Bot* bot);                 // his weapon for it, -1 when he is none: from the hip he fires it at arm's length only
bool aimLook(Bot* bot, Vec3& direction);    // through the scope, at him
std::string aimSays(Bot* bot);              // for the statistics: how he holds it
bool scanLook(Bot* bot, Vec3& direction);   // from his nest, at the ways to what he watches
int aimPosture(Bot* bot);                   // a Posture from which he has him in a clear line
int rifleToHold(Bot* bot);                  // -1: it is in his hands
int sidearmOf(Bot* bot);                    // his pistol, -1 without one
void worksScope(Bot* bot, bool snipes, bool watches);       // each frame: his fingers
float metresToMark(Bot* bot);
// How much further he sees through it towards `at`: 1 without it, less beside its field.
float scopeSees(Bot* bot, const Vec3& at);
float scopeReach(Bot* bot);
void forgetSnipers();

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
