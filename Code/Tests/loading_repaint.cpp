// [TEMP] Content-free checks of the loading-screen pacing rule (Core/LoadingRepaint.h).
// No menu, movie, renderer or clock is modelled.
#include "../BF2/Core/LoadingRepaint.h"
#include <cstdio>

using dice::hfe::LoadingBudget;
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

// A page that moves, asked for a repaint every `step` seconds for `length` seconds, at `cost` seconds each.
struct Page
{
    LoadingRepaint pace;
    LoadingBudget  budget;
    double now = 5.0, last = 5.0, spent = 0.0, longest = 0.0;
    int    repaints = 0;

    void run(double length, double step, double cost)
    {
        spent = longest = 0.0;
        repaints = 0;
        for (const double end = now + length; now < end; now += step)
        {
            if (!pace.due(now, false, 1.0 / 60.0) || !budget.allows(now))
                continue;
            longest = now - last > longest ? now - last : longest;
            now += cost;
            pace.painted(now, false);
            budget.spent(now, cost);
            last = now;
            spent += cost;
            ++repaints;
        }
    }
};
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
    {
        Page page;
        page.run(2.0, 0.001, 0.0013);
        check(page.repaints > 100 && page.repaints <= 120 && page.longest < 0.02, "cheap repaints: sixty a second");
        page.run(0.3, 0.016, 0.018);
        check(page.repaints >= 6 && page.longest < 0.06, "every core is busy for a moment and they are dear: the page goes on");
        page.run(2.0, 0.001, 0.0013);
        page.run(0.01, 0.001, 0.15);
        page.run(0.2, 0.001, 0.0013);
        check(page.longest < 0.02, "one that reads a picture: the next one comes as always");
        page.run(20.0, 0.001, 0.02);
        check(page.spent < 20.0 / 12.0 + 0.2 && page.longest < 0.26, "always dear: a twelfth of the time, and never still for long");
        page.run(10.0, 0.001, 0.3);
        check(page.longest < 0.26, "very dear: four a second, less what they take");
    }
    std::printf("%u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
