// The dead bots of a side come back together (docs/bot-waves.md): rules, without the engine.
// cl /nologo /EHsc /std:c++14 /MD /W4 Code/Tests/bot_waves.cpp

#include <cstdio>

#include "../BF2/AI/AIDLL/AI/Brain/SpawnWaves.h"

using namespace dice::hfe::ai::brain;

static int failures = 0, checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)

static void off()
{
    SpawnWaves waves;
    waves.roundBegins(0.0);
    waves.died(1, 50.0);
    CHECK(!waves.begins(51.0, 0.0f) && waves.mayReturn(1, 15.0f, true));    // as retail: the server alone holds him
    CHECK(!waves.begins(52.0, -5.0f) && waves.mayReturn(1, 0.0f, false));
}

static void together()
{
    SpawnWaves waves;
    waves.roundBegins(100.0);
    CHECK(!waves.begins(100.0, 20.0f) && waves.mayReturn(1, 0.0f, false));  // the start of the round waits for nothing
    waves.died(1, 106.0);
    waves.died(2, 113.0);
    waves.died(3, 119.0);
    CHECK(!waves.begins(119.5, 20.0f));
    CHECK(!waves.mayReturn(1, 0.0f, false) && !waves.mayReturn(2, 0.0f, false));
    CHECK(waves.begins(120.5, 20.0f));
    CHECK(waves.mayReturn(1, 0.0f, false) && waves.mayReturn(2, 0.9f, false));
    CHECK(!waves.mayReturn(3, 14.0f, false));               // the server's wait stays the least
    CHECK(!waves.begins(122.0, 20.0f) && waves.mayReturn(1, 0.0f, false));  // called: until he lives
    waves.lives(1);
    waves.died(1, 125.0);
    CHECK(!waves.mayReturn(1, 0.0f, false) && !waves.mayReturn(3, 0.0f, false));
    CHECK(waves.begins(140.0, 20.0f) && waves.mayReturn(1, 0.0f, false) && waves.mayReturn(3, 0.0f, false));
}

static void medic()
{
    SpawnWaves waves;
    waves.roundBegins(0.0);
    waves.begins(1.0, 15.0f);
    waves.died(4, 10.0);
    CHECK(waves.begins(16.0, 15.0f) && !waves.mayReturn(4, 0.5f, true));    // down: somebody may still get to him
    CHECK(waves.begins(31.0, 15.0f) && waves.mayReturn(4, 0.0f, false));
}

static void clock()
{
    SpawnWaves waves;
    waves.roundBegins(0.0);
    waves.begins(1.0, 20.0f);
    CHECK(waves.begins(95.0, 20.0f) && waves.next() > 95.0 && waves.next() <= 115.0);  // one wave, not five
    CHECK(!waves.begins(96.0, 20.0f));
    waves.begins(97.0, 5.0f);                               // a shorter interval counts at once
    CHECK(waves.next() <= 102.0);
    CHECK(!waves.begins(3.0, 5.0f) && waves.next() <= 8.0); // the clock starts again
    waves.died(1, 50.0);
    waves.roundBegins(200.0);
    waves.died(2, 201.0);                                   // cleared away by the new round
    waves.begins(202.0, 20.0f);
    CHECK(waves.mayReturn(1, 0.0f, false) && waves.mayReturn(2, 0.0f, false));
    waves.died(2, 230.0);
    CHECK(!waves.mayReturn(2, 0.0f, false));
    waves.begins(231.0, 0.0f);                              // switched off: nobody stays held
    CHECK(waves.mayReturn(2, 0.0f, false));
    waves.begins(232.0, 20.0f);
    CHECK(waves.mayReturn(2, 0.0f, false));
}

int main()
{
    off();
    together();
    medic();
    clock();
    std::printf("bot_waves: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
