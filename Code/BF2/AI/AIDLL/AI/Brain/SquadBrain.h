#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: what a squad does with its mission, and what each of its soldiers on
// foot has to do for it.
//
//   Travel   nothing around: everyone on the way to the objective, a few metres abreast, without a stop
//   Bounds   contact, or close to a place that is not ours: from cover to cover; pressed, one half goes while the
//            other shoots
//   Gather   at the place they start from, for a moment: the others are on their way there (TacticRules.h)
//   Capture  in the flag's radius: everyone behind something, each with his side to watch
//   Hold     our place: the same, further apart; or, when a player has them cover a place, each at another one from which he sees it
//   Free     led by a player, or nowhere to go: each for himself
//
// The order comes from the strategy. Without one, or sent to a flag that never changes hands, the squad goes for the
// nearest flag that is not ours by itself, or holds the nearest of ours when there is none.
//
// Under squadSystem Legacy every soldier is a squad of one.

#include "CrossingRules.h"
#include "BrainWorld.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

enum SquadMode { SquadFree, SquadTravel, SquadBounds, SquadCapture, SquadHold, SquadGather, kSquadModes };
const char* squadModeName(int mode);

struct SquadPlan
{
    SquadMode mode = SquadFree;
    double since = 0.0;
    bool hasObjective = false, owned = false;
    Vec3 objective = {0.0f, 0.0f, 0.0f};
    bool flag = false;                      // a flag that can be taken: its pole, and how close one has to be, in space
    Vec3 pole = {0.0f, 0.0f, 0.0f};
    float radius = 10.0f;
    MissionKind told = MissionNone;         // what a player wants there, or his commander, when it is no flag (docs/squads.md, "Orders")
    std::vector<Vec3> route;                // from the squad to the objective
    float length = 0.0f;
    Swim swim;                              // of the whole way there, also while it ends on the shore
    float whole = 0.0f;                     // metres of that
    Vec3 lands = {0.0f, 0.0f, 0.0f};        // where they come out of the water
    Vec3 forward = {1.0f, 0.0f, 0.0f};      // the way the squad looks without a contact
    std::vector<Contact> threats;           // of the squad, the most pressing first
    int members = 0;
    bool pressed = false;                   // one of them is shot at, or has an enemy close by
};

// Brings the plan of his squad up to date (at most every 0.4 s) and returns it.
const SquadPlan& squadPlan(BotMain* bot, Information* own);
// What he has to do; kind TaskNone when the squad does not know him yet.
const Task& taskOf(BotMain* bot);
void report(BotMain* bot, int task, ReportState state, const char* why);

// Where his squad is sent, under either system; false without a mission. For the observer.
bool missionPlace(BotMain* bot, Information* own, Vec3& place);
// The kind of order his squad has from the strategy, under either system, in a word or two. For the observer.
const char* orderOf(BotMain* bot);

// What one of his squad is sent for, whatever he sits in: `plan` gets the objective, where and how wide it is, and whose;
// `goal` its number, -1 for a mere place. False without anything to do.
bool goalOf(BotMain* bot, Information* own, SquadPlan& plan, int& goal);
// The plan he goes by on foot, as it was last made; 0 without one.
const SquadPlan* knownPlan(BotMain* bot);
const SquadPlan* missionPlan(int key);      // of a squad, by squadKey, with something to do; also while he is dead

// Whether some of his squad are on their way under fire while he is not: his turn to keep heads down.
bool coversOthers(BotMain* bot);
int beatenBack(int side, int goal);         // times lately
void forgetSquads();                        // a new map

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
