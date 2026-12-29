#pragma once
// [CHOSEN, not recovered] docs/bot-snipers.md: the windows, roofs and rises from which one looks down on what a squad is after, 60 to
// 200 metres off. Looked for once for each place, a little every frame, on the engine's own mesh alone (docs/navmesh.md).

#include "SniperRules.h"
#include "../../../../Math/Vec3.h"

#include <utility>
#include <vector>

namespace dice {
namespace hfe {
namespace ai {

class BotMain;
class Information;

namespace brain {

const int kNestViews = 8;

struct Nest
{
    Vec3 at = {0.0f, 0.0f, 0.0f};           // where he stands
    NestFacts facts;
    float worth = 0.0f;
    bool walks = true;                      // by stairs, a ladder or a slope; false: by a rope only
    Vec3 views[kNestViews];                 // what he sees from there, on the ground, the place itself first
    int count = 0;
    unsigned int by = 0;                    // the bot that has it
    int side = 0;
    double until = -1.0;
    double bad[2] = {-1.0, -1.0};           // for side 1 and 2: until then nobody goes there again
};

struct NestWish
{
    Vec3 middle = {0.0f, 0.0f, 0.0f};       // what his squad is after
    Vec3 squad = {0.0f, 0.0f, 0.0f};        // and where it comes from
    Vec3 not_ = {0.0f, 0.0f, 0.0f};         // the one he leaves
    bool leaves = false;
    float highest = 0.0f;                   // what he can throw a hook up to, 0: he has none
};

// The best free one for him, 0 when there is none; `searched` false: not known yet.
const Nest* nestOf(BotMain* bot, Information* own, const NestWish& wish, float& score, bool& searched,
                   std::vector<std::pair<float, const Nest*> >* best = 0);         // `best`: the eight best, the best one first
void lookForNests(Information* own, const Vec3& middle);            // begins the search
bool keepNest(BotMain* bot, const Vec3& at, double seconds);        // false: somebody else has it
void spoilNest(const Vec3& at, int side, double seconds);           // he was found there, or got no further
void searchNests(Information* own);                                 // this frame's share
void forgetNests();                                                 // a new map

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
