#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md, "Over the water": what of a way on foot is swum, what a boat saves, and what a squad does before water that is
// too wide to swim. Pure rules: Code/Tests/bot_brain_rules.cpp.

#include <algorithm>
#include <vector>

#include "BrainRules.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

struct Swim
{
    float metres = 0.0f;                    // of the whole way
    float longest = 0.0f, from = 0.0f;      // at a stretch, and where on the way that begins
    float last = -1.0f;                     // where on the way he comes out of the water for good, < 0: he stays dry
};

// `deep(at)`: whether who goes that way swims there. He looks every other metre: a pier is narrow.
template <class Deep> Swim swimOf(const std::vector<Vec3>& way, Deep deep)
{
    Swim swim;
    if (way.size() < 2)
        return swim;
    const float kLook = 2.0f, length = routeLength(way);
    float began = -1.0f;
    for (float on = 0.0f; on <= length; on += kLook)
    {
        if (!deep(routeAt(way, on)))
        {
            began = -1.0f;
            continue;
        }
        began = began < 0.0f ? on : began;
        const float end = std::min(length, on + kLook);
        swim.metres += end - on;
        swim.last = end;
        if (end - began > swim.longest)
        {
            swim.longest = end - began;
            swim.from = began;
        }
    }
    return swim;
}

// Metres: what he would swim and walk without the boat; to the boat, in it, and from the shore on.
struct SailFacts
{
    SailFacts(float swum_ = 0.0f, float walked_ = 0.0f, float toBoat_ = 0.0f, float sailed_ = 0.0f, float after_ = 0.0f)
        : swum(swum_), walked(walked_), toBoat(toBoat_), sailed(sailed_), after(after_) {}
    float swum, walked, toBoat, sailed, after;
};

// Seconds that it saves.
inline float sailGain(const SailFacts& in)
{
    const float swims = 1.6f, walks = 4.0f, sails = 9.0f, gets = 10.0f;
    return in.swum / swims + in.walked / walks - in.toBoat / walks - in.sailed / sails - in.after / walks - gets;
}

// Whether one who swims leaves the seat he was promised, that many metres away, for a boat beside him.
inline bool takesNearer(float near_, float promised) { return promised > near_ * 2.0f + 25.0f; }

// Whether a boat has only just put him off: so many seconds ago, that far from here.
inline bool justLanded(double seconds, float metres) { return seconds < 60.0 && metres < 45.0f; }

enum Ford { FordSwims, FordWaits, FordGivesUp };

struct FordFacts
{
    float longest = 0.0f;                   // metres to swim at a stretch
    float easy = 60.0f, most = 300.0f;      // what he swims without a second thought, and what he swims when there is nothing else
    double waited = 0.0, patience = 60.0;   // seconds on the shore, for a boat
    bool afloat = false;                    // he is in the water
    bool boats = true;                      // one lies near enough, or has lain there before
};

inline Ford fordBy(const FordFacts& in)
{
    if (in.afloat || in.longest <= in.easy)
        return FordSwims;
    const bool can = in.longest <= in.most;
    if (in.waited < (in.boats ? in.patience : can ? 0.0 : 20.0))
        return FordWaits;
    return can ? FordSwims : FordGivesUp;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
