#pragma once
// [CHOSEN, not recovered] docs/command-assets.md, "What flies about a place and shoots". Where it is: the same for the server, which shoots from there, and for a computer that
// looks from there. It turns to the left, for its guns are on that side. Numbers alone, without the engine: Code/Tests/ship_orbit.cpp.

#include <cmath>

namespace dice {
namespace hfe {
namespace command {
namespace orbit {

const float kTurn = 6.28318531f;
const float kReach = 0.7f;                          // of the way from the middle to where it flies: as far out it can shoot

// The middle, metres above the ground there and away from it, metres a second, and where it begins: a part of a whole turn, clockwise from north.
struct Orbit { float x = 0.0f, z = 0.0f, high = 250.0f, wide = 600.0f, speed = 70.0f, begins = 0.0f; };
// `way`: where its nose points, degrees, clockwise from north; `turn`: as `begins`.
struct Place { float x = 0.0f, z = 0.0f, way = 0.0f, turn = 0.0f; };

inline float whole(float turn) { return turn - std::floor(turn); }

inline Place placeAt(const Orbit& on, float seconds)
{
    Place now;
    now.turn = whole(on.begins - on.speed * seconds / (kTurn * (on.wide > 1.0f ? on.wide : 1.0f)));
    now.x = on.x + on.wide * std::sin(kTurn * now.turn);
    now.z = on.z + on.wide * std::cos(kTurn * now.turn);
    now.way = 360.0f * whole(now.turn - 0.25f);
    return now;
}

// Where it begins when it comes from there.
inline float beginsFrom(float x, float z, float fromX, float fromZ)
{
    return std::hypot(fromX - x, fromZ - z) > 1.0f ? whole(std::atan2(fromX - x, fromZ - z) / kTurn) : 0.0f;
}

// Degrees that it must turn to look there instead: -180 to 180.
inline float turnTo(float way, float wanted)
{
    const float by = wanted - way;
    return by - 360.0f * std::floor(by / 360.0f + 0.5f);
}

} // namespace orbit
} // namespace command
} // namespace hfe
} // namespace dice
