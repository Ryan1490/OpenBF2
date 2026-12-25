// [CHOSEN, not recovered] docs/hud-extended.md, "Warnings". Of all warnings that are true now the gravest is shown, one at a time. No engine here: Code/Tests/hud_hits.cpp.
#ifndef MENU_HUDEXTENDED_HUDALERTS_H
#define MENU_HUDEXTENDED_HUDALERTS_H

#include <vector>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

class Alerts
{
public:
    void   clear() { m_all.clear(); m_shown = -1; }
    void   calm() { for (One& one : m_all) one.on = false; m_shown = -1; }
    size_t size() const { return m_all.size(); }
    int    add(int gravity) { One one; one.gravity = gravity; m_all.push_back(one); return static_cast<int>(m_all.size()) - 1; }
    void   grade(int which, int gravity) { m_all[static_cast<size_t>(which)].gravity = gravity; }
    void   is(int which, bool on, double now)
    {
        One& one = m_all[static_cast<size_t>(which)];
        if (on && !one.on)
            one.since = now;
        one.on = on;
    }
    // Which one is shown now, -1: none. One that is over stays for a moment, so that it can be read, unless another one is true; one as grave as it waits.
    int choose(double now)
    {
        int best = -1;
        for (size_t i = 0; i < m_all.size(); ++i)
            if (m_all[i].on && (best < 0 || m_all[i].gravity > m_all[static_cast<size_t>(best)].gravity ||
                                (m_all[i].gravity == m_all[static_cast<size_t>(best)].gravity && m_all[i].since < m_all[static_cast<size_t>(best)].since)))
                best = static_cast<int>(i);
        if (m_shown >= 0 && best >= 0 && m_all[static_cast<size_t>(m_shown)].on && m_all[static_cast<size_t>(m_shown)].gravity >= m_all[static_cast<size_t>(best)].gravity)
            best = m_shown;
        if (best < 0 && m_shown >= 0 && now - m_began < 0.8 && now >= m_began)
            return m_shown;
        if (best != m_shown)
        {
            m_shown = best;
            m_began = now;
            ++m_turns;
        }
        return m_shown;
    }
    int      count() const { int out = 0; for (const One& one : m_all) out += one.on ? 1 : 0; return out; }
    double   began() const { return m_began; }
    unsigned turns() const { return m_turns; }              // another one each time that another one is shown

private:
    struct One { int gravity = 0; bool on = false; double since = 0.0; };
    std::vector<One> m_all;
    int              m_shown = -1;
    double           m_began = 0.0;
    unsigned         m_turns = 0;
};

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif // MENU_HUDEXTENDED_HUDALERTS_H
