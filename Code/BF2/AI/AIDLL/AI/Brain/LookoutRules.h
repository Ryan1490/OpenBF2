#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md, "Who keeps the lookout". No engine calls: Code/Tests/bot_lookouts.cpp.

#include "BrainRules.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

// A place from which one looks down on whoever comes to what a squad holds.
struct LookoutFacts
{
    float high = 0.0f;                      // metres above it
    float open = 0.0f;                      // the share of the directions in which he sees the ground some way off
    float away = 0.0f;                      // metres to it, as seen from above
    bool low = false;                       // something low at the edge, to kneel behind
};

const float kLookoutFrom = 2.4f;            // metres: less is a crate
// How high above the ground the search asks the mesh for a floor, and how far above and below each it answers: they have to meet.
const float kRises[] = {3.5f, 6.5f, 9.7f, 12.9f, 16.1f, 19.3f, 22.5f};
const int kRiseCount = sizeof(kRises) / sizeof(kRises[0]);
const float kRiseReach = 1.6f;

// 0..1; 0: none.
inline float lookoutWorth(const LookoutFacts& in)
{
    if (in.high < kLookoutFrom || in.open < 0.2f || in.away > 60.0f)
        return 0.0f;
    const float s[] = {(0.55f + 0.45f * curve(in.high, kLookoutFrom, 6.0f)) * (0.25f + 0.75f * curve(in.high, 45.0f, 15.0f)),
                       0.2f + 0.8f * curve(in.open, 0.15f, 0.6f), 0.3f + 0.7f * curve(in.away, 60.0f, 20.0f), in.low ? 1.0f : 0.75f};
    return together(s);
}

// Which of twelve directions (30 degrees each, the first along +x) he looks to: `open` has a bit for each in which there is something to see.
// First the one nearest to `towards`, then by turns the others no more than 75 degrees off it. -1: none is open.
const int kWaysRound = 12;
inline int viewOf(unsigned int open, float towards, unsigned int turn)
{
    int order[kWaysRound], count = 0;
    for (int ring = 0; ring <= kWaysRound / 2; ++ring)
        for (int side = 0; side < (ring == 0 || ring == kWaysRound / 2 ? 1 : 2); ++side)
        {
            const float at = towards / (2.0f * kPi) * kWaysRound;
            const int way = ((static_cast<int>(std::floor(at + 0.5f)) + (side ? -ring : ring)) % kWaysRound + kWaysRound) % kWaysRound;
            if ((open >> way) & 1u && (ring < 3 || count == 0))
                order[count++] = way;
        }
    return count ? order[turn % static_cast<unsigned int>(count)] : -1;
}

// How many of those who hold a place go up: the others keep the ground.
inline int lookoutsOf(int count) { return count < 3 ? 0 : count < 6 ? 1 : 2; }

// How much sense it makes that this one does. `way`: metres to it.
inline float climbsWorth(bool precise, bool belt, float way, float patience)
{
    return (precise ? 1.0f : belt ? 0.75f : 0.5f) * (0.3f + 0.7f * curve(way, 90.0f, 15.0f)) * (0.8f + 0.2f * clamp01(patience));
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
