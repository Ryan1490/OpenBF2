#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: the soldier on foot under aiSettings.botSystem Advanced.
//
// One arbiter decides: survive > task > opportunity > rest, the best score within a level. What it picks is done by
// a plan of its own (go there, stay there) or by one of the original behaviours, which then runs alone: they no
// longer compete by urgency. In a vehicle, swimming, parachuting or on a ladder the original decides as before.

#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {

class Bot;
class BotBehaviour;
class BotMain;
class Information;
class BotScript;

namespace brain {

enum Verdict {
    VerdictLegacy,                          // the original decides
    VerdictKeep,                            // our plan goes on
    VerdictNew,                             // delete the plan and ask `build`
    VerdictBehaviour                        // the original behaviour `behaviour`, alone
};

// Whether the brain has this bot now: his urgencies are then taken as they are, without the modifiers of the mod.
bool controls(BotMain* bot);
// `plan`: his running plan, null without one.
Verdict decide(BotMain* bot, BotScript* plan, BotBehaviour* const* behaviours, int count, int& behaviour);
BotScript* build(BotMain* bot);

// ---- asked by the body

int poseFor(BotMain* bot, int pose);        // a SoldierPose instead of the one a plan asks for
bool holdsPosition(Bot* bot);               // shoots from where he is
bool drives(Bot* bot, bool& sprint);        // true: full speed, and whether to run
// Whether another plan of ours may run instead (he travels or watches), and that one does.
bool isIdle(BotMain* bot);
void lend(BotMain* bot, bool lent);

// Whether he notices an enemy that stands in a clear line (BotSenses). Never adds anything to what he can see.
bool notices(Bot* bot, unsigned int handle, Information* target, float metres);

// What he is at, for the observer; 0 without the brain.
const char* doing(Bot* bot);
float aimSkill(Bot* bot, float skill);
float turnSkill(Bot* bot, float skill);     // 0..1, for the speed at which he turns

// ---- what happens to him

void shotNear(Bot* bot, float miss, const Vec3& from, bool hit);
void explosion(const Vec3& at, float radius);

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
