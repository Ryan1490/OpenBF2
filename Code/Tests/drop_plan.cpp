// Men out of the sky: Game/Command/DropPlan.h, docs/command-assets.md
#include "../BF2/Game/Command/DropPlan.h"

#include <cstdio>
#include <vector>

using namespace dice::hfe::command::drop;

static int s_failed = 0;
#define CHECK(what) do { if (!(what)) { std::printf("line %d: %s\n", __LINE__, #what); ++s_failed; } } while (0)
static bool near(float a, float b, float room = 0.01f) { return std::fabs(a - b) < room; }

int main()
{
    CHECK(near(ahead(200.0f, kGlide), 291.0f) && ahead(5.0f, kGlide) == 0.0f && ahead(200.0f, 0.0f) == 0.0f);

    CHECK(wayIn(90.0f, 0) == 90.0f && wayIn(90.0f, 1) == 120.0f && wayIn(90.0f, 2) == 60.0f && wayIn(90.0f, 3) == 150.0f && wayIn(90.0f, 11) == 270.0f);
    std::vector<bool> seen(kWays, false);                       // each of the twelve once
    for (int i = 0; i < kWays; ++i)
        seen[static_cast<int>(std::floor(wayIn(0.0f, i) / 30.0f + 0.5f) + 12) % 12] = true;
    for (int i = 0; i < kWays; ++i)
        CHECK(seen[i]);

    // He looks east (90) and comes down at 100/50: he jumps west of it.
    const Jump jump = jumpTo(100.0f, 50.0f, 106.0f, 1.6f, 90.0f);
    CHECK(near(jump.x, -60.0f) && near(jump.z, 50.0f) && jump.height == 106.0f && jump.way == 90.0f);
    const Jump north = jumpTo(0.0f, 0.0f, 106.0f, 1.0f, 0.0f);
    CHECK(near(north.x, 0.0f) && near(north.z, -100.0f));
    const Jump straight = jumpTo(3.0f, 4.0f, 109.0f, 0.0f, 77.0f);           // one that does not carry him
    CHECK(near(straight.x, 3.0f) && near(straight.z, 4.0f));

    Jump found;
    CHECK(plan(0.0f, 0.0f, 200.0f, 1.6f, 45.0f, [](const Jump&) { return true; }, found) && found.way == 45.0f && found.height == 200.0f);
    CHECK(plan(0.0f, 0.0f, 200.0f, 1.6f, 45.0f, [](const Jump& one) { return one.way != 45.0f; }, found) && found.way == 75.0f);
    CHECK(plan(0.0f, 0.0f, 200.0f, 1.6f, 45.0f, [](const Jump& one) { return one.height < 150.0f; }, found) && found.height == 100.0f && found.way == 45.0f
          && near(std::hypot(found.x, found.z), 150.4f, 0.1f));
    int asked = 0;
    CHECK(!plan(0.0f, 0.0f, 200.0f, 1.6f, 45.0f, [&asked](const Jump&) { ++asked; return false; }, found) && asked == 3 * kWays);      // 200, 100, 50
    CHECK(!plan(0.0f, 0.0f, 30.0f, 1.6f, 45.0f, [](const Jump&) { return true; }, found));          // too low to open it
    std::printf(s_failed ? "%d failed\n" : "drop_plan: all well\n", s_failed);
    return s_failed ? 1 : 0;
}
