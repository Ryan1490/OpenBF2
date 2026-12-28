#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md, "Whoever does not show himself any more". Plain arithmetic: Code/Tests/bot_soldier_rules.cpp.

#include <algorithm>

#include "BrainRules.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

struct HuntFacts
{
    float away = 1000.0f;                   // metres to where he was seen last
    float unseen = 0.0f;                    // seconds since any of us saw him
    float idle = 0.0f;                      // seconds since he had anybody in sight himself
    float pressure = 0.0f;
    int mates = 0;                          // of his squad around him
    int after = 0;                          // of ours who go after the same man already
    bool contested = false;                 // he keeps them from taking the flag
};

struct HuntRules
{
    float within = 45.0f;                   // metres
    float after = 6.0f, longest = 40.0f;    // seconds
    int most = 2;
};

// Whether one goes after him: the bold sooner than the careful, and alone if need be; else about half of those who are there. `drive` 0..1.
inline bool goesAfter(const HuntFacts& in, const HuntRules& rules, float drive)
{
    const float patience = rules.after * (in.contested ? 0.6f : 1.5f - clamp01(drive));
    if (in.away < 3.0f || in.away > rules.within || in.unseen < patience || in.unseen > rules.longest || in.idle < patience * 0.5f || in.pressure > 0.45f)
        return false;
    const int spare = in.contested || drive > 0.7f ? std::max(in.mates, 1) : in.mates;
    return in.after < std::min(rules.most, (spare + 1) / 2);
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
