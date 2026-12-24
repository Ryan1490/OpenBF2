// What flies about a place: Game/Command/Orbit.h, docs/command-assets.md
#include "../BF2/Game/Command/Orbit.h"

#include <cstdio>

using namespace dice::hfe::command::orbit;

static int s_failed = 0;
#define CHECK(what) do { if (!(what)) { std::printf("line %d: %s\n", __LINE__, #what); ++s_failed; } } while (0)
static bool near(float a, float b, float room = 0.05f) { return std::fabs(a - b) < room; }

int main()
{
    Orbit one;
    one.x = 100.0f;
    one.z = -50.0f;
    one.wide = 600.0f;
    one.speed = 70.0f;
    Place now = placeAt(one, 0.0f);
    CHECK(near(now.x, 100.0f) && near(now.z, 550.0f) && near(now.way, 270.0f));     // north of it, and it turns to the left: west
    const float quarter = 0.25f * kTurn * 600.0f / 70.0f;
    now = placeAt(one, quarter);
    CHECK(near(now.x, -500.0f, 0.3f) && near(now.z, -50.0f, 0.3f) && near(now.way, 180.0f, 0.1f) && near(now.turn, 0.75f, 0.001f));
    now = placeAt(one, 4.0f * quarter);
    CHECK(near(now.x, 100.0f, 0.6f) && near(now.z, 550.0f, 0.6f));
    for (float at = 0.0f; at < 300.0f; at += 7.3f)                                  // it goes where its nose points, as fast as it should
    {
        const Place a = placeAt(one, at), b = placeAt(one, at + 0.1f);
        const float way = std::atan2(b.x - a.x, b.z - a.z) * 57.29578f;
        CHECK(std::fabs(turnTo(way, a.way)) < 1.0f && near(std::hypot(b.x - a.x, b.z - a.z), 7.0f, 0.05f) && near(std::hypot(a.x - one.x, a.z - one.z), 600.0f, 0.2f));
    }
    CHECK(near(beginsFrom(0.0f, 0.0f, 10.0f, 0.0f), 0.25f, 0.001f) && near(beginsFrom(0.0f, 0.0f, -10.0f, 0.0f), 0.75f, 0.001f) && beginsFrom(3.0f, 3.0f, 3.0f, 3.0f) == 0.0f);
    one.begins = beginsFrom(100.0f, -50.0f, 900.0f, -50.0f);
    now = placeAt(one, 0.0f);
    CHECK(near(now.x, 700.0f, 0.3f) && near(now.z, -50.0f, 0.3f));
    CHECK(near(turnTo(350.0f, 10.0f), 20.0f) && near(turnTo(10.0f, 350.0f), -20.0f) && near(turnTo(0.0f, 90.0f), 90.0f) && std::fabs(turnTo(0.0f, 180.0f)) > 179.9f);
    one.wide = 0.0f;                                                                // it does not break
    CHECK(placeAt(one, 5.0f).x == placeAt(one, 5.0f).x);
    std::printf(s_failed ? "%d failed\n" : "ship_orbit: all well\n", s_failed);
    return s_failed ? 1 : 0;
}
