// [TEMP] Content-free checks of the loading-screen pacing rule (Core/LoadingRepaint.h).
// No menu, movie, renderer or clock is modelled.
#include "../BF2/Core/LoadingRepaint.h"
#include <cstdio>

using dice::hfe::LoadingRepaint;
namespace {
unsigned checks = 0, failures = 0;
void check(bool condition, const char* message)
{
    ++checks;
    if (!condition) { ++failures; std::printf("FAIL: %s\n", message); }
}

// Posts `count` events one millisecond apart; a repaint takes `cost` seconds. Returns the repaints.
int run(LoadingRepaint& pace, double& now, int count, double cost)
{
    int repaints = 0;
    for (int i = 0; i < count; ++i, now += 0.001)
    {
        if (!pace.due(now, false))
            continue;
        now += cost;
        pace.painted(now, false);
        ++repaints;
    }
    return repaints;
}
}

int main()
{
    {
        LoadingRepaint pace;
        double now = 5.0;
        check(pace.due(now, false), "the first event repaints");
        check(run(pace, now, 1000, 0.0) == 10, "a thousand events in one second: ten repaints");
        check(pace.due(now, true), "the first complete event repaints at once");
        pace.painted(now, true);
        check(!pace.due(now + 0.001, true), "later complete events wait like the others");
        check(pace.due(now + 0.2, true), "a complete event past the interval repaints");
    }
    {
        LoadingRepaint pace;
        double now = 0.0;
        const int repaints = run(pace, now, 1000, 0.0072);
        check(repaints == 10, "the interval starts when the repaint ends, however long it took");
    }
    {
        LoadingRepaint pace;
        check(pace.due(1.0, false), "a refused frame: the event was due");
        check(pace.due(1.001, false), "a refused frame: the next event tries again");
        pace.painted(1.001, false);
        check(!pace.due(1.002, false), "a frame that reached the screen starts the interval");
        pace.restart();
        check(pace.due(1.003, false), "a new screen or a window that comes back repaints at once");
        check(pace.due(1.003, true), "and may show its first complete event again");
    }
    std::printf("%u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
