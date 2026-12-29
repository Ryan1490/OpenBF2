#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md, "Who keeps the lookout": the roofs, floors and rises around a place that a squad holds from
// which one sees who comes. Looked for once for each place, a little every frame, on the engine's own mesh alone (docs/navmesh.md): the
// shipped ones know no roof.

#include "LookoutRules.h"

namespace dice {
namespace hfe {
namespace ai {

class BotMain;
class Information;

namespace brain {

struct Lookout
{
    Vec3 at = {0.0f, 0.0f, 0.0f};           // on the ground up there
    LookoutFacts facts;
    float worth = 0.0f;
    unsigned int open = 0;                  // viewOf
    unsigned int by = 0;                    // the bot that has it, 0: nobody
    int side = 0;
    double until = -1.0;
};

// The best free one for this bot around `middle`; 0 when there is none, or not yet. `score`: what it is worth to him.
const Lookout* lookoutFor(BotMain* bot, Information* own, const Vec3& middle, float& score);
// The point he looks to from there: `towards` where they are thought to come from, `turn` counts his looks. False: nothing to see.
bool lookFrom(const Vec3& at, float towards, unsigned int turn, Vec3& look);
// It is his for the next seconds; false: somebody else of his side has it.
bool keepLookout(BotMain* bot, const Vec3& at, double seconds);
void spoilLookout(const Vec3& at, double seconds);     // nobody gets there
void searchLookouts(Information* own);      // this frame's share
void forgetLookouts();                      // a new map

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
