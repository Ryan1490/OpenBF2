#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md, "At arm's length". No engine calls: Code/Tests/bot_close.cpp.

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

struct CloseHand
{
    float turns = 7.0f;                     // radians a second at most
    float strays = 0.03f;                   // radians beside him, one standard deviation
};

// By the accuracy of his level (standardDifficulties: 0.2, 0.6, 0.8, 0.93, 1).
inline CloseHand closeHandAt(float accuracy)
{
    static const struct { float at, turns, strays; } kHands[] = {{0.20f, 3.5f, 0.065f}, {0.60f, 5.0f, 0.045f}, {0.80f, 6.5f, 0.030f}, {0.93f, 8.0f, 0.020f}, {1.00f, 10.0f, 0.012f}};
    const int count = sizeof(kHands) / sizeof(kHands[0]);
    CloseHand hand;
    const float at = std::max(kHands[0].at, std::min(accuracy, 1.0f));
    for (int i = 1; i < count; ++i)
        if (at <= kHands[i].at || i == count - 1)
        {
            const float part = (at - kHands[i - 1].at) / (kHands[i].at - kHands[i - 1].at);
            hand.turns = kHands[i - 1].turns + (kHands[i].turns - kHands[i - 1].turns) * part;
            hand.strays = kHands[i - 1].strays + (kHands[i].strays - kHands[i - 1].strays) * part;
            break;
        }
    return hand;
}

// Radians beside his chest within which he presses.
inline float closeWithin(float away) { return std::max(0.02f, std::min(std::atan2(0.25f, std::max(away, 0.3f)), 0.3f)); }

// The original turns a bot by a part of what he asks for, another one for each axis and each frame rate. That part is measured as he turns,
// and he asks for as much more.
struct CloseTurn
{
    float rate = 0.2f;
    float lastOff = 0.0f, lastAsked = 0.0f, lastMoves = 0.0f;
    bool has = false;

    void begin(float guess)
    {
        rate = guess;
        has = false;
    }
    // Radians to ask for: `off` is missing, `moves` more by the next frame, and no more than `most` in this one.
    float asks(float off, float moves, float most)
    {
        if (has && std::fabs(lastAsked) > 0.01f && std::fabs(lastAsked) < 2.5f)
        {
            const float seen = (lastOff + lastMoves - off) / lastAsked;
            if (seen > 0.01f && seen < 1.2f)
                rate += (std::max(0.03f, std::min(seen, 1.0f)) - rate) * 0.3f;
        }
        has = true;
        lastOff = off;
        lastMoves = moves;
        const float wants = std::max(-most, std::min(off * 0.6f + moves, most));
        lastAsked = std::max(-2.6f, std::min(wants / rate, 2.6f));
        return lastAsked;
    }
};

struct CloseFacts
{
    float away = 100.0f;                    // metres to a man he sees
    bool armed = false;                     // a gun in his hands, or a pistol to take, with a round in it: no launcher, no grenade
    bool blind = false;
};
inline bool shootsItOut(const CloseFacts& in, float within) { return in.armed && !in.blind && in.away < within; }

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
