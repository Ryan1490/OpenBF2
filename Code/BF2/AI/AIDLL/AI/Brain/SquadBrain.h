#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: what a squad does with its mission, and what each of its soldiers on
// foot has to do for it.
//
//   Travel   nothing around: the original formation and paths
//   Bounds   contact, or close to a place that is not ours: one element runs from cover to cover, the other watches
//   Capture  in the flag's radius: everyone behind something, each with his side to watch
//   Hold     our place: the same, further apart
//   Free     led by a player, or without a mission: each for himself
//
// Under squadSystem Legacy every soldier is a squad of one.

#include "BrainWorld.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

enum SquadMode { SquadFree, SquadTravel, SquadBounds, SquadCapture, SquadHold, kSquadModes };
const char* squadModeName(int mode);

struct SquadPlan
{
    SquadMode mode = SquadFree;
    double since = 0.0;
    bool hasObjective = false, owned = false;
    Vec3 objective = {0.0f, 0.0f, 0.0f};
    float radius = 10.0f;                   // to be in to take it
    std::vector<Vec3> route;                // from the squad to the objective
    float length = 0.0f;
    Vec3 forward = {1.0f, 0.0f, 0.0f};      // the way the squad looks without a contact
    std::vector<Contact> threats;           // of the squad, the most pressing first
    int members = 0;
};

// Brings the plan of his squad up to date (at most every 0.4 s) and returns it.
const SquadPlan& squadPlan(BotMain* bot, Information* own);
// What he has to do; kind TaskNone when the squad does not know him yet.
const Task& taskOf(BotMain* bot);
void report(BotMain* bot, int task, ReportState state, const char* why);

void forgetSquads();                        // a new map

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
