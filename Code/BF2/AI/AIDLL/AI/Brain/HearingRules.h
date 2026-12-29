#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md, "What they hear": how far a noise reaches a bot, where he believes it to come from, and
// what he makes of it. No engine calls: Code/Tests/bot_hearing.cpp.

#include <algorithm>
#include <cmath>
#include <vector>

#include "BrainRules.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

// What stands between a noise and him.
struct Ears
{
    float cover = 0.0f;                     // how much of what there is to hear the weather covers, 0..1
    bool fires = false;                     // his own gun has just gone off
    bool aboard = false;                    // an engine under him
    bool rings = false;                     // a flash went off beside him
    float pace = 0.0f;                      // his own steps: 0 he stands .. 1 he runs
    float perception = 1.0f;                // of his level
};

// The share of what a noise carries on a quiet day at which he still hears it.
inline float earshot(const Ears& ears)
{
    float share = 1.0f - 0.65f * clamp01(ears.cover);
    share *= ears.fires ? 0.35f : 1.0f - 0.35f * clamp01(ears.pace);
    share *= ears.aboard ? 0.5f : 1.0f;
    share *= ears.rings ? 0.15f : 1.0f;
    return share * (0.5f + 0.5f * clamp01(ears.perception));
}

// Metres his idea of the place may be off: little for one at hand, much for one at the end of what he hears.
inline float offBy(float away, float carries)
{
    return std::max(1.0f, away * (0.08f + 0.22f * (carries > 0.0f ? clamp01(away / carries) : 1.0f)));
}

// Where he believes it to be. The same for as long as `turn` is, another idea for each who hears it.
inline Vec3 believed(const Vec3& at, const Vec3& place, float off, unsigned int who, unsigned int what, unsigned int turn)
{
    const float away = flat(at, place);
    const float x = away > 0.1f ? (place.x - at.x) / away : 1.0f, z = away > 0.1f ? (place.z - at.z) / away : 0.0f;
    const float aside = off * (2.0f * chance(who, what, turn * 2 + 41) - 1.0f), along = off * (2.0f * chance(who, what, turn * 2 + 42) - 1.0f);
    const Vec3 guess = {place.x + x * along - z * aside, place.y, place.z + z * along + x * aside};
    return guess;
}

// Rounds came in, and no shot was to be heard: the way they came from he knows, from how far he does not.
inline Vec3 whence(const Vec3& at, const Vec3& from, unsigned int who, unsigned int what, unsigned int turn)
{
    const float away = flat(at, from), to = std::atan2(from.z - at.z, from.x - at.x) + 0.25f * (2.0f * chance(who, what, turn * 2 + 43) - 1.0f);
    const float metres = away * (0.45f + 1.0f * chance(who, what, turn * 2 + 44));
    const Vec3 guess = {at.x + std::cos(to) * metres, from.y, at.z + std::sin(to) * metres};
    return guess;
}

// Metres from which one hears the shot of a gun fired at him. What a mod gives a weapon (`carries`, 50 when it says nothing) is from how
// far others come to look: a rifle is heard much further than that, one with a silencer (30 m and less) is not.
inline float reportCarries(float carries) { return carries * carries * carries / 900.0f; }

enum Noise { NoiseSteps, NoiseShot, NoiseEngine, NoiseRadar, kNoises };

inline const char* noiseName(int noise)
{
    static const char* const names[kNoises] = {"steps", "shots", "an engine", "an echo"};
    return noise >= 0 && noise < kNoises ? names[noise] : "?";
}

struct Heard
{
    Noise what = NoiseSteps;
    float away = 0.0f;                      // metres, as he believes
    double since = 0.0, last = 0.0;         // first and last heard
};

// Whether he looks that way: as long as it is near, else when it begins and now and then while it goes on.
inline bool drawsEyes(const Heard& noise, double time, float near)
{
    if (time - noise.last > 3.0)
        return false;
    return (noise.away < near && noise.what != NoiseRadar) || std::fmod(std::max(time - noise.since, 0.0), 9.0) < 2.2;
}

// Which of them he looks to, -1: none. A near one at once, for as long as it lasts; those far off, however many, one look every few seconds.
struct Attention { unsigned int key = 0; double until = -1.0, rests = -1.0; };
inline int attends(const std::vector<Heard>& noises, const std::vector<unsigned int>& keys, double time, float near, unsigned int who, Attention& mind)
{
    int best = -1, held = -1;
    float worth = 0.0f;
    for (std::size_t i = 0; i < noises.size(); ++i)
    {
        const Heard& noise = noises[i];
        if (time - noise.last < 3.0 && keys[i] == mind.key)
            held = static_cast<int>(i);
        if (!drawsEyes(noise, time, near))
            continue;
        const float kind = noise.what == NoiseSteps ? 1.6f : noise.what == NoiseShot ? 1.2f : 0.7f, his = kind / (noise.away + 6.0f);
        if (his > worth)
        {
            worth = his;
            best = static_cast<int>(i);
        }
    }
    if (best >= 0 && noises[best].away < near && noises[best].what != NoiseRadar)
        return best;
    if (time < mind.until)
        return held;
    if (best < 0 || time < mind.rests)
        return -1;
    mind.key = keys[best];
    mind.until = time + 1.4;
    mind.rests = mind.until + 4.0 + 4.0 * chance(who, static_cast<unsigned int>(time), 47);
    return best;
}

// Whether he stops and turns round for it: somebody is close by, where he does not look (`aside`: radians off that way).
inline bool startles(const Heard& noise, float aside, double time, double lastTime, float near)
{
    return (noise.what == NoiseSteps || noise.what == NoiseShot) && noise.away < near * 0.7f && time - noise.last < 0.7
           && std::fabs(aside) > 1.1f && time - lastTime > 8.0;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
