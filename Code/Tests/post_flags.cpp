// What stands at a flag that its side has lost: Game/Command/FlagWatch.h, docs/commander.md
#include "../BF2/Game/Command/FlagWatch.h"

#include <cstdio>

using dice::hfe::command::FlagWatch;

static int s_failed = 0;
#define CHECK(what) do { if (!(what)) { std::printf("line %d: %s\n", __LINE__, #what); ++s_failed; } } while (0)

int main()
{
    FlagWatch watch;
    CHECK(watch.serves(1, 1, 1, 0.0) && watch.serves(1, 1, 1, 100.0));
    CHECK(watch.serves(1, 1, 0, 101.0) && watch.serves(1, 1, 0, 110.0));            // nobody's: not at once
    CHECK(watch.serves(1, 1, 1, 110.5));                                             // he only came by
    CHECK(watch.serves(1, 1, 0, 111.0) && !watch.serves(1, 1, 0, 121.0));
    CHECK(!watch.serves(1, 1, 1, 122.0) && !watch.serves(1, 1, 1, 136.0) && watch.serves(1, 1, 1, 137.0));      // back: after a while
    CHECK(!watch.serves(1, 1, 2, 140.0) && !watch.serves(1, 1, 0, 141.0) && !watch.serves(1, 1, 0, 200.0));     // the enemy's: at once
    CHECK(!watch.serves(1, 1, 1, 201.0) && !watch.serves(1, 1, 0, 214.0) && !watch.serves(1, 1, 1, 215.0) && watch.serves(1, 1, 1, 230.0));
    CHECK(watch.serves(2, 2, 2, 230.0));                                             // each for itself
    CHECK(!watch.serves(3, 1, 2, 0.0) && !watch.serves(4, 1, 0, 0.0));              // as the round begins
    watch.serves(5, 1, 1, 0.0);                                                      // how long the player still waits, once the flag is his again
    CHECK(watch.back(5, 1, 1.0) == 0.0 && watch.back(99, 1, 1.0) == 0.0);
    watch.serves(5, 1, 2, 10.0);
    CHECK(watch.back(5, 1, 11.0) == 0.0);
    watch.serves(5, 1, 1, 20.0);
    CHECK(watch.back(5, 1, 20.0) == 15.0 && watch.back(5, 1, 28.0) == 7.0 && watch.back(5, 2, 28.0) == 0.0);
    CHECK(watch.back(5, 1, 40.0) == 0.0 && watch.serves(5, 1, 1, 40.0) && watch.back(5, 1, 40.0) == 0.0);
    watch.clear();
    CHECK(watch.serves(1, 1, 1, 0.0));
    CHECK(watch.serves(1, 1, 0, 1.0) && watch.serves(1, 1, 0, 0.5));                // another clock
    std::printf(s_failed ? "%d failed\n" : "post_flags: all well\n", s_failed);
    return s_failed ? 1 : 0;
}
