// [CHOSEN, not recovered] docs/accessories.md, "Lasers and lamps": Game/Kits/RayMath. No game data.
#include "../BF2/Game/Kits/RayMath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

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

    // others: near ones are asked about often, and for as long as nobody asks the dot stays on what it fell on
    check(goodFor(5.0f) < 0.08f && goodFor(50.0f) > goodFor(5.0f) && goodFor(300.0f) < 1.0f, "for how long an answer is good");
    const float eye[3] = { 0.0f, 1.5f, 0.0f }, ahead[3] = { 0.0f, 0.0f, 1.0f }, aside[3] = { 0.6f, 0.0f, 0.8f }, up[3] = { 0.0f, 1.0f, 0.0f };
    const float wall10[3] = { 0.0f, 1.5f, 10.0f }, faces[3] = { 0.0f, 0.0f, -1.0f }, floor10[3] = { 0.0f, 0.0f, 10.0f };
    const float down[3] = { 0.0f, -0.6f, 0.8f }, lower[3] = { 0.0f, -0.8f, 0.6f };
    check(std::fabs(along(eye, ahead, wall10, faces, 10.0f) - 10.0f) < 1e-4f, "straight on it is where it was");
    check(std::fabs(along(eye, aside, wall10, faces, 10.0f) - 12.5f) < 1e-4f, "to the side the same wall is further away");
    check(std::fabs(along(eye, down, floor10, up, 2.5f) - 2.5f) < 1e-4f && std::fabs(along(eye, lower, floor10, up, 2.5f) - 1.875f) < 1e-4f, "it glides over the ground");
    check(along(eye, ahead, floor10, up, 2.5f) == 2.5f && along(eye, aside, floor10, up, 2.5f) == 2.5f, "past it: how far it went");
    check(along(eye, up, wall10, faces, 10.0f) == 10.0f, "nor along the wall itself");
    const float grazes[3] = { 0.999f, 0.0f, 0.0447f };
    check(along(eye, grazes, wall10, faces, 10.0f) == 10.0f, "nor to where the wall has long ended");

    const float before[3] = { 0.0f, 0.0f, 20.0f }, behind[3] = { 0.0f, 0.0f, -20.0f }, left[3] = { -30.0f, 0.0f, 10.0f }, right[3] = { 30.0f, 0.0f, 10.0f };
    const float leftBehind[3] = { -30.0f, 0.0f, -10.0f }, high[3] = { 0.0f, 30.0f, 10.0f }, edge[3] = { 10.5f, 0.0f, 10.0f };
    check(inPicture(before, before, 1.0f, 0.6f, 0.0f) && !inPicture(behind, behind, 1.0f, 0.6f, 0.0f), "ahead and behind");
    check(inPicture(left, right, 1.0f, 0.6f, 0.0f), "both ends beside the picture, and through it between them");
    check(!inPicture(left, leftBehind, 1.0f, 0.6f, 0.0f) && !inPicture(high, high, 1.0f, 0.6f, 0.0f), "all of it to one side, or above");
    check(inPicture(behind, before, 1.0f, 0.6f, 0.0f), "from behind him past his ear");
    check(!inPicture(edge, edge, 1.0f, 0.6f, 0.0f) && inPicture(edge, edge, 1.0f, 0.6f, 1.0f), "with room around it");

    const std::vector<float> waits = { 0.5f, 3.0f, 1.0f, 9.0f, 0.99f, 2.0f };
    check(nextOnes(waits, 2) == std::vector<std::size_t>({ 3, 1 }) && nextOnes(waits, 9) == std::vector<std::size_t>({ 3, 1, 5, 2 }), "who has waited longest for what he is owed");
    check(nextOnes(std::vector<float>(), 3).empty() && nextOnes(waits, 0).empty(), "nobody");
    // sixty soldiers around him at sixty pictures a second: three questions in each are enough for everybody
    std::vector<float> since(60, 100.0f), longest(60, 0.0f);
    std::size_t asked = 0;
    for (int picture = 0; picture < 600; ++picture)
    {
        std::vector<float> all;
        for (std::size_t i = 0; i < since.size(); ++i)
            all.push_back(since[i] / goodFor(3.0f * static_cast<float>(i)));
        for (const std::size_t i : nextOnes(all, 3))
        {
            since[i] = 0.0f;
            ++asked;
        }
        for (std::size_t i = 0; i < since.size(); ++i)
        {
            since[i] += 1.0f / 60.0f;
            if (picture > 60)
                longest[i] = (std::max)(longest[i], since[i]);
        }
    }
    check(asked <= 1800 && longest[2] < 0.35f && *std::max_element(longest.begin(), longest.end()) < 1.2f, "nobody waits for ever, and near ones wait least");

    std::printf("weapon rays: %s\n", failures ? "FAILED" : "all checks passed");
    return failures ? 1 : 0;
}
