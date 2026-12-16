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

static void testMissAxes()
{
    // Fired along +z; the projectile passes 2 m above and 3 m to the right of the target.
    fl::V3 fire = {0.0f, 0.0f, 50.0f}, rel = {3.0f, 2.0f, 0.0f}, still = {0.0f, 0.0f, 0.0f};
    fl::Miss m = fl::missAxes(rel, fire, still);
    check(near(m.up, 2.0f) && near(m.right, 3.0f) && near(m.lead, 0.0f), "above and right, no lead on a still target");
    // Same miss on a target crossing to the left (-x): the shot passed behind it.
    fl::V3 left = {-20.0f, 0.0f, 0.0f};
    m = fl::missAxes(rel, fire, left);
    check(near(m.lead, -3.0f), "behind a target crossing to the left");
    // Fired straight down: the right axis falls back to world x, up to the shot's own frame.
    fl::V3 down = {0.0f, -10.0f, 0.0f}, side = {1.0f, 0.0f, 0.0f};
    m = fl::missAxes(side, down, still);
    check(near(m.right * m.right + m.up * m.up, 1.0f), "vertical shot: the miss is kept");
    // Slow targets give no lead (below 1 m/s).
    fl::V3 crawl = {0.5f, 0.0f, 0.0f};
    check(near(fl::missAxes(rel, fire, crawl).lead, 0.0f), "slow target: no lead");
}

static void testParasite()
{
    check(fl::aimedShot(50.0f) && fl::aimedShot(12.0f), "rockets and grenades kept");
    check(!fl::aimedShot(11.0f) && !fl::aimedShot(1.0f), "ammo boxes and casings dropped");
}

int main()
{
    testSegment();
    testMask();
    testCategory();
    testAcceleration();
    testMissAxes();
    testParasite();
    if (g_failures)
    {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("Bot fire log OK: segment, mask, category, acceleration, miss axes, parasites\n");
    return 0;
}
