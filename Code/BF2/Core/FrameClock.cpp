// [CHOSEN, not recovered] See FrameClock.h.

#include "FrameClock.h"

#include <cstdio>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace frameclock {

namespace {

typedef std::chrono::steady_clock Clock;

const char* const kNames[StageCount] =
{
    "tick", "logic", "bots", "events", "players", "objects", "physics", "collision", "network", "sound",
    "soundrays", "frameobjects", "render", "projectiles", "pointphysics", "explosions"
};

const char* const kCounterNames[CounterCount] =
{
    "launches", "updates", "checks", "hits", "explosions", "examined", "netbits"
};

struct Kind
{
    int    frames;
    double sum, worst;
    double stages[StageCount];
};

double            s_current[StageCount];
Kind              s_kinds[2];               // 0: no simulation step, 1: at least one
Clock::time_point s_last, s_window;
long long         s_counters[CounterCount];
long long         s_ticks;

std::FILE*        s_file = 0;
Clock::time_point s_start;
double            s_drawn = 0.0;            // milliseconds, of the last few frames

double milliseconds(Clock::duration d) { return std::chrono::duration<double, std::milli>(d).count(); }

// One that everybody sees: by itself, with what took its time. The rest of it is the driver, or what nobody counts yet.
void tellSlow(double ms, Clock::time_point now)
{
    const bool slow = ms > 33.0 && ms > 2.5 * s_drawn && s_drawn > 0.0;
    s_drawn = s_drawn > 0.0 ? s_drawn + 0.05 * ((slow ? s_drawn : ms) - s_drawn) : ms;
    if (!slow || !s_file)
        return;
    std::fprintf(s_file, "SLOW  %.1f s: %.1f ms |", milliseconds(now - s_start) / 1000.0, ms);
    for (int i = 0; i < StageCount; ++i)
        if (s_current[i] >= 1.0)
            std::fprintf(s_file, " %s=%.1f", kNames[i], s_current[i]);
    std::fputc('\n', s_file);
}

} // namespace

bool armed()
{
    static const bool on = std::getenv("BF2_FRAME_LOG") != 0;
    return on;
}

void add(Stage stage, double ms) { s_current[stage] += ms; }

void count(Counter counter, int amount) { if (armed()) s_counters[counter] += amount; }

void mark(const char* what)
{
    if (armed() && s_file)
        std::fprintf(s_file, "MARK  %.1f s: %s\n", milliseconds(Clock::now() - s_start) / 1000.0, what);
}

void frame(int ticks)
{
    if (!armed())
        return;
    const Clock::time_point now = Clock::now();
    static bool first = true;
    std::FILE*& file = s_file;
    if (first)
    {
        first = false;
        file  = std::fopen("FrameTime.log", "w");
        s_last = s_window = s_start = now;
        return;
    }
    const double ms = milliseconds(now - s_last);
    tellSlow(ms, now);
    s_last = now;
    s_ticks += ticks;
    Kind& kind = s_kinds[ticks > 0 ? 1 : 0];
    ++kind.frames;
    kind.sum += ms;
    if (ms > kind.worst)
        kind.worst = ms;
    for (int i = 0; i < StageCount; ++i)
    {
        kind.stages[i] += s_current[i];
        s_current[i] = 0.0;
    }
    const double window = milliseconds(now - s_window);
    if (window < 2000.0)
        return;
    s_window = now;
    for (int k = 1; file && k >= 0; --k)
    {
        const Kind& one = s_kinds[k];
        const double n = one.frames ? one.frames : 1;
        std::fprintf(file, "%s frames=%d mean=%.2f worst=%.2f |", k ? "STEP " : "plain", one.frames, one.sum / n,
                     one.worst);
        for (int i = 0; i < StageCount; ++i)
            std::fprintf(file, " %s=%.2f", kNames[i], one.stages[i] / n);
        std::fputc('\n', file);
    }
    if (file)
    {
        const double seconds = window / 1000.0;
        std::fprintf(file, "proj  per_tick=%.1f |", s_ticks ? double(s_counters[ProjectileUpdates]) / s_ticks : 0.0);
        for (int i = 0; i < CounterCount; ++i)
            std::fprintf(file, " %s/s=%.1f", kCounterNames[i], s_counters[i] / seconds);
        std::fputc('\n', file);
        std::fflush(file);
    }
    for (int k = 0; k < 2; ++k)
        s_kinds[k] = Kind();
    for (int i = 0; i < CounterCount; ++i)
        s_counters[i] = 0;
    s_ticks = 0;
}

} // namespace frameclock
} // namespace hfe
} // namespace dice
