// [CHOSEN, not recovered] docs/retail-fixes.md: A vehicle keeps its place on a slope.

#ifndef PHYSICS_SLOPEPULL_H
#define PHYSICS_SLOPEPULL_H

#include <cmath>

namespace dice {
namespace hfe {
namespace world {

// The speed that gravity gives a vehicle until the next step, with its own share of gravity: what its wheels have to hold it
// against. Retail takes the plain gravity, whatever the vehicle weighs.
inline float slopePull(float gravity, float gravityModifier)
{
    return gravity * gravityModifier / 30.0f;
}

inline float slopeSine(float normalUp)
{
    return normalUp > 0.0f && normalUp < 1.0f ? std::sqrt(1.0f - normalUp * normalUp) : 0.0f;
}

// What tracks may give on top for that: the most they hold is counted for the plain gravity as well. Nothing on level ground.
inline float slopeHold(float gravity, float gravityModifier, float normalUp)
{
    return gravityModifier > 1.0f ? std::fabs(gravity) * (gravityModifier - 1.0f) / 30.0f * slopeSine(normalUp) : 0.0f;
}

// The same for wheels, as a share of their grip, while the vehicle stands. Driving stays as it is.
inline float slopeStand(float gravityModifier, float normalUp, float speed)
{
    const float moves = std::fabs(speed);
    return gravityModifier > 1.0f && moves < 1.0f ? 1.0f + (gravityModifier - 1.0f) * slopeSine(normalUp) * (1.0f - moves) : 1.0f;
}

} // namespace world
} // namespace hfe
} // namespace dice

#endif // PHYSICS_SLOPEPULL_H
