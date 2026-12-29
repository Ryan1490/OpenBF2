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
// A sniper's (docs/bot-snipers.md): up to the roof his nest is on, and off it by a line. False: he cannot from here.
bool ropeUpTo(BotMain* bot, const SquadPlan& plan, const Vec3& nest);
bool leavesByLine(BotMain* bot, const Vec3& goes);
bool hasLedge(const Vec3& roof);            // an edge the mesh knows, over which a hook can come up
bool canThrowNow(BotMain* bot);             // nobody shoots at him, nobody is close
int ropeMisses(Bot* bot);                   // hooks of his that did not get him up there, in this life
bool isAtRope(Bot* bot);                    // his hands are busy with it
const char* ropeDoing(Bot* bot);
int ropeToHold(Bot* bot);                   // the weapon, -1 when he has it in his hands or needs none
bool looksAtRope(Bot* bot, Vec3& direction);
void useRope(Bot* bot);                     // each frame while he is at it
// Each frame, after his plan: he hangs on a rope or on a line, and these keys take him on. False when he does not.
bool climbsRope(Bot* bot);
// Once a second, whoever throws them: what hangs becomes a way of the navigation mesh, and is none any more when it goes.
void watchRopes();
// His way over the mesh has brought him to one: from there on his hands do it.
void comesToRope(Bot* bot, const Vec3& from, const Vec3& to, bool line);
// Whether his side knows it: one of theirs has thrown it, or seen it hang.
bool knowsRope(Bot* bot, const Vec3& from, const Vec3& to);
void forgetRopes();

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
