#pragma once
// [CHOSEN, not recovered] docs/bot-snipers.md: how well a sniper shoots, where he lies and whom he shoots at. No engine calls:
// Code/Tests/bot_sniper.cpp.

#include "BrainRules.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

// ---- his hand. The spread of the weapon is that of any player who holds it; this is what the man adds.

struct SniperHand
{
    float still = 1.0f;                     // thousandths: how far beside it he aims, one standard deviation
    float lead = 0.1f;                      // seconds: how wrongly he reckons where a man who moves will be, the same
    float aims = 2.0f;                      // seconds from having him in the scope to the first shot
};

// By the accuracy of his level (standardDifficulties: 0.2, 0.6, 0.8, 0.93, 1).
inline SniperHand handAt(float accuracy)
{
    static const struct { float at; SniperHand hand; } kHands[] = {
        {0.20f, {2.70f, 0.300f, 4.0f}}, {0.60f, {1.90f, 0.150f, 3.0f}}, {0.80f, {1.30f, 0.077f, 2.2f}},
        {0.93f, {0.97f, 0.045f, 1.5f}}, {1.00f, {0.215f, 0.033f, 0.9f}}};
    const int count = sizeof(kHands) / sizeof(kHands[0]);
    if (!(accuracy > kHands[0].at))
        return kHands[0].hand;
    for (int i = 1; i < count; ++i)
        if (accuracy <= kHands[i].at)
        {
            const float part = (accuracy - kHands[i - 1].at) / (kHands[i].at - kHands[i - 1].at);
            const SniperHand &a = kHands[i - 1].hand, &b = kHands[i].hand;
            SniperHand hand;
            hand.still = a.still + (b.still - a.still) * part;
            hand.lead = a.lead + (b.lead - a.lead) * part;
            hand.aims = a.aims + (b.aims - a.aims) * part;
            return hand;
        }
    return kHands[count - 1].hand;
}

// Whether he can count on the head of one who goes that fast across his sight; else the chest, where there is more to hit.
inline bool goesForHead(const SniperHand& hand, float away, float speed)
{
    const float still = hand.still * 0.001f * away, lead = hand.lead * speed;
    return still * still + lead * lead < 0.036f * 0.036f;          // it is seven centimetres to each side
}

// Seconds he aims before he presses. The next shot at the same man comes sooner: he has the distance.
inline float aimsFor(const SniperHand& hand, float away, int shots)
{
    return hand.aims * (0.55f + 0.45f * curve(away, 40.0f, 150.0f) + 0.25f * curve(away, 150.0f, 300.0f)) * (shots > 0 ? 0.45f : 1.0f);
}

// How much of his error is left when he shoots at the same man again: he has seen where the last one went.
inline float corrects(int shots) { return shots <= 0 ? 1.0f : shots == 1 ? 0.6f : 0.4f; }

// ---- turning onto him
//
// The original turns a bot by a part of what is missing each frame, another part for each axis, and much less through a scope. That part is
// measured as he turns, and what he asks for is made larger by as much: he gets onto a man in a third of a second, and stays on one who runs.
struct Turning
{
    float rate = 0.1f;                      // the part he has turned of what he asked for, per frame
    float lastOff = 0.0f, lastAsked = 0.0f, turned = 0.0f, wanted = 0.0f;       // all that he turned, and asked for, in the last ten frames or so
    bool has = false;

    void begin(float guess)
    {
        rate = guess;
        wanted = 0.05f;
        turned = guess * wanted;
        has = false;
    }
    // Radians to ask for: `off` is missing, and `moves` more by the next frame. `quick` 0..1.
    float asks(float off, float moves, float quick)
    {
        // Over some frames, not from one to the next: the rifle turns a frame or two after he asked for it. Held against the wrong frame he took
        // it for stiffer than it is, asked for more, and it went to and fro across his man.
        if (has)
        {
            turned = 0.9f * turned + std::fabs(lastOff + moves - off);
            wanted = 0.9f * wanted + std::fabs(lastAsked);
            if (wanted > 0.02f)
                rate = std::max(0.01f, std::min(turned / wanted, 0.6f));
        }
        has = true;
        lastOff = off;
        lastAsked = std::max(-0.5f, std::min((off * (0.13f + 0.09f * quick) + moves) / rate, 0.5f));
        return lastAsked;
    }
};

// Two numbers of 0..1 make one that is 0 on average and strays by 1.
inline float strays(float a, float b)
{
    const float r = std::sqrt(-2.0f * std::log(a < 1e-5f ? 1e-5f : a));
    return r * std::cos(2.0f * kPi * b);
}

// Where he has to point: ahead of a man who moves, and higher the further. `seconds`: how long the bullet flies.
struct Aimed { Vec3 at; float seconds; };
inline Aimed aimsAhead(const Vec3& from, const Vec3& to, const Vec3& speed, float muzzle, float gravity, float delay, float wrong)
{
    Aimed aim = {to, 0.0f};
    if (!(muzzle > 1.0f))
        return aim;
    for (int i = 0; i < 3; ++i)
    {
        const float x = aim.at.x - from.x, y = aim.at.y - from.y, z = aim.at.z - from.z;
        aim.seconds = std::sqrt(x * x + y * y + z * z) / muzzle;
        const float ahead = aim.seconds + delay + wrong;
        aim.at.x = to.x + speed.x * ahead;
        aim.at.y = to.y + speed.y * ahead + 0.5f * gravity * aim.seconds * aim.seconds;
        aim.at.z = to.z + speed.z * ahead;
    }
    return aim;
}

// ---- where he lies

struct NestFacts
{
    float away = 100.0f;                    // metres to what his squad is after, from above
    float high = 5.0f;                      // metres above the ground there
    float seen = 0.5f;                      // 0..1: how much of it and of the ways to it he sees
    float open = 0.5f;                      // 0..1: the share of the directions from which one sees him
    bool roof = false;                      // something over his head: a window, not a roof
    bool low = false;                       // something low before him
    bool lair = false;                      // on the ground, not up on anything
};

const float kNestSees = 0.3f;               // less is no place for it

inline float nestWorth(const NestFacts& in, float nearest, float furthest)
{
    if (in.seen < kNestSees || in.away < nearest || in.away > furthest || (in.lair && !in.low && !in.roof))
        return 0.0f;
    const float middle = nearest + (furthest - nearest) * 0.35f;
    const float s[] = {0.3f + 0.7f * curve(in.seen, kNestSees, 0.8f), 0.35f + 0.4f * curve(in.high, 1.5f, 6.0f) + 0.25f * curve(in.high, 6.0f, 15.0f),
                       in.away < middle ? 0.6f + 0.4f * curve(in.away, nearest, middle) : 0.55f + 0.45f * curve(in.away, furthest, middle),
                       (0.55f + 0.45f * curve(in.open, 0.9f, 0.25f)) * (in.roof ? 1.0f : 0.8f) * (in.low || in.roof ? 1.0f : 0.8f)};
    return together(s);
}

// Whether he stops on his way to a nest to use his scope. `nearest`: metres to the nearest enemy he sees, < 0: none.
inline bool aimsOnTheWay(float nearest, float pressure) { return pressure < 0.1f && (nearest < 0.0f || nearest > 70.0f); }

// `open`: metres of the way there in sight of somebody his side knows of.
inline float routeWorth(float open) { return 0.25f + 0.75f * curve(open, 55.0f, 8.0f); }

// A roof right above a flag of ours, `high` metres up: too near for a nest that looks at it, but he sees who comes to it.
inline float towerWorth(float high) { return high < 5.0f ? 0.0f : 0.5f + 0.5f * curve(high, 5.0f, 15.0f); }

// What it is worth to this one: `way` metres to it, `side` 1 when it lies on the side his squad comes from, -1 behind the enemy.
inline float nestFor(float worth, float way, float side)
{
    return worth * (0.2f + 0.8f * curve(way, 190.0f, 25.0f)) * (0.45f + 0.55f * curve(side, -0.7f, 0.3f));
}

// ---- which ground he looks at. Not the order of his squad alone: with it he went from bound to bound in the open, and shot at nobody.

struct GroundFacts
{
    bool order = false;                     // his squad goes there
    bool ours = false;                      // a flag of ours
    int enemies = 0;                        // about it, as his side knows
};

inline float groundWorth(const GroundFacts& in)
{
    return (in.order ? 0.85f : in.ours ? 0.4f : 0.7f) + 0.12f * std::min(in.enemies, 3);
}

// ---- when he gives his nest up

struct NestStay
{
    int shots = 0, most = 4;                // from there, and after how many he goes once they know of him
    double hot = 0.0, sinceHot = 1000.0;    // seconds under fire there, all together, and since the last of them
    float lost = 0.0f;                      // the share of his health that it has cost him
    double quiet = 0.0, patience = 60.0;    // seconds without anybody to shoot at
    bool elsewhere = false;                 // his squad is after something else by now
};
enum NestEnd { NestStays, NestFound, NestEnough, NestQuiet };

inline NestEnd nestEnds(const NestStay& in)
{
    if (in.hot > (in.shots > 0 ? 5.0 : 9.0) || in.lost > 0.45f)
        return NestFound;
    if (in.shots >= in.most && (in.sinceHot < 10.0 || in.shots >= 3 * in.most))
        return NestEnough;
    return in.quiet > in.patience * (in.elsewhere ? 0.6 : 1.0) ? NestQuiet : NestStays;
}

// Whether he can stay on it with his scope; metres a second across his sight. A man runs six.
inline bool canFollow(bool soldier, float speed) { return speed < (soldier ? 8.0f : 3.0f); }

// Whether he goes on with the one he aims at, whoever else shows himself: seconds since he had a clear line to him, and since he saw him.
inline bool keepsMark(double clear, double seen) { return clear < 0.6 && seen < 0.8; }

// Metres beside what he aims at within which he presses.
inline float pressesWithin(bool head, float away) { return head ? 0.035f + 0.0003f * away : 0.08f + 0.0004f * away; }

// All cells once, scattered over the whole of them from the first on: a search that has found enough has not left out half a map.
inline int strideOf(int all)
{
    for (int stride = static_cast<int>(all * 0.618f) | 1;; stride += 2)
    {
        int a = stride, b = all;
        while (b)
        {
            const int rest = a % b;
            a = b;
            b = rest;
        }
        if (a == 1)
            return stride;
    }
}
inline int scattered(int step, int stride, int all) { return static_cast<int>(static_cast<long long>(step) * stride % all); }

// How many of them a side has: `perSide` for thirty-two men, in proportion below that.
inline int snipersWanted(float perSide, int men)
{
    return perSide > 0.0f && men > 0 ? static_cast<int>(perSide * std::min(men, 32) / 32.0f + 0.5f) : 0;
}

// The rifle of one whom the mod calls a sniper. Those of the original game reach 125 m for a bot and say nothing else about themselves.
inline bool isHisRifle(bool declared, bool scope, float reach, int magazine)
{
    return isPrecise(declared, reach, magazine) || (scope && reach >= 100.0f && magazine > 0 && magazine <= 15);
}

// ---- whom he shoots at first

struct MarkFacts
{
    float away = 100.0f;
    float speed = 0.0f;                     // metres a second across his sight
    float flag = 100.0f;                    // metres from what his squad is after
    bool shoots = false;                    // he has fired a moment ago
    bool sniper = false, gunner = false, launcher = false, medic = false, leader = false;
    bool same = false;                      // he has him in his scope already
};

inline float markWorth(const MarkFacts& in)
{
    float worth = 0.4f + (in.shoots ? 0.35f : 0.0f) + (in.flag < 25.0f ? 0.1f : 0.0f);
    worth += in.sniper ? 0.4f : in.gunner ? 0.3f : in.launcher ? 0.22f : in.medic ? 0.15f : in.leader ? 0.1f : 0.0f;
    return worth * (1.0f - 0.45f * curve(in.speed, 1.0f, 6.0f)) * (0.55f + 0.45f * curve(in.away, 260.0f, 80.0f)) * (in.same ? 2.2f : 1.0f);
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
