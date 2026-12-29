// [CHOSEN, not recovered] docs/effects.md, "What hides". Dust and smoke that an explosion throws up hide who is behind them, from a bot as well as from a player. Nobody follows ten thousand
// particles for that: what the lines of an effect say makes a few balls of them, once, that rise, grow and thin out as those do. No engine here: Code/Tests/effect_veil.cpp.
#ifndef GAME_EFFECTS_EFFECTVEIL_H
#define GAME_EFFECTS_EFFECTVEIL_H

#include "../../RendMisc/EffectLines.h"

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace effects {

// One source of particles, as its lines say. A graph is a t^3 + b t^2 + c t + d over the life of a particle, kept between 0 and 1.
struct Cards
{
    enum Shape { Standard, Radial, RadialDirection, Box };
    enum { kBursts = 8 };
    struct Burst { float at, many; };

    float from[3] = { 0.0f, 0.0f, 0.0f };                       // where in the effect it is
    int   shape = Standard;
    float wide[3] = { 0.0f, 0.0f, 0.0f };                       // metres: emitRadius
    float least[3] = { 0.0f, 0.0f, 0.0f }, most[3] = { 0.0f, 0.0f, 0.0f };      // emitRangeX, Y, Z
    float frequency = 32.0f, time = 0.0f, delay = 0.0f;         // born a second; for how long, 0: as long as the effect lasts; from when on
    bool  again = false;
    int   bursts = 0;
    Burst burst[kBursts];
    float life = 4.0f, moreLife = 0.0f;
    float size = 1.0f, moreSize = 0.0f;                         // half of a side of the card
    float ahead[3] = { 0.0f, 1.0f, 0.0f }, aside[3] = { 0.0f, 0.0f, 0.0f };     // emitDirection, randomDirectionAngle in degrees
    float speed = 0.0f, lessSpeed = 0.0f, pull = -9.82f, brake = 0.0f, wind = 0.0f;
    float sizes[4] = { 0.0f, 0.0f, 0.0f, 1.0f }, covers[4] = { 0.0f, 0.0f, 0.0f, 1.0f }, speeds[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    float pulls[4] = { 0.0f, 0.0f, 0.0f, 1.0f }, brakes[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    int   sizePoints = 0, coverPoints = 0;                      // fx.sizeCurve, fx.opacityCurve instead of the graphs
    EffectPoint sizeCurve[EffectLines::kPoints], coverCurve[EffectLines::kPoints];
    float solid = 0.14f;                                        // how deep its picture is over the whole card; a server has no pictures: openbf2.effects.cover says it. This is the mean of those of AIX
    std::string picture;
};

// A ball of dust, thick in the middle and nothing at its edge: 1 - r^2 / radius^2.
struct Puff
{
    float at[3];                    // in the frame of the effect: y is the way it points, out of the ground
    float radius, depth;            // metres; through its middle, where 3 leaves a twentieth of what is behind
    float blown;                    // seconds of the wind that have moved it
};

struct Veil
{
    float each = 0.2f;                                          // seconds from one puff of a part to the next
    std::vector<std::vector<Puff> > parts;
    bool  none() const { return parts.empty(); }
    float lasts() const;
    Puff  puff(std::size_t part, float seconds) const;          // depth 0 before and after
};

// `whole`: seconds that the effect lasts; `level`: it points out of a wall, and falls along -z.
Veil veilOf(const std::vector<Cards>& all, float whole, bool level);
// A ball of the mod's own: so many metres, thick for so long, gone after so many more seconds.
Veil veilOf(float radius, float thick, float thins);

// How deep it is on the way from a to b, with the ball where `middle` says.
float depthAlong(const float a[3], const float b[3], const float middle[3], float radius, float depth);

} // namespace effects
} // namespace hfe
} // namespace dice

#endif // GAME_EFFECTS_EFFECTVEIL_H
