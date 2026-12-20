// [CHOSEN, not recovered] docs/split-step.md: which parts of a simulation step run at the head of a frame.

#ifndef GAME_MAIN_STEPSCHEDULE_H
#define GAME_MAIN_STEPSCHEDULE_H

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {

/// Spreads what can wait of a step over the frames that start before the next one is due.
/// The head of a frame comes before it reads the clock, so a part that runs there delays no input.
class StepSchedule
{
public:
    /// Parts that can wait for a frame, in the order they run. The rules are those of the next step.
    enum Part { Collisions = 1, Services = 2, Rules = 4 };

    StepSchedule() : m_count(0)
    {
        for (int i = 0; i < kFrames; ++i)
            m_frames[i] = 0.0;
    }

    /// Notes the time between the heads of two frames. Leave out a frame that carried a whole step.
    void frame(double seconds)
    {
        m_frames[m_count++ % kFrames] = seconds;
    }

    /// Length to expect of a frame: the second longest of the last four, so one hitch does not count.
    double frameLength() const
    {
        double sorted[kFrames];
        std::copy(m_frames, m_frames + kFrames, sorted);
        std::sort(sorted, sorted + kFrames);
        return sorted[kFrames - 2];
    }

    /// Whether frames follow one another fast enough: what collisions do shows one frame late.
    bool isFastEnough() const { return m_count >= kFrames && frameLength() <= kSlowest; }

    /// @param waiting   Parts that have not run.
    /// @param untilStep Seconds from this head to the hour of the next step.
    /// @return The parts to run now: one at a time, all of them when no later head comes early enough.
    int partsNow(int waiting, double untilStep) const
    {
        const double time = untilStep - kLongestPart;
        if (time <= 0.0 || std::ceil(time / frameLength()) <= 1.0)
            return waiting;
        if (waiting & Collisions)
            return Collisions;
        // The rules stay for the last head: what the player asks for in a menu before they run counts in this step.
        return waiting & Services;
    }

private:
    static constexpr int    kFrames = 4;
    static constexpr double kSlowest = 0.015;       // 67 frames a second
    static constexpr double kLongestPart = 0.003;   // a head nearer than this to the step cannot run a part in time

    double       m_frames[kFrames];
    unsigned int m_count;
};

} // namespace hfe
} // namespace dice

#endif
