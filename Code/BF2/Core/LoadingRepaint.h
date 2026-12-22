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
    bool due(double now, bool complete, double interval = 0.1) const
    {
        return !m_painted || (complete && !m_completePainted) || now - m_last >= interval;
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

// What the repaints of a page that moves may cost: a twelfth of the time that passes. What was not used is saved up.
class LoadingBudget
{
public:
    LoadingBudget() : m_last(0.0), m_saved(0.0), m_before(0.0) {}

    // Answers whether there is something left for another repaint.
    bool allows(double now) const { return savedAt(now) >= 0.0; }

    // A repaint ended at `now`. One that reads a picture takes longer than the others: alone it counts as the one before did.
    void spent(double now, double seconds)
    {
        const double left = savedAt(now) - (seconds < m_before ? seconds : m_before);
        m_saved = left > -0.25 / 12.0 ? left : -0.25 / 12.0;    // a quarter of a second without one, at most
        m_before = seconds;
        m_last = now;
    }

private:
    // Enough for a moment in which every core is busy and each of them is dear.
    double savedAt(double now) const
    {
        const double saved = m_saved + (now - m_last) / 12.0;
        return saved < 0.15 ? saved : 0.15;
    }

    double m_last, m_saved, m_before;
};

} // namespace hfe
} // namespace dice

#endif // CORE_LOADINGREPAINT_H
