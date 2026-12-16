// [CHOSEN, not recovered] Tests of the bot fire log's pure helpers (Game/GameServer/BotFireLogMath.h).
// Build: cl /EHsc /W4 /std:c++17 bot_fire_log.cpp

#include "../BF2/Game/GameServer/BotFireLogMath.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace fl = dice::hfe::firelog;

static int g_failures = 0;
static void check(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        ++g_failures;
    }
}
static bool near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps; }

static void testSegment()
{
    // Passes through the target between the two samples.
    fl::V3 a = {-10.0f, 0.0f, 0.0f}, b = {10.0f, 0.0f, 0.0f};
    float s = -1.0f;
    check(near(fl::segmentClosest(a, b, s), 0.0f) && near(s, 0.5f), "segment through the target");
    // Passes 3 m aside.
    a = {-10.0f, 3.0f, 0.0f}; b = {10.0f, 3.0f, 0.0f};
    check(near(fl::segmentClosest(a, b, s), 3.0f) && near(s, 0.5f), "segment 3 m aside");
    // Still approaching at the end of the step: the end point.
    a = {-10.0f, 4.0f, 0.0f}; b = {-5.0f, 4.0f, 0.0f};
    check(near(fl::segmentClosest(a, b, s), std::sqrt(41.0f)) && near(s, 1.0f), "approaching: end point");
    // Already going away: the start point.
    a = {5.0f, 0.0f, 0.0f}; b = {9.0f, 0.0f, 0.0f};
    check(near(fl::segmentClosest(a, b, s), 5.0f) && near(s, 0.0f), "going away: start point");
    // No motion.
    a = {1.0f, 2.0f, 2.0f};
    check(near(fl::segmentClosest(a, a, s), 3.0f) && near(s, 0.0f), "no motion");
}

static void testMask()
{
    check(fl::parseMask(0) == 0, "no variable: off");
    check(fl::parseMask("") == 0, "empty: off");
    check(fl::parseMask("0") == 0, "0: off");
    check(fl::parseMask("1") == fl::kAutoController, "1: autoControllers");
    check(fl::parseMask("6") == (fl::kGunner | fl::kSoldier), "6: gunners and soldiers");
    check(fl::parseMask("all") == fl::kAll && fl::parseMask("ALL") == fl::kAll, "all");
    check(fl::parseMask("99") == (99 & fl::kAll), "unknown bits dropped");
    check(fl::parseMask("x") == 0, "garbage: off");
}

static void testCategory()
{
    check(fl::category(true, false, -1) == fl::kAutoController, "autoController first");
    check(fl::category(false, true, -1) == fl::kSoldier, "soldier");
    check(fl::category(false, false, 2) == fl::kPilot, "jet driver: pilot");
    check(fl::category(false, false, 3) == fl::kPilot, "helicopter driver: pilot");
    check(fl::category(false, false, 0) == fl::kGunner, "tank: gunner");
    check(fl::category(false, false, -1) == fl::kGunner, "air gunner seat (not the driver): gunner");
    check(std::string(fl::categoryName(fl::kPilot)) == "pilot", "name");
}

static void testAcceleration()
{
    fl::V3 v0 = {100.0f, 0.0f, 0.0f}, v1 = {100.0f, 10.0f, 0.0f};
    check(near(fl::acceleration(v0, v1, 0.5f), 20.0f), "10 m/s in 0.5 s");
    check(near(fl::acceleration(v0, v1, 0.0f), 0.0f), "no time: 0");
}

int main()
{
    testSegment();
    testMask();
    testCategory();
    testAcceleration();
    if (g_failures)
    {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("Bot fire log OK: segment, mask, category, acceleration\n");
    return 0;
}
