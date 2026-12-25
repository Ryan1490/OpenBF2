#pragma once
// [CHOSEN, not recovered] docs/bot-soldiers.md: how the hook of a grappling rope flies, for whoever has to choose how to throw it.
// The steps are those of GrapplingHookRope (throwRope, applyForces, doPhysics, constrainParticles) with nothing in the way, in the
// plane of the throw. Tested by Code/Tests/rope_flight_rules.cpp.

#include <cmath>
#include <vector>

namespace dice {
namespace hfe {
namespace world {

struct RopeThrow
{
    float length = 14.0f;
    int links = 28;
    float strength = 0.00125f, up = 0.5f, fades = 0.8f;             // of the first push, and what is left of it from link to link
    float strength2 = 0.0012f, up2 = 0.39f, fades2 = 0.98f;         // of the second
    float swing = 1.0f;                                             // seconds he swings it for all of that: with less it only drops
};

struct RopePoint { float away, height; };                           // metres from the hand it leaves

const float kRopeStep = 1.0f / 30.0f;                               // seconds from one point to the next

// `elevation` in degrees. Until it is `lowest` metres under the hand, four seconds at the most.
inline void ropeFlight(const RopeThrow& how, float elevation, float lowest, std::vector<RopePoint>& path)
{
    path.clear();
    if (how.links < 4 || how.links > 400 || !(how.length > 0.0f))
        return;
    struct Particle { float x = 0.0f, y = 0.0f, oldX = 0.0f, oldY = 0.0f, pushX = 0.0f, pushY = 0.0f; };
    std::vector<Particle> all(static_cast<std::size_t>(how.links) + 1);
    const float square = (how.length / how.links) * (how.length / how.links), x = std::cos(elevation * 0.017453293f), y = std::sin(elevation * 0.017453293f);
    const float strengths[2] = {how.strength, how.strength2}, ups[2] = {how.up, how.up2}, fades[2] = {how.fades, how.fades2};
    for (int push = 0; push < 2; ++push)
    {
        float impulse = strengths[push] * 550.0f;
        for (int i = 0; i < static_cast<int>(how.links * 0.8f); ++i)
        {
            impulse *= fades[push];
            all[i].pushX += x * impulse;
            all[i].pushY += (y + std::fabs(y) * ups[push]) * impulse;
        }
    }
    for (int step = 0; step < 120; ++step)
    {
        for (std::size_t i = 0; i < all.size(); ++i)
        {
            Particle& one = all[i];
            const float wasX = one.x, wasY = one.y;
            one.x += one.x - one.oldX + one.pushX;
            one.y += one.y - one.oldY + one.pushY - 0.03f;
            one.oldX = wasX;
            one.oldY = wasY;
            one.pushX = one.pushY = 0.0f;
        }
        for (int pass = 0; pass < 6; ++pass)
            for (std::size_t i = 0; i + 1 < all.size(); ++i)
            {
                Particle &a = all[i], &b = all[i + 1];
                const float dx = b.x - a.x, dy = b.y - a.y, much = 0.5f - square / (dx * dx + dy * dy + square), mine = i ? 1.0f : 0.7f;
                a.x += dx * much * mine;
                a.y += dy * much * mine;
                b.x -= dx * much * (2.0f - mine);
                b.y -= dy * much * (2.0f - mine);
            }
        const RopePoint at = {all[0].x, all[0].y};
        path.push_back(at);
        if (step > 3 && at.height < -lowest)
            break;
    }
}

} // namespace world
} // namespace hfe
} // namespace dice
