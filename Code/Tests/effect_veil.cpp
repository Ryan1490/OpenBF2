// [CHOSEN, not recovered] docs/effects.md, "What hides".
//   cl /EHsc /O2 /std:c++14 effect_veil.cpp ..\BF2\Game\Effects\EffectVeil.cpp
#include "../BF2/Game/Effects/EffectVeil.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>

using namespace dice::hfe::effects;

static int s_failures = 0;
static void check(bool good, const std::string& what)
{
    if (!good) { ++s_failures; std::printf("FAILED: %s\n", what.c_str()); }
}
static std::string number(float v) { char t[32]; std::sprintf(t, "%.2f", v); return t; }

static float through(const Veil& veil, float seconds, float height)        // from 30 m on one side to 30 m on the other
{
    const float a[3] = { -30.0f, height, 0.0f }, b[3] = { 30.0f, height, 0.0f };
    float sum = 0.0f;
    for (std::size_t i = 0; i < veil.parts.size(); ++i) { const Puff p = veil.puff(i, seconds); if (p.depth > 0.0f) sum += depthAlong(a, b, p.at, p.radius, p.depth); }
    return sum;
}

int main()
{
    // Dust that a bomb throws up: 60 cards of 4 m within a fifth of a second, that rise at 12 m/s and are gone after four.
    Cards dust;
    dust.frequency = 300.0f; dust.time = 0.2f; dust.life = 4.0f; dust.size = 5.0f; dust.speed = 14.0f; dust.lessSpeed = 8.0f; dust.brake = 0.15f; dust.pull = -1.0f;
    dust.aside[0] = dust.aside[2] = 60.0f; dust.wide[0] = dust.wide[2] = 1.5f; dust.wind = 1.0f;
    const float grows[4] = { 0.0f, -0.6f, 1.3f, 0.3f }, fades[4] = { 0.0f, 0.0f, -1.0f, 1.0f };
    for (int k = 0; k < 4; ++k) { dust.sizes[k] = grows[k]; dust.covers[k] = fades[k]; }
    const auto begun = std::chrono::steady_clock::now();
    const Veil bomb = veilOf(std::vector<Cards>(1, dust), 5.0f, false);
    const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count();
    check(!bomb.none() && through(bomb, 0.6f, 1.5f) > 2.3f, "nobody sees through the dust of a bomb: " + number(bomb.none() ? 0 : through(bomb, 0.6f, 1.5f)));
    check(through(bomb, 3.8f, 1.5f) < 0.9f && bomb.lasts() < 5.0f, "it thins out: " + number(through(bomb, 3.8f, 1.5f)) + ", gone after " + number(bomb.lasts()));
    const float away[3] = { -30.0f, 1.5f, 14.0f }, there[3] = { 30.0f, 1.5f, 14.0f };
    const Puff  one = bomb.puff(0, 0.6f);
    check(depthAlong(away, there, one.at, one.radius, one.depth) == 0.0f, "beside it one sees all of it");
    check(one.at[1] > 0.5f && one.radius > 2.0f && one.radius < 12.0f, "a ball over the ground: " + number(one.at[1]) + " up, " + number(one.radius) + " wide");
    check(bomb.puff(0, 3.0f).blown > 0.8f, "the wind takes it along: " + number(bomb.puff(0, 3.0f).blown));
    // Ten times as many hide longer, a few none at all.
    Cards more = dust, few = dust; more.frequency *= 10.0f; few.frequency = 10.0f; few.size = 0.5f;
    check(through(veilOf(std::vector<Cards>(1, more), 5.0f, false), 0.6f, 1.5f) > 5.0f * through(bomb, 0.6f, 1.5f), "ten times as much is ten times as deep");
    check(veilOf(std::vector<Cards>(1, few), 5.0f, false).none(), "two scraps hide nobody");
    // The same in one burst; and the same again on another computer.
    Cards burst = dust; burst.frequency = 0.0f; burst.bursts = 1; burst.burst[0].at = 0.0f; burst.burst[0].many = 60.0f;
    const Veil thrown = veilOf(std::vector<Cards>(1, burst), 5.0f, false);
    check(std::fabs(through(thrown, 0.6f, 1.5f) - through(bomb, 0.6f, 1.5f)) < 0.35f * through(bomb, 0.6f, 1.5f), "a burst is as deep: " + number(through(thrown, 0.6f, 1.5f)) + ", " + number(through(bomb, 0.6f, 1.5f)));
    check(through(veilOf(std::vector<Cards>(1, dust), 5.0f, false), 0.6f, 1.5f) == through(bomb, 0.6f, 1.5f), "the same every time");
    // A fire that goes on: as deep after ten seconds as after five.
    Cards fire = dust; fire.frequency = 12.0f; fire.time = 0.0f; fire.speed = 3.0f; fire.lessSpeed = 1.0f; fire.pull = 0.5f; fire.aside[0] = fire.aside[2] = 12.0f;
    const Veil column = veilOf(std::vector<Cards>(1, fire), 15.0f, false);
    check(!column.none() && std::fabs(through(column, 10.0f, 3.0f) - through(column, 5.0f, 3.0f)) < 0.3f * through(column, 5.0f, 3.0f) && column.lasts() > 14.0f, "a fire goes on: " + number(through(column, 5.0f, 3.0f)) + ", " + number(through(column, 10.0f, 3.0f)));
    // Out of a wall it falls along -z.
    const Veil wall = veilOf(std::vector<Cards>(1, dust), 5.0f, true);
    check(wall.puff(0, 3.0f).at[2] < -0.5f && wall.puff(0, 3.0f).at[1] > 1.0f, "out of a wall it goes away from it and falls: " + number(wall.puff(0, 3.0f).at[1]) + ", " + number(wall.puff(0, 3.0f).at[2]));
    // A ball of the mod's own.
    const Veil own = veilOf(12.0f, 3.0f, 4.0f);
    check(through(own, 1.5f, 1.5f) > 4.0f && through(own, 6.5f, 1.5f) < 1.2f && through(own, 7.5f, 1.5f) == 0.0f, "12 m, three seconds and four: " + number(through(own, 1.5f, 1.5f)) + ", " + number(through(own, 6.5f, 1.5f)));
    // Half of the way is half of the depth, and nothing before it.
    const float m[3] = { 0.0f, 0.0f, 0.0f }, a[3] = { -9.0f, 0.0f, 0.0f }, b[3] = { 9.0f, 0.0f, 0.0f }, c[3] = { -5.0f, 0.0f, 0.0f };
    check(std::fabs(depthAlong(a, b, m, 4.0f, 3.0f) - 3.0f) < 0.01f && std::fabs(depthAlong(a, m, m, 4.0f, 3.0f) - 1.5f) < 0.01f && depthAlong(a, c, m, 4.0f, 3.0f) == 0.0f, "through its middle, into it, before it");
    std::printf("one source: %.2f ms\n%d failures\n", took, s_failures);
    return s_failures ? 1 : 0;
}
