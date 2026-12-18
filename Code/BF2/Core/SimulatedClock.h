#ifndef CORE_SIMULATEDCLOCK_H
#define CORE_SIMULATEDCLOCK_H

// [CHOSEN, not recovered] Simulated clock for AI measurements on the dedicated server. It is a test
// aid, off unless the environment variable BF2_SIM_CLOCK is 1, and compiled for the server only.
//
// With it, time no longer comes from the computer: every frame lasts exactly 1/30 s, nothing waits
// for the real clock, and each time reading costs a fixed amount. Two consequences:
//   - a round runs as fast as the processor allows;
//   - the AI time budgets (shares of a tick measured with getUpdateTime) cut the work at the same
//     place on every run, so the same seed gives the same round.
//
//   BF2_SIM_SEED=<n>      start of the simulated clock, from which the game seeds its generators (0)
//   BF2_SIM_AI_STEP=<us>  simulated cost of one AI time reading, in microseconds (2)
//
// Only the main thread moves the clock; the other threads read it.

#include <atomic>
#include <cstdlib>
#include <thread>

namespace dice {
namespace hfe {
namespace simclock {

struct State
{
    State() : running(false), seed(0), aiStep(2), ticks(0), aiMicroseconds(0), aiReadings(0) {}

    bool running;
    unsigned int seed;
    long long aiStep;                         // microseconds
    std::atomic<long long> ticks;             // microseconds since the start of the simulated clock
    std::atomic<long long> aiMicroseconds;    // the AI clock: the frames plus its own readings
    std::atomic<long long> aiReadings;        // since the start, for the measurements
    std::thread::id owner;
};

inline State& state()
{
    static State instance;
    return instance;
}

inline bool running() { return state().running; }
inline bool onOwnerThread() { return std::this_thread::get_id() == state().owner; }

const long long kFrequency = 1000000;          // one tick = one microsecond
const long long kFrame = kFrequency / 30;

// What a seed adds to the clock: 7 ms each, so that the generators seeded from a time in
// milliseconds and those seeded in microseconds all differ.
inline long long seedOffset() { return static_cast<long long>(state().seed) * 7000; }

// Called once the real clock is calibrated. Answers whether the simulated clock took over.
inline bool start()
{
#if DEDICATED
    State& s = state();
    if (s.running)
        return true;
    const char* const enabled = std::getenv("BF2_SIM_CLOCK");
    if (!enabled || std::atoi(enabled) != 1)
        return false;
    if (const char* const seed = std::getenv("BF2_SIM_SEED"))
        s.seed = static_cast<unsigned int>(std::strtoul(seed, 0, 10));
    if (const char* const step = std::getenv("BF2_SIM_AI_STEP"))
        s.aiStep = std::atoi(step) > 0 ? std::atoi(step) : 1;
    s.ticks = kFrequency + seedOffset();
    s.aiMicroseconds = s.ticks.load();
    s.owner = std::this_thread::get_id();
    s.running = true;
    return true;
#else
    return false;
#endif
}

// One reading of the clock. It costs one microsecond, so a loop waiting for a deadline ends.
inline long long read()
{
    State& s = state();
    return onOwnerThread() ? ++s.ticks : s.ticks.load();
}

inline void advance(long long microseconds)
{
    if (onOwnerThread())
        state().ticks += microseconds;
}

// Start of a frame.
inline void nextFrame()
{
    advance(kFrame);
    if (onOwnerThread())
        state().aiMicroseconds += kFrame;
}

// The AI clock, in microseconds.
inline long long readAI()
{
    State& s = state();
    if (!onOwnerThread())
        return s.aiMicroseconds.load();
    ++s.aiReadings;
    return s.aiMicroseconds += s.aiStep;
}

} // namespace simclock
} // namespace hfe
} // namespace dice

#endif // CORE_SIMULATEDCLOCK_H
