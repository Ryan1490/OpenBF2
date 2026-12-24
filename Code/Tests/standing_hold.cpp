// [CHOSEN, not recovered] docs/retail-fixes.md: A vehicle keeps its place on a slope.
// cl /std:c++14 /permissive /EHsc standing_hold.cpp && standing_hold
#undef NDEBUG                   // these checks are asserts, also in an optimized build
#include "../BF2/Physics/StandingHold.h"

#include <cassert>
#include <cstdio>
#include <limits>

using dice::hfe::Vec3;
using dice::hfe::world::StandingHold;

namespace {

const float kStep = 1.0f / 30.0f, kGravity = -14.73f;

float along(const Vec3& a, float degrees) { const float r = degrees / 57.29578f; return a.y * std::sin(r) + a.z * std::cos(r); }
Vec3 slope(float degrees, float along, float up = 0.0f)
{
    const float r = degrees / 57.29578f;
    return {0.0f, along * std::sin(r) + up * std::cos(r), along * std::cos(r) - up * std::sin(r)};
}
Vec3 plus(const Vec3& a, const Vec3& b, float share = 1.0f) { return {a.x + b.x * share, a.y + b.y * share, a.z + b.z * share}; }

StandingHold wheels(float degrees, float friction, bool blocked = true, const Vec3& ground = Vec3{0.0f, 0.0f, 0.0f})
{
    StandingHold hold;
    for (int i = 0; i < 4; ++i)
        hold.wheel(slope(degrees, 0.0f, 1.0f), ground, friction, blocked);
    return hold;
}

// A vehicle left alone on a slope, step by step: the friction of the shipped wheels, which know the plain gravity and take more or less
// than all of the speed they see, and springs that push along the slope. How fast it goes at the end, uphill above 0.
float after(float seconds, float degrees, float modifier, float gain, float springs, float friction, bool holds, float speed = 0.0f, bool blocked = true, float grips = 2.25f)
{
    Vec3 v = slope(degrees, speed);
    for (int i = 0; i < static_cast<int>(seconds * 30.0f); ++i)
    {
        const float sees = along(v, degrees) + kGravity * kStep * std::sin(degrees / 57.29578f);
        const Vec3 pushes = plus(plus({0.0f, kGravity * modifier, 0.0f}, slope(degrees, springs)), slope(degrees, 0.0f, -kGravity * modifier * std::cos(degrees / 57.29578f)));
        Vec3 rubs = slope(degrees, -gain * sees / kStep);
        const float most = grips * 9.82f * friction * std::cos(degrees / 57.29578f), asks = std::fabs(along(rubs, degrees));
        if (asks > most)
            rubs = slope(degrees, along(rubs, degrees) * most / asks);
        if (holds)
            rubs = plus(rubs, wheels(degrees, friction, blocked).holds(v, pushes, {0.0f, kGravity * (modifier - 1.0f), 0.0f}, rubs, kStep));
        v = plus(plus(v, pushes, kStep), rubs, kStep);
    }
    return along(v, degrees);
}

} // namespace

int main()
{
    // As shipped: a tank of 1.55 creeps down, a jeep of 1.5 a little less.
    assert(std::fabs(after(3.0f, 20.0f, 1.55f, 1.0f, 0.0f, 0.85f, false) + 0.092f) < 0.002f);
    assert(std::fabs(after(3.0f, 15.0f, 1.5f, 1.226f, 0.0f, 0.8f, false) + 0.028f) < 0.002f);

    // Both stand, whatever the slope as far as they grip, whatever the springs push, uphill, downhill or level.
    for (float degrees = 0.0f; degrees < 31.0f; degrees += 2.5f)
        for (float springs = -3.0f; springs < 4.5f; springs += 1.5f)
            for (float gain = 0.6f; gain < 1.5f; gain += 0.2f)
                assert(std::fabs(after(0.2f, degrees, 1.55f, gain, springs, 0.85f, true)) < 1e-4f);

    // A tank that a fall or a hit has set going on 30 degrees: as shipped its blocked tracks let it slide faster and faster, now it stops.
    assert(after(2.0f, 30.0f, 1.55f, 1.0f, 0.0f, 0.85f, false, -0.8f, true, 1.5f) < -1.5f);
    assert(std::fabs(after(2.0f, 30.0f, 1.55f, 1.0f, 0.0f, 0.85f, true, -0.8f, true, 1.5f)) < 1e-4f);
    assert(std::fabs(after(2.0f, 35.0f, 1.55f, 1.0f, 0.0f, 0.85f, true, -0.8f, true, 1.5f)) < 1e-4f);
    // One whose wheels turn is not slowed down by that: it rolls downhill as shipped.
    assert(after(1.0f, 30.0f, 1.5f, 0.1f, 0.0f, 0.8f, true, -1.0f, false) == after(1.0f, 30.0f, 1.5f, 0.1f, 0.0f, 0.8f, false, -1.0f, false));

    // What rolls goes on rolling; what comes to rest does so in a few steps, without a jump back.
    assert(wheels(0.0f, 0.85f).holds({0.0f, 0.0f, 0.31f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, kStep).z == 0.0f);
    assert(wheels(0.0f, 0.85f).holds({0.0f, 0.0f, 0.29f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, kStep).z > -1.0f);
    const float rests = after(0.3f, 0.0f, 1.55f, 0.0f, 0.0f, 0.85f, true, 0.29f);
    assert(rests >= 0.0f && rests < 1e-3f);

    // No more than tracks hold: it slides on 45 degrees, and on what does not grip.
    assert(after(1.0f, 45.0f, 1.55f, 1.0f, 0.0f, 0.85f, true) < -1.0f);
    assert(after(1.0f, 20.0f, 1.55f, 1.0f, 0.0f, 0.2f, true) < -1.0f);

    // On a deck that moves it stands on the deck.
    const Vec3 deck = {3.0f, 0.0f, 1.0f};
    const Vec3 stays = wheels(0.0f, 0.85f, false, deck).holds(deck, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, kStep);
    assert(stays.x == 0.0f && stays.y == 0.0f && stays.z == 0.0f);

    // No wheel on the ground, no normal, no step, nonsense: nothing.
    const float bad = std::numeric_limits<float>::quiet_NaN();
    StandingHold odd;
    assert(!odd.any() && odd.holds({0.0f, 0.0f, 0.1f}, {0.0f, -20.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, kStep).z == 0.0f);
    odd.wheel({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 0.8f, true);
    assert(odd.any() && odd.holds({0.0f, 0.0f, 0.1f}, {0.0f, -20.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, kStep).z == 0.0f);
    const Vec3 speeds[] = {{bad, 0.0f, 0.0f}, {0.0f, 0.0f, 0.1f}};
    for (const Vec3& speed : speeds)
    {
        const Vec3 none = wheels(10.0f, 0.85f).holds(speed, {0.0f, bad, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, kStep);
        assert(none.x == 0.0f && none.y == 0.0f && none.z == 0.0f);
    }
    assert(wheels(10.0f, 0.85f).holds({0.0f, 0.0f, 0.1f}, {0.0f, -20.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 0.0f).z == 0.0f);
    std::puts("Standing hold OK: creeps as shipped without it, stands with it, rolls out, slides where nothing grips, on a deck");
    return 0;
}
