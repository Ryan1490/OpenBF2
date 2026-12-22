// [CHOSEN, not recovered] How far a level load is, as time and not as retail's counters: those run in jumps, since each
// phase counts something else. docs/loading.md
//
// The phases of the last load of the level say when this one will end. The shown part grows at the speed that leads
// there, and the speed itself changes softly: the bar neither jumps, nor stops, nor goes back.

#ifndef CORE_LOADFORECAST_H
#define CORE_LOADFORECAST_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

namespace dice {
namespace hfe {

class LoadForecast
{
public:
    struct Phase
    {
        std::string name;
        double      seconds;
    };

    LoadForecast() : m_total(0.0), m_begun(0.0), m_entered(0.0), m_last(0.0), m_speed(0.0), m_shown(0.0), m_aside(-1.0), m_asideLeft(0.0), m_spare(0.0), m_at(0), m_finished(true) {}

    // Times are seconds on any steady clock.
    // `spare`: the part of the plan that is kept for what it may have forgotten.
    void begin(const std::vector<Phase>& plan, double now, double spare = 0.03)
    {
        m_plan = plan;
        m_total = 0.0;
        for (std::size_t i = 0; i < m_plan.size(); ++i)
            m_total += m_plan[i].seconds;
        m_spare = spare * m_total;
        m_begun = m_entered = m_last = now;
        m_at = 0;
        m_shown = 0.0;
        m_aside = -1.0;
        m_asideLeft = 0.0;
        m_finished = false;
        m_speed = kLast / (std::max)(secondsLeft(now), kShortest);
    }

    // The load enters a phase. One that the plan does not have, or has already left behind, changes nothing.
    void enter(const std::string& name, double now)
    {
        for (std::size_t i = m_at; i < m_plan.size(); ++i)
            if (m_plan[i].name == name)
            {
                if (i != m_at)
                    m_entered = now;
                m_at = i;
                return;
            }
    }

    // Something that is only done once, such as a navigation mesh: the plan waits for it, and goes on with back().
    void aside(double left, double now)
    {
        if (m_aside < 0.0)
            m_aside = now;
        m_asideLeft = (std::max)(0.0, left);
    }
    void back(double now)
    {
        if (m_aside < 0.0)
            return;
        m_begun += now - m_aside;
        m_entered += now - m_aside;
        m_aside = -1.0;
        m_asideLeft = 0.0;
    }

    void finish() { m_finished = true; }
    bool finished() const { return m_finished; }

    double secondsLeft(double now) const
    {
        if (m_finished)
            return 0.0;
        if (m_aside >= 0.0)
            now = m_aside;
        double before = 0.0, after = 0.0;
        for (std::size_t i = 0; i < m_plan.size(); ++i)
            (i < m_at ? before : after) += m_plan[i].seconds;
        const double spent = now - (m_plan.empty() ? m_begun : m_entered), meant = m_at < m_plan.size() ? m_plan[m_at].seconds : 0.0;
        const double here = (std::min)(spent, meant);
        // This load against the last one, once a part of it can be compared: shaders to compile, another program at work.
        const double planned = before + here;
        const double pace = planned > 0.1 * m_total ? (std::min)(4.0, (std::max)(0.5, (now - m_begun) / planned)) : 1.0;
        // A phase that lasts longer than it should may last as long again: the bar slows down, and never waits at its end.
        return (std::max)(0.0, after - here) * pace + (spent - here) + m_spare + m_asideLeft;
    }

    // The part to show, 0 to 1. Called before each repaint. It reaches 1 only once the load is over.
    double advance(double now)
    {
        const double passed = (std::max)(0.0, now - m_last), most = m_finished ? 1.0 : kLast;
        m_last = now;
        const double left = m_finished ? 0.1 : (std::max)(secondsLeft(now), kShortest);
        const double wanted = (std::max)(0.0, most - m_shown) / left;
        // Soft, but quick enough to slow down in the time that is left: the bar would run into its end otherwise.
        m_speed += (wanted - m_speed) * (1.0 - std::exp(-passed / (m_finished ? 0.05 : (std::min)(0.35, left / 4.0))));
        m_shown = (std::min)((std::max)(most, m_shown), m_shown + m_speed * passed);
        return m_shown;
    }

private:
    static constexpr double kLast = 0.985;      // the end is not announced before it is there
    static constexpr double kShortest = 0.4;    // seconds; no rush when the plan is used up

    std::vector<Phase> m_plan;
    double             m_total, m_begun, m_entered, m_last, m_speed, m_shown;
    double             m_aside, m_asideLeft;    // since when, negative for not at all
    double             m_spare;                 // seconds
    std::size_t        m_at;
    bool               m_finished;
};

} // namespace hfe
} // namespace dice

#endif // CORE_LOADFORECAST_H
