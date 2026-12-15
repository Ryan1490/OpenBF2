// [CHOSEN, not recovered] Retail fixes: Drivers wait for passengers.
#undef NDEBUG
#include "../BF2/AI/AIDLL/AI/AIBotBehaviour/DepartureRules.h"
#include <cassert>
#include <cstdio>

using namespace dice::hfe::ai::departure;

static Surroundings seen(int seats, float nearest)
{
    Surroundings s;
    s.freeSeats = seats;
    s.nearest = nearest;
    return s;
}

// Seconds until the driver leaves, `nearest` metres at time t.
template<class Nearest>
static double leavesAfter(int seats, Nearest nearest)
{
    Departure d;
    for (double t = 0.0; t < 100.0; t += 0.25)
        if (!d.waits(1, 500.0 + t, seen(seats, nearest(t))))
            return t;
    return 100.0;
}

int main()
{
    assert(leavesAfter(3, [](double) { return -1.0f; }) == 0.0);            // nobody comes
    assert(leavesAfter(0, [](double) { return 10.0f; }) == 0.0);            // full
    assert(leavesAfter(3, [](double) { return 90.0f; }) == 0.0);            // too far
    assert(leavesAfter(3, [](double) { return 20.0f; }) == 10.0);           // stands around
    const double swimmer = leavesAfter(3, [](double t) { return t < 22 ? float(70 - 3 * t) : -1.0f; });
    assert(swimmer == 22.0);                                                // aboard, nobody else comes
    assert(leavesAfter(3, [](double t) { return float(70 - 2 * t); }) == 30.0);     // never longer
    const double gaveUp = leavesAfter(3, [](double t) { return t < 12 ? float(70 - 3 * t) : 34.0f; });
    assert(gaveUp > 12.0 && gaveUp <= 17.0);

    // Two swimmers, the second 30 m behind the first.
    Departure d;
    for (double t = 0.0; t < 20.0; t += 0.25)
    {
        const bool first = t < 10.0;
        assert(d.waits(1, t, seen(first ? 3 : 2, float((first ? 30 : 60) - 3 * t))));
    }

    Surroundings s = seen(3, 20.0f);
    s.underFire = true;
    Departure fire;
    assert(!fire.waits(1, 0, s) && !fire.waits(1, 1, seen(3, 20.0f)));      // gone for good
    s = seen(3, 20.0f);
    s.moving = true;
    Departure rolls;
    assert(!rolls.waits(1, 0, s));
    assert(rolls.waits(2, 5, seen(3, 20.0f)));                              // another vehicle
    Departure again;
    assert(!again.waits(1, 50, seen(3, -1.0f)));
    again.walk();
    assert(again.waits(1, 60, seen(3, 20.0f)));                             // got out and in again
    Departure map;
    assert(!map.waits(1, 900, seen(3, -1.0f)) && map.waits(1, 5, seen(3, 20.0f)));  // the next map
    Departure clock;
    for (double t = 0.0; t < 300.0; t += 0.5)
        clock.waits(1, t, seen(3, 20.0f));
    assert(clock.waited() == 10.0);                                         // not the drive after it
    std::puts("departure_rules OK");
}
