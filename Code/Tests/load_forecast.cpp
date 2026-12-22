// The bar of the loading screen (Core/LoadForecast.h): steady when the load goes as the last one did, never back, never
// at a stop for long, full only at the end. cl /std:c++14 /EHsc load_forecast.cpp && load_forecast
#include "../BF2/Core/LoadForecast.h"

#include <cstdio>

using dice::hfe::LoadForecast;

static int s_failed = 0;
static void check(bool good, const char* what)
{
    if (!good)
    {
        ++s_failed;
        std::printf("FAILED: %s\n", what);
    }
}

struct Run
{
    double largestStep = 0.0, smallestStep = 1.0, atHalf = 0.0, atEnd = 0.0, after = 0.0;
    bool   back = false, early = false;
};

// Plays a load whose phases last `real` against a plan, one repaint each `frame` seconds.
static Run play(const std::vector<LoadForecast::Phase>& plan, const std::vector<LoadForecast::Phase>& real, double frame, double spare = 0.03)
{
    double total = 0.0;
    for (const auto& phase : real)
        total += phase.seconds;
    LoadForecast forecast;
    forecast.begin(plan, 100.0, spare);
    Run run;
    double shown = 0.0, entered = 0.0;
    std::size_t at = 0;
    for (double t = frame; t < total; t += frame)
    {
        while (at < real.size() && t >= entered)
        {
            forecast.enter(real[at].name, 100.0 + entered);
            entered += real[at++].seconds;
        }
        const double next = forecast.advance(100.0 + t);
        if (t > 0.5 && t < total - 0.5)
        {
            run.largestStep = (std::max)(run.largestStep, (next - shown) / frame * total);
            run.smallestStep = (std::min)(run.smallestStep, (next - shown) / frame * total);
        }
        run.back = run.back || next < shown;
        run.early = run.early || next >= 1.0;
        shown = next;
        if (t <= total / 2)
            run.atHalf = shown;
    }
    run.atEnd = shown;
    forecast.finish();
    for (double t = 0.0; t < 0.6; t += frame)
        shown = forecast.advance(100.0 + total + t);
    run.after = shown;
    return run;
}

int main(int count, char**)
{
    const bool tells = count > 1;
    const std::vector<LoadForecast::Phase> plan = { { "Start", 0.1 }, { "Objects", 1.8 }, { "Terrain", 0.3 }, { "Sounds", 0.7 },
                                                    { "Geometries", 1.1 }, { "Textures", 0.5 }, { "Effects", 0.9 } };
    // As the last time: the speed is the same all along (1 is the mean speed).
    Run run = play(plan, plan, 1.0 / 60);
    check(!run.back && !run.early, "same load: neither back nor full too early");
    if (tells)
        std::printf("%.3f %.3f half %.3f end %.3f after %.4f\n", run.smallestStep, run.largestStep, run.atHalf, run.atEnd, run.after);
    check(run.largestStep < 1.1 && run.smallestStep > 0.9, "same load: one speed all along");
    check(run.atHalf > 0.45 && run.atHalf < 0.55, "same load: half of the bar at half of the time");
    check(run.atEnd > 0.95 && run.after > 0.999, "same load: full at the end");
    // Few repaints change nothing to where it stands.
    run = play(plan, plan, 0.25);
    check(run.atHalf > 0.4 && run.atHalf < 0.55 && !run.back, "four repaints in a second: same places");

    // Shaders are compiled this time: one phase lasts four times as long.
    std::vector<LoadForecast::Phase> slow = plan;
    slow[4].seconds = 4.4;
    run = play(plan, slow, 1.0 / 60);
    check(!run.back && !run.early && run.largestStep < 2.0, "slow load: no jump, not full too early");
    check(run.smallestStep > 0.02, "slow load: never quite at a stop");
    check(run.after > 0.999, "slow load: full at the end");

    // The first load of all: nothing says that its last part will last three times as long. The bar slows down, and goes on.
    std::vector<LoadForecast::Phase> late = plan;
    late[6].seconds = 2.7;
    run = play(plan, late, 1.0 / 60, 0.1);
    if (tells)
        std::printf("late: %.3f %.3f end %.3f\n", run.smallestStep, run.largestStep, run.atEnd);
    check(!run.back && !run.early && run.largestStep < 2.0, "late end: no jump, not full too early");
    check(run.smallestStep > 0.08, "late end: the bar goes on");
    check(run.after > 0.999, "late end: full at the end");

    // Twice as fast, a first load with a plan of another level, phases nobody knows, and no plan at all.
    std::vector<LoadForecast::Phase> fast = plan;
    for (auto& phase : fast)
        phase.seconds /= 2;
    run = play(plan, fast, 1.0 / 60);
    check(!run.back && !run.early && run.after > 0.999, "fast load: full at the end");
    run = play(plan, { { "One", 1.0 }, { "Objects", 2.0 }, { "Two", 3.0 }, { "Effects", 1.0 } }, 1.0 / 60);
    check(!run.back && !run.early && run.smallestStep > 0.0 && run.after > 0.999, "unknown phases");
    run = play({}, plan, 1.0 / 60);
    check(!run.back && !run.early && run.after > 0.999, "no plan");

    // The mesh of the bots is made this time, in the middle: ten seconds that no plan has.
    {
        LoadForecast forecast;
        forecast.begin({ { "Start", 1.0 }, { "Effects", 3.0 } }, 0.0);
        forecast.enter("Start", 0.0);
        double last = 0.0, most = 0.0, least = 1.0, left = 0.0;
        bool back = false;
        for (int i = 0; i <= 14 * 60; ++i)
        {
            const double now = i / 60.0;
            if (now >= 1.0 && now < 2.0)
                forecast.enter("Effects", now);
            if (now >= 2.0 && now < 12.0)
                forecast.aside(12.0 - now, now);
            else
                forecast.back(now);
            const double shown = forecast.advance(now);
            back = back || shown < last;
            if (i > 60)
                most = (std::max)(most, shown - last), least = (std::min)(least, shown - last);
            last = shown;
            if (i == 7 * 60)
                left = forecast.secondsLeft(now);
        }
        check(!back && last > 0.9 && last < 0.99, "a mesh in between: neither back nor full before the end");
        check(left > 6.0 && left < 8.0, "a mesh in between: the seconds that are left count it");
        check(least > 0.0 && most < 0.01, "a mesh in between: the bar goes on, slower");
    }

    std::printf(s_failed ? "%d FAILED\n" : "load forecast: all checks passed\n", s_failed);
    return s_failed != 0;
}
