// [CHOSEN, not recovered] docs/accessories.md, "Lasers and lamps": Game/Kits/RayMath. No game data.
#include "../BF2/Game/Kits/RayMath.h"

#include <cmath>
#include <cstdio>

using namespace dice::hfe::kits::raymath;

static int failures = 0;

static void check(bool right, const char* what)
{
    if (right)
        return;
    std::printf("FAILED: %s\n", what);
    ++failures;
}

// The barrel that many degrees to the right and up, for `seconds`; where the laser goes then, in degrees.
struct Aim { float right, up; };
static Aim held(Rest& rest, float right, float up, float seconds, bool holds = true, float shakes = 0.0f)
{
    static float s_time = 0.0f;
    Aim aim = { 0.0f, 0.0f };
    for (float passed = 0.0f; passed < seconds; passed += 0.01f)
    {
        s_time += 0.01f;
        const float side = (right + shakes * std::sin(12.0f * s_time)) / 57.29578f, high = up / 57.29578f;
        const float ahead[3] = { std::sin(side) * std::cos(high), std::sin(high), std::cos(side) * std::cos(high) };
        float way[3];
        rest.follow(ahead, 0.01f, holds, way);
        aim.right = std::atan2(way[0], way[2]) * 57.29578f;
        aim.up = std::asin(way[1]) * 57.29578f;
    }
    return aim;
}
static bool near(const Aim& aim, float right, float up, float least = 0.05f) { return std::fabs(aim.right - right) < least && std::fabs(aim.up - up) < least; }

int main()
{
    // a rifle at the hip: its barrel points two degrees to the left of the middle and one below it
    Rest rest;
    check(near(held(rest, -2.0f, -1.0f, 0.05f), 0.0f, 0.0f), "straight ahead before anything is known");
    check(near(held(rest, -2.0f, -1.0f, 1.0f), 0.0f, 0.0f), "held still it points where bullets go");
    check(near(held(rest, 1.0f, -1.0f, 0.02f), 3.0f, 0.0f), "pushed to the side it goes there");
    held(rest, -2.0f, -1.0f, 1.0f);
    check(near(held(rest, 23.0f, -31.0f, 3.0f, false), 25.0f, -30.0f), "a new magazine: it points away for as long as that takes");
    check(near(held(rest, -2.0f, -1.0f, 0.02f), 0.0f, 0.0f), "and back at once");
    held(rest, -2.0f, -1.0f, 6.0f, true, 1.5f);
    check(near(held(rest, -2.0f, -1.0f, 0.02f), 0.0f, 0.0f, 0.3f), "his steps do not move the middle");
    check(near(held(rest, -4.0f, -1.0f, 3.0f), 0.0f, 0.0f), "held in another way it settles there");
    Rest other;
    const float none[3] = { 0.0f, 0.0f, 1.0f };
    float way[3];
    other.follow(none, 0.0f, true, way);
    check(way[0] == 0.0f && way[2] == 1.0f, "no time has passed");

    // a lamp of forty metres
    const Spot wall = spotOf(0.5f, 40.0f, 36.0f), room = spotOf(6.0f, 40.0f, 36.0f), yard = spotOf(30.0f, 40.0f, 36.0f);
    check(wall.before < 0.25f && wall.range >= 1.0f && wall.strength > 0.99f, "close to a wall");
    check(room.before > wall.before && room.before < 6.0f && room.range > room.before && room.strength > 0.9f, "across a room");
    check(yard.range > room.range && yard.range <= 18.0f && yard.strength < 0.3f && yard.strength > 0.0f, "wide and weak at the end");
    check(spotOf(40.0f, 40.0f, 36.0f).strength == 0.0f && spotOf(3.0f, 0.0f, 36.0f).strength == 0.0f, "nothing beyond it");

    check(glare(1.0f, 36.0f) == 1.0f && glare(0.96f, 36.0f) == 1.0f, "in its light one looks into it");
    check(glare(0.7f, 36.0f) < 0.1f && glare(0.7f, 36.0f) > 0.0f && glare(-0.1f, 36.0f) == 0.0f && glare(0.0f, 36.0f) == 0.0f, "from the side it is weak, and from behind it is not seen");
    check(dotSize(0.0f) > 0.0f && dotSize(100.0f) > 5.0f * dotSize(5.0f) && dotSize(100.0f) < 0.1f, "a dot grows with the distance");

    std::printf("weapon rays: %s\n", failures ? "FAILED" : "all checks passed");
    return failures ? 1 : 0;
}
