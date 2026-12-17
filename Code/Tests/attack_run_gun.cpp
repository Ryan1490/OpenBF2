// [CHOSEN, not recovered] Tests of AixAttackRunMath.h. Build: cl /EHsc /W4 /std:c++17 attack_run_gun.cpp
#include "../BF2/AI/AIDLL/AI/AIUtils/AixAttackRunMath.h"
#include <cmath>
#include <cstdio>

using dice::hfe::ai::aixrun::gunOnTarget;
static int g_failures = 0;
static void check(bool ok, const char* what) { if (!ok) { std::printf("FAIL: %s\n", what); ++g_failures; } }

int main()
{
    const float d2r = 3.14159265f / 180.0f;
    // Level flight along +z, target 500 m ahead.
    check(gunOnTarget(0, 0, 1, 0, 0, 500), "dead ahead");
    check(gunOnTarget(0, 0, 1, 0, -14, 500), "14 m under at 500 m (3 % = 15 m)");
    check(!gunOnTarget(0, 0, 1, 0, -500 * std::tan(12 * d2r), 500), "level bomb run, target 12 deg under: no gun");
    check(!gunOnTarget(0, 0, 1, 0, -120, 600), "120 m under at 600 m: no gun");
    // Diving at 30 deg straight at the target.
    const float fy = -std::sin(30 * d2r), fz = std::cos(30 * d2r);
    check(gunOnTarget(0, fy, fz, 0, 400 * fy, 400 * fz), "dive on the target");
    check(gunOnTarget(0, fy, fz, 8, 100 * fy, 100 * fz), "8 m aside at 100 m (floor 10 m)");
    check(!gunOnTarget(0, 0, 1, 0, 0, -300), "target behind");
    if (g_failures) { std::printf("%d failure(s)\n", g_failures); return 1; }
    std::printf("Attack run gun OK: ahead, under, level run, dive, floor, behind\n");
    return 0;
}
