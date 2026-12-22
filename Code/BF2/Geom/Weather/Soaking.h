// [CHOSEN, not recovered] docs/weather.md, "On surfaces": how fast something gets wet and white, and dry again. Plain numbers, so that
// Code/Tests/weather_soaking.cmd can hold it to the same pace at any number of pictures per second.
#pragma once

#include <algorithm>
#include <cmath>

namespace dice { namespace hfe { namespace geom { namespace weatherfx {

struct Soaking
{
    float wet, cover;                   // the water and the snow on it, 0 to 1
    float open;                         // how much sky is over it, 0 to 1: follows the last look at it
};

inline float towards(float value, float goal, double seconds, float up, float down)
{
    const float pace = goal > value ? up : down;
    return goal + (value - goal) * static_cast<float>(std::exp(-seconds / pace));
}

// `rain` and `snow` as the weather has them, `sky`: 1 in the open, 0 under a roof.
inline void soakFor(Soaking& one, float sky, float rain, float snow, double seconds)
{
    const float wet = std::min(1.0f, rain * 2.2f) * sky;
    const float cover = std::min(1.0f, snow * 1.6f) * sky;
    const float before = one.cover;
    one.open = towards(one.open, sky, seconds, 0.5f, 0.5f);
    one.wet = towards(one.wet, wet, seconds, 14.0f, 55.0f);
    one.cover = towards(one.cover, cover, seconds, 40.0f, 35.0f);
    if (one.cover < before)             // melted
        one.wet = std::min(1.0f, one.wet + 0.7f * (before - one.cover));
    // The last of it goes at once. Only the last: at 100 pictures per second the first of it, and what melts, is as little.
    if (one.cover < 0.002f && cover <= 0.0f)
        one.cover = 0.0f;
    if (one.wet < 0.002f && wet <= 0.0f && one.cover <= 0.0f)
        one.wet = 0.0f;
}

} } } } // namespace dice::hfe::geom::weatherfx
