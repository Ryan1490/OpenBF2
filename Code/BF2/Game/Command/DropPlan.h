#pragma once
// [CHOSEN, not recovered] docs/command-assets.md, "Men out of the sky". Where they jump so that they come down where they are wanted: whoever hangs under his parachute
// goes ahead as he goes down, whether he steers or not. Numbers alone, without the engine: Code/Tests/drop_plan.cpp.

#include <cmath>

namespace dice {
namespace hfe {
namespace command {
namespace drop {

const float kFree = 6.0f;                           // metres that he falls before it carries him
const float kGlide = 1.5f;                          // metres ahead for each metre down, under the one of the game: 7.2 and 4.8 metres a second, measured
const float kLowest = 40.0f;                        // from less nobody jumps: there is no time to open it
const int   kWays = 12;

// Where he jumps, and the way he looks: degrees, clockwise from north (z).
struct Jump { float x = 0.0f, z = 0.0f, height = 0.0f, way = 0.0f; };

// Metres over the map from where he jumps to where he comes down.
inline float ahead(float height, float glide) { return height > kFree && glide > 0.0f ? (height - kFree) * glide : 0.0f; }

// The ways in, the best first: from home, then from farther and farther to either side of that.
inline float wayIn(float home, int number) { return home + 30.0f * static_cast<float>((number + 1) / 2) * (number % 2 ? 1.0f : -1.0f); }

// To come down at x, z.
inline Jump jumpTo(float x, float z, float height, float glide, float way)
{
    const float metres = ahead(height, glide), turn = way * 0.017453293f;
    Jump jump;
    jump.x = x - metres * std::sin(turn);
    jump.z = z - metres * std::cos(turn);
    jump.height = height;
    jump.way = way;
    return jump;
}

// The first way on which nothing stands; where every one is barred, from half as high, which begins half as far away. False: there is none.
template <class IsFree> bool plan(float x, float z, float height, float glide, float home, IsFree isFree, Jump& jump)
{
    for (float high = height; high >= kLowest; high *= 0.5f)
        for (int i = 0; i < kWays; ++i)
        {
            jump = jumpTo(x, z, high, glide, wayIn(home, i));
            if (isFree(jump))
                return true;
        }
    return false;
}

} // namespace drop
} // namespace command
} // namespace hfe
} // namespace dice
