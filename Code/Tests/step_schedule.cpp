// [TEMP] [CHOSEN, not recovered] StepSchedule on made-up frames: the parts of a step keep their order, end before the next
// step and share no frame when there is room. No game file is read.

#include "../BF2/Game/Main/StepSchedule.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace {

typedef dice::hfe::StepSchedule Schedule;

unsigned int g_seed = 1;
double draw()
{
    g_seed = g_seed * 1103515245u + 12345u;
    return ((g_seed >> 8) & 0xFFFFu) / 65535.0;
}

int g_checks = 0;
void check(bool good, const char* what)
{
    ++g_checks;
    if (good)
        return;
    std::printf("FAILED: %s\n", what);
    std::exit(1);
}

struct Costs { double rules, world, collisions, services; };
struct Result
{
    int    steps;
    int    cut;             // steps whose collisions waited for another frame
    int    lateRules;       // rules that ran in the frame of their step
    int    unfinished;      // steps due while the one before had parts left
    int    crowded;         // frames with more than one part
    double longest;         // longest frame, limiter included
    double shown;           // longest time from the reading of the clock to the end of a frame with a step
};

// Runs frames of `shortest` to `longest` seconds of their own work, held to `limit` by a limiter.
Result play(int frames, double shortest, double longest, double limit, const Costs& cost)
{
    Schedule schedule;
    Result result = { 0, 0, 0, 0, 0, 0.0, 0.0 };
    const double step = 1.0 / 30.0;
    double now = 0.0, head = -1.0, hour = step;
    int waiting = 0;
    bool rulesDone = false, whole = false;
    for (int frame = 0; frame < frames; ++frame)
    {
        if (head >= 0.0)
        {
            if (frame > 20)
                result.longest = std::max(result.longest, now - head);
            if (!whole)
                schedule.frame(now - head);
        }
        head = now;
        whole = false;
        int parts = 0;
        if (schedule.isFastEnough())
        {
            const int asked = waiting | (rulesDone ? 0 : static_cast<int>(Schedule::Rules));
            const int run = schedule.partsNow(asked, hour - now);
            check((run & ~asked) == 0, "only parts that wait");
            check(!(run & Schedule::Services) || !(waiting & Schedule::Collisions) || (run & Schedule::Collisions),
                  "collisions before services");
            check(!(run & Schedule::Rules) || (waiting & ~run) == 0, "a step ends before the rules of the next");
            if (run & Schedule::Collisions) { now += cost.collisions; ++parts; }
            if (run & Schedule::Services)   { now += cost.services;   ++parts; }
            if (run & Schedule::Rules)      { now += cost.rules;      ++parts; rulesDone = true; }
            waiting &= ~run;
        }
        else if (waiting)
        {
            now += cost.collisions + cost.services;
            waiting = 0;
        }
        const double reading = now;
        if (reading >= hour)
        {
            ++result.steps;
            result.unfinished += waiting != 0;
            result.lateRules += !rulesDone;
            if (!rulesDone)
                now += cost.rules;
            now += cost.world;
            ++parts;
            rulesDone = false;
            waiting = 0;
            if (schedule.isFastEnough())
            {
                waiting = Schedule::Collisions | Schedule::Services;
                ++result.cut;
            }
            else
            {
                now += cost.collisions + cost.services;
                whole = true;
            }
            while (hour <= reading)
                hour += step;
        }
        now += shortest + (longest - shortest) * draw();
        now = std::max(now, head + limit);
        if (parts && reading + 0.0 != now && frame > 20 && rulesDone == false && waiting == 3)
            result.shown = std::max(result.shown, now - reading);
        if (frame > 20)
            result.crowded += parts > 1;
    }
    return result;
}

} // namespace

int main()
{
    const double ms = 0.001;
    const Costs daqing = { 2.3 * ms, 1.4 * ms, 2.6 * ms, 0.65 * ms };

    // 144 frames a second, held by the limiter: one part a frame, nothing late.
    const Result held = play(20000, 4.8 * ms, 5.2 * ms, 1.0 / 144.0, daqing);
    check(held.steps > 4000 && held.cut > held.steps - 10, "144 Hz: every step is cut");
    check(held.crowded == 0 && held.unfinished == 0 && held.lateRules <= 2, "144 Hz: one part a frame");
    check(held.longest < 7.9 * ms, "144 Hz: no frame longer than its own work and the longest part");

    // 240 frames a second: the rules wait for the last frame.
    const Result quick = play(20000, 2.0 * ms, 2.4 * ms, 1.0 / 240.0, daqing);
    check(quick.cut > quick.steps - 10 && quick.crowded == 0 && quick.unfinished == 0, "240 Hz: one part a frame");

    // Uneven frames, no limiter.
    const Result uneven = play(20000, 5.0 * ms, 9.0 * ms, 0.0, daqing);
    check(uneven.unfinished == 0, "uneven frames: a step always ends before the next");
    check(uneven.lateRules < uneven.steps / 20, "uneven frames: the rules rarely come late");

    // 95 frames a second: fewer frames than parts, still no step that overlaps the next.
    const Result few = play(20000, 8.0 * ms, 8.6 * ms, 0.0, daqing);
    check(few.cut > few.steps - 10 && few.unfinished == 0, "few frames: parts share a frame");

    // 60 and 25 frames a second: whole steps, as shipped.
    check(play(5000, 16.0 * ms, 16.6 * ms, 0.0, daqing).cut == 0, "60 Hz: whole steps");
    check(play(5000, 39.0 * ms, 41.0 * ms, 0.0, daqing).cut == 0, "25 Hz: whole steps");

    // One hitch does not stop the cutting; two in a row do, for as long as they count.
    Schedule schedule;
    check(!schedule.isFastEnough(), "nothing is cut before four frames are known");
    for (int i = 0; i < 4; ++i)
        schedule.frame(7.0 * ms);
    schedule.frame(80.0 * ms);
    check(schedule.isFastEnough(), "one long frame");
    schedule.frame(80.0 * ms);
    check(!schedule.isFastEnough(), "two long frames");

    // Near the hour, and past it, everything that waits runs.
    const int all = Schedule::Collisions | Schedule::Services | Schedule::Rules;
    check(schedule.partsNow(all, 0.001) == all && schedule.partsNow(all, -1.0) == all, "no time left");

    std::printf("step_schedule: %d checks. 144 Hz: longest frame %.2f ms; 111 to 200 Hz: %.2f ms, rules late in %d of %d steps; "
                "110 Hz: %.2f ms\n", g_checks, held.longest / ms, uneven.longest / ms, uneven.lateRules, uneven.steps, few.longest / ms);
    return 0;
}
