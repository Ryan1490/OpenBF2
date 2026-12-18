#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: rules of the bots' brain that need nothing from the engine.
// Tested by Code/Tests/bot_brain_rules.cpp.

#include <cmath>
#include <vector>

#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

inline float clamp01(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }

inline float flat(const Vec3& a, const Vec3& b)
{
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
}

// ---- scores

// 0 at `from`, 1 at `to`, straight in between; from > to gives a falling curve. power > 1 keeps it low longer.
inline float curve(float x, float from, float to, float power = 1.0f)
{
    if (from == to)
        return x >= to ? 1.0f : 0.0f;
    const float y = clamp01((x - from) / (to - from));
    return power == 1.0f ? y : std::pow(y, power);
}

// The product of several 0..1 considerations, corrected so that many of them do not sink the score.
inline float together(const float* scores, int count)
{
    float product = 1.0f;
    for (int i = 0; i < count; ++i)
        product *= clamp01(scores[i]);
    return count < 2 ? product : product + (1.0f - product) * (1.0f - 1.0f / count) * product;
}

template <int N>
inline float together(const float (&scores)[N]) { return together(scores, N); }

// ---- the soldier's arbiter

enum Level { LevelSurvive, LevelTask, LevelOpportunity, LevelRest, kLevels };

inline const char* levelName(int level)
{
    static const char* const names[] = {"survive", "task", "opportunity", "rest"};
    return level >= 0 && level < kLevels ? names[level] : "none";
}

struct Option
{
    int action;
    Level level;
    float score;                            // 0..1
};

// The first level that has an option worth `floor` decides; within it the best score wins. What runs already
// gets `inertia` more, so that two close scores do not make the bot swing. Returns the index, or -1.
inline int pick(const std::vector<Option>& options, int current, float inertia, float floor)
{
    for (int level = 0; level < kLevels; ++level)
    {
        int best = -1;
        float bestScore = 0.0f;
        for (std::size_t i = 0; i < options.size(); ++i)
        {
            if (options[i].level != level || !(options[i].score > 0.0f))
                continue;
            const float score = options[i].score + (options[i].action == current ? inertia : 0.0f);
            if (score >= floor && (best < 0 || score > bestScore))
            {
                best = static_cast<int>(i);
                bestScore = score;
            }
        }
        if (best >= 0)
            return best;
    }
    return -1;
}

// ---- pressure: how much fire comes in, 0 calm .. 1 pinned down

struct Pressure
{
    float value = 0.0f;
    double time = 0.0;

    // It halves every `halfLife` seconds.
    float at(double now, float halfLife) const
    {
        if (!(value > 0.0f) || now <= time)
            return value;
        return value * std::pow(0.5f, static_cast<float>(now - time) / (halfLife > 0.01f ? halfLife : 0.01f));
    }
    void add(float amount, double now, float halfLife)
    {
        value = clamp01(at(now, halfLife) + amount);
        time = now;
    }
};

// A round that passes close presses more than one further away; a hit presses most.
inline float shotPressure(float miss, bool hit) { return hit ? 0.45f : 0.18f * curve(miss, 10.0f, 0.5f); }

// ---- shells

// Seconds a soldier stays flat after a burst `away` metres off; 0 = it was too far to matter.
inline float diveTime(float away, float blastRadius, float range, float longest)
{
    const float reach = range > blastRadius * 2.0f ? range : blastRadius * 2.0f;
    if (away >= reach)
        return 0.0f;
    return longest * (0.45f + 0.55f * curve(away, reach, 0.0f));
}

// ---- postures

enum Posture { Standing, Crouching, Prone };

inline const char* postureName(int posture)
{
    return posture == Prone ? "prone" : posture == Crouching ? "crouched" : posture == Standing ? "standing" : "free";
}

struct PostureRules
{
    float dangerRange = 150.0f;             // a threat further away does not change how one walks
    float crawlMetres = 7.0f;               // crawls the last metres at most
    float crawlPressure = 0.55f;
    float proneRange = 35.0f;               // lies down in the open when the threat is further than this
    float watchCrouchAfter = 1.5f;          // seconds still before crouching with no threat around
};

struct PostureInput
{
    bool moving = false;
    float threat = -1.0f;                   // metres to the nearest one, < 0 = none known
    bool hiddenCrouched = false;            // from every known threat
    bool hiddenProne = false;
    bool hiddenStanding = false;
    bool hiding = false;                    // wants to be out of sight rather than to look
    float pressure = 0.0f;
    float toGo = 0.0f;                      // metres left
    float still = 0.0f;                     // seconds without moving
};

inline Posture posture(const PostureInput& in, const PostureRules& rules)
{
    const bool threatened = in.threat >= 0.0f && in.threat < rules.dangerRange;
    if (in.moving)
    {
        if (!threatened || in.hiddenStanding)
            return Standing;
        if (in.pressure > rules.crawlPressure && in.toGo < rules.crawlMetres && in.threat > 15.0f
            && (in.hiddenProne || !in.hiddenCrouched))
            return Prone;
        if (in.hiddenCrouched && in.toGo < 25.0f)
            return Crouching;
        return Standing;                    // in the open: cross it fast
    }
    if (!threatened)
        return in.still > rules.watchCrouchAfter ? Crouching : Standing;
    if (in.hiding)
        return in.hiddenCrouched && in.pressure < 0.85f ? Crouching : Prone;
    if (!in.hiddenCrouched && in.threat > rules.proneRange && (in.pressure > 0.25f || in.still > 4.0f))
        return Prone;                       // nothing to hide behind
    return Crouching;
}

// Whether to run: in the open under threat, or a long way with nothing around.
inline bool sprints(const PostureInput& in, const PostureRules& rules, Posture chosen)
{
    if (!in.moving || chosen != Standing)
        return false;
    const bool threatened = in.threat >= 0.0f && in.threat < rules.dangerRange;
    return threatened ? !in.hiddenStanding || in.pressure > 0.2f : in.toGo > 40.0f;
}

// ---- tactical points

enum Purpose { PurposeRefuge, PurposeBound, PurposeHold, PurposeFire };

struct Spot
{
    float way = 0.0f;                       // metres to walk there
    float advance = 0.0f;                   // metres gained towards the objective (negative: lost)
    float wanted = 0.0f;                    // metres one wanted to gain
    bool hidesCrouched = false;             // from every threat that matters
    bool hidesProne = false;
    bool view = false;                      // standing up there, the threat (or the sector) is in sight
    bool solid = false;                     // something stands within a step on the threat's side
    float threat = 60.0f;                   // metres to the nearest threat
    float mate = 100.0f;                    // metres to the nearest place a comrade has taken
    float exposedWay = 0.0f;                // 0..1 of the way in the threats' sight
    float height = 0.0f;                    // metres above the threat
};

// How good a place is for a purpose, 0..1; 0 = useless.
inline float spotScore(const Spot& spot, Purpose purpose)
{
    if (spot.mate < 2.0f || spot.threat < 6.0f)
        return 0.0f;
    const float hides = spot.hidesCrouched ? 1.0f : spot.hidesProne ? 0.55f : 0.12f;
    const float spacing = 0.6f + 0.4f * curve(spot.mate, 2.0f, 6.0f);
    // What counts is the metres in sight: ten are a dash, thirty are a death.
    const float open = spot.way * clamp01(spot.exposedWay);
    const float covered = (1.0f - 0.5f * clamp01(spot.exposedWay)) * (0.1f + 0.9f * curve(open, 26.0f, 9.0f));
    const float solid = spot.solid ? 1.0f : 0.75f;
    if (purpose == PurposeRefuge)
    {
        if (!spot.hidesProne && !spot.hidesCrouched)
            return 0.0f;
        const float near = curve(spot.way, 35.0f, 2.0f);
        const float s[] = {hides, near, spacing, covered, solid};
        return together(s);
    }
    if (purpose == PurposeBound)
    {
        const float wanted = spot.wanted > 4.0f ? spot.wanted : 4.0f;
        if (spot.advance < wanted * 0.25f)
            return 0.0f;
        const float gain = spot.advance <= wanted ? 0.4f + 0.6f * curve(spot.advance, 0.0f, wanted)
                                                  : 1.0f - 0.5f * curve(spot.advance, wanted, wanted * 2.0f);
        const float detour = curve(spot.way, wanted * 3.0f + 10.0f, wanted);
        const float s[] = {hides, gain, 0.3f + 0.7f * detour, spacing, covered, solid, spot.view ? 1.0f : 0.8f};
        return together(s);
    }
    // To hold or to shoot from: it must see, and the closer the better.
    const float near = 0.35f + 0.65f * curve(spot.way, purpose == PurposeFire ? 30.0f : 45.0f, 3.0f);
    const float high = 0.8f + 0.2f * curve(spot.height, 0.0f, 6.0f);
    const float s[] = {hides, spot.view ? 1.0f : 0.25f, near, spacing, high, solid};
    return together(s);
}

// ---- noticing: an enemy in a clear line is seen sooner or later, and the less he shows the later

// A number in 0..1 that stays the same for the same arguments: chances one can replay.
inline float chance(unsigned int a, unsigned int b, unsigned int c)
{
    unsigned int h = a * 2654435761u ^ (b + 0x9E3779B9u) * 2246822519u ^ (c + 0x7F4A7C15u) * 3266489917u;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return (h % 10000u) / 10000.0f;
}

// Chance to notice him during one look, `range` being where that becomes hard.
inline float noticeChance(float distance, float range)
{
    return range > 0.0f ? curve(distance, range * 1.4f, range * 0.5f) : 0.0f;
}

// ---- the squad: one element moves, the other covers

struct BoundRules
{
    float arrivedShare = 0.6f;              // of the movers, before the others go
    float shortest = 2.0f;                  // seconds
    float longest = 14.0f;
};

// Even members in element 0, odd ones in element 1; a lone soldier is always in the one that moves.
inline int elementOf(int rank, int count) { return count < 2 ? 0 : rank & 1; }

// Whether the other element's turn has come.
inline bool boundOver(int movers, int arrived, double elapsed, const BoundRules& rules)
{
    if (movers <= 0 || elapsed > rules.longest)
        return true;
    return elapsed >= rules.shortest && arrived >= static_cast<int>(std::ceil(movers * rules.arrivedShare - 0.001f));
}

// The direction member `rank` of `count` watches: the threat first, then spread to both sides of it.
inline float sectorAngle(int rank, int count, float threatAngle, bool around)
{
    if (rank <= 0 || count < 2)
        return threatAngle;
    const float pi = 3.14159265f;
    const float step = around ? 2.0f * pi / count : (count > 5 ? pi * 0.8f : pi * 0.5f) / count;
    const int turns = (rank + 1) / 2;
    return threatAngle + (rank & 1 ? 1.0f : -1.0f) * step * turns;
}

// The point `metres` along a route, and the way that is left from the point of the route nearest to `at`.
inline float routeLength(const std::vector<Vec3>& route)
{
    float length = 0.0f;
    for (std::size_t i = 1; i < route.size(); ++i)
        length += flat(route[i - 1], route[i]);
    return length;
}

inline Vec3 routeAt(const std::vector<Vec3>& route, float metres)
{
    const Vec3 zero = {0.0f, 0.0f, 0.0f};
    if (route.empty())
        return zero;
    for (std::size_t i = 1; i < route.size(); ++i)
    {
        const float leg = flat(route[i - 1], route[i]);
        if (metres <= leg && leg > 0.0f)
        {
            const float share = metres < 0.0f ? 0.0f : metres / leg;
            const Vec3 point = {route[i - 1].x + (route[i].x - route[i - 1].x) * share,
                                route[i - 1].y + (route[i].y - route[i - 1].y) * share,
                                route[i - 1].z + (route[i].z - route[i - 1].z) * share};
            return point;
        }
        metres -= leg;
    }
    return route.back();
}

// Metres along the route of its point nearest to `at`.
inline float routeProgress(const std::vector<Vec3>& route, const Vec3& at)
{
    float done = 0.0f, best = 0.0f, bestAway = 1e9f;
    for (std::size_t i = 1; i < route.size(); ++i)
    {
        const float dx = route[i].x - route[i - 1].x, dz = route[i].z - route[i - 1].z;
        const float lengthSqr = dx * dx + dz * dz;
        const float share =
            lengthSqr > 0.0f ? clamp01(((at.x - route[i - 1].x) * dx + (at.z - route[i - 1].z) * dz) / lengthSqr) : 0.0f;
        const float x = route[i - 1].x + dx * share - at.x, z = route[i - 1].z + dz * share - at.z;
        const float away = std::sqrt(x * x + z * z);
        const float leg = std::sqrt(lengthSqr);
        if (away < bestAway)
        {
            bestAway = away;
            best = done + leg * share;
        }
        done += leg;
    }
    return best;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
