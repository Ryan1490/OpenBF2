// [CHOSEN, not recovered] docs/bot-brain.md, "Who keeps the lookout": the rules, without the engine.
#undef NDEBUG
#include "../BF2/AI/AIDLL/AI/Brain/LookoutRules.h"
#include <cassert>
#include <cstdio>

int main()
{
    using namespace dice::hfe::ai::brain;
    int checks = 0;
#define CHECK(x) do { assert(x); ++checks; } while (0)

    // A roof with a parapet beside the flag, against what is no lookout at all.
    LookoutFacts roof;
    roof.high = 6.0f;
    roof.open = 0.7f;
    roof.away = 15.0f;
    roof.low = true;
    const float best = lookoutWorth(roof);
    CHECK(best > 0.75f && best <= 1.0f);
    LookoutFacts other = roof;
    other.high = 1.5f;                      // a crate
    CHECK(lookoutWorth(other) == 0.0f);
    other = roof;
    other.open = 0.1f;                      // a stairwell
    CHECK(lookoutWorth(other) == 0.0f);
    other = roof;
    other.away = 70.0f;
    CHECK(lookoutWorth(other) == 0.0f);
    other = roof;
    other.low = false;                      // a bare roof: he is seen against the sky
    CHECK(lookoutWorth(other) < best && lookoutWorth(other) > 0.4f);
    other = roof;
    other.high = 3.0f;
    CHECK(lookoutWorth(other) < best);
    other = roof;
    other.away = 45.0f;
    CHECK(lookoutWorth(other) < best);
    other = roof;
    other.high = 60.0f;                     // a crane: he hits nobody from there
    CHECK(lookoutWorth(other) < 0.5f * best);

    // Most of them keep the ground.
    CHECK(lookoutsOf(0) == 0 && lookoutsOf(1) == 0 && lookoutsOf(2) == 0);
    CHECK(lookoutsOf(3) == 1 && lookoutsOf(4) == 1 && lookoutsOf(6) == 2);
    for (int count = 0; count < 12; ++count)
        CHECK(lookoutsOf(count) * 3 <= count);

    // The rifle with the scope goes, but not from the other end of the place.
    CHECK(climbsWorth(true, false, 20.0f, 0.5f) > climbsWorth(false, true, 20.0f, 0.5f));
    CHECK(climbsWorth(false, true, 20.0f, 0.5f) > climbsWorth(false, false, 20.0f, 0.5f));
    CHECK(climbsWorth(false, false, 10.0f, 0.5f) > climbsWorth(true, false, 120.0f, 0.5f));
    CHECK(climbsWorth(true, false, 20.0f, 0.9f) > climbsWorth(true, false, 20.0f, 0.3f));

    std::printf("bot_lookouts: %d checks\n", checks);
    return 0;
}
