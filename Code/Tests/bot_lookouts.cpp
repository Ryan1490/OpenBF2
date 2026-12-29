// [CHOSEN, not recovered] docs/bot-brain.md, "Who keeps the lookout": the rules, without the engine.
#undef NDEBUG
#include "../BF2/AI/AIDLL/AI/Brain/LookoutRules.h"
#include <cassert>
#include <cstdio>

int main()
{
    using namespace dice::hfe::ai::brain;
    // No roof between two levels goes unseen: the one of a power station, 16.5 m up, did.
    for (float high = kLookoutFrom; high < 24.0f; high += 0.1f)
    {
        bool found = false;
        for (int i = 0; i < kRiseCount; ++i)
            found = found || (high <= kRises[i] + kRiseReach && high >= kRises[i] - kRiseReach);
        assert(found);
    }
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

    // Where he looks: to what is open, nearest to where they are thought to come from first, then the next ones, never at a wall.
    const unsigned int north = 1u << 3, three = (1u << 2) | (1u << 3) | (1u << 4), most = 0xFFFu;
    CHECK(viewOf(north, 1.5f, 0) == 3 && viewOf(north, -1.5f, 7) == 3);
    CHECK(viewOf(0u, 1.5f, 0) == -1);
    bool seen[12] = {};
    for (unsigned int turn = 0; turn < 12; ++turn)
    {
        const int way = viewOf(three, 1.5f, turn);
        CHECK(way >= 2 && way <= 4);
        seen[way] = true;
        const int any = viewOf(most, 0.0f, turn);
        CHECK(any == 0 || any == 1 || any == 2 || any == 11 || any == 10);          // no more than 75 degrees off it
    }
    CHECK(seen[2] && seen[3] && seen[4]);
    CHECK(viewOf(three, 1.5f, 0) == 3 && viewOf(most, 3.1f, 0) == 6);
    CHECK(viewOf(1u << 9, 1.5f, 3) == 9);           // only behind him: then there

    std::printf("bot_lookouts: %d checks\n", checks);
    return 0;
}
