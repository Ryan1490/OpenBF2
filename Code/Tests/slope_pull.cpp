// [CHOSEN, not recovered] docs/retail-fixes.md: A vehicle keeps its place on a slope.
#undef NDEBUG                   // these checks are asserts, also in an optimized build
#include "../BF2/Physics/SlopePull.h"

#include <cassert>
#include <cmath>
#include <cstdio>

using namespace dice::hfe::world;

namespace {

const float kGravity = -9.82f;

// What is left of the speed down the slope after ten seconds: grip answers what it expects, gravity gives what it gives.
float left(float modifier, float expected, float degrees)
{
    const float along = std::sin(degrees * 3.14159265f / 180.0f);
    float speed = 0.0f;
    for (int i = 0; i < 300; ++i)
        speed += -(speed + slopePull(kGravity, expected) * along) + kGravity * modifier * along / 30.0f;
    return std::fabs(speed);
}

} // namespace

int main()
{
    const float modifiers[] = {1.0f, 1.45f, 1.5f, 1.55f, 1.6f, 1.75f};
    for (float modifier : modifiers)
        for (float degrees = 2.0f; degrees < 40.0f; degrees += 2.0f)
            assert(left(modifier, modifier, degrees) < 1e-5f);
    // As shipped: a tank of 1.55 creeps by 6 cm/s on 20 degrees.
    assert(std::fabs(left(1.55f, 1.0f, 20.0f) - 0.0616f) < 0.001f);
    // Nothing changes for what has no modifier.
    assert(slopePull(kGravity, 1.0f) == kGravity / 30.0f);
    assert(slopeHold(kGravity, 1.0f, 0.8f) == 0.0f && slopeStand(1.0f, 0.8f, 0.0f) == 1.0f);
    // Level ground neither, and it is what the slope pulls on top of the plain gravity: 30 degrees, 1.55.
    assert(slopeHold(kGravity, 1.55f, 1.0f) == 0.0f && slopeStand(1.55f, 1.0f, 0.0f) == 1.0f);
    const float level = std::cos(30.0f * 3.14159265f / 180.0f);
    assert(std::fabs(slopeHold(kGravity, 1.55f, level) - 9.82f * 0.55f * 0.5f / 30.0f) < 1e-5f);
    // Wheels: only while it stands.
    assert(std::fabs(slopeStand(1.55f, level, 0.0f) - 1.275f) < 1e-4f && slopeStand(1.55f, level, -1.5f) == 1.0f);
    assert(slopeHold(kGravity, 1.55f, -0.5f) == 0.0f && slopeHold(kGravity, 1.55f, 1.001f) == 0.0f);
    std::puts("Slope pull OK: holds with its own gravity, 1 is as shipped");
    return 0;
}
