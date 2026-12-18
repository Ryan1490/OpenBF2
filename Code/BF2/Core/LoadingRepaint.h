// [CHOSEN, not recovered] Paces the loading screen's repaints while a level loads.
// docs/loading.md, https://github.com/kr4uzi/OpenBF2/issues/41

#ifndef CORE_LOADINGREPAINT_H
#define CORE_LOADINGREPAINT_H

namespace dice {
namespace hfe {

// Decides which loading-progress events repaint the screen. Times are seconds on any steady clock.
class LoadingRepaint
{
public:
    LoadingRepaint() : m_last(0.0), m_painted(false), m_completePainted(false) {}

    // Makes the next event repaint: a loading screen appeared, or its window is active again.
    void restart()
    {
        m_painted = false;
        m_completePainted = false;
    }

    // Answers whether an event repaints. The first one and the first complete one always do; the
    // others wait for the interval since the last repaint ended.
    bool due(double now, bool complete) const
    {
        return !m_painted || (complete && !m_completePainted) || now - m_last >= 0.1;
    }

    // Records a repaint that reached the device and ended at `now`. A refused frame is not recorded,
    // so the next event tries again.
    void painted(double now, bool complete)
    {
        m_last = now;
        m_painted = true;
        m_completePainted = m_completePainted || complete;
    }

private:
    double m_last;
    bool   m_painted;
    bool   m_completePainted;
};

} // namespace hfe
} // namespace dice

#endif // CORE_LOADINGREPAINT_H
