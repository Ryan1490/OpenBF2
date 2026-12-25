// [CHOSEN, not recovered] docs/squads.md, "Marks". A member of a squad points at something, and his mates see where for some seconds. The server keeps them. Without the
// engine: Code/Tests/squad_rules.cpp.
#ifndef GAME_SQUADS_SQUADMARKS_H
#define GAME_SQUADS_SQUADMARKS_H

#include "SquadLink.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

namespace dice {
namespace hfe {
namespace squads {

class Marks
{
public:
    struct One { Mark mark; double at; };

    // Two for each player, the older one goes. False: too soon after his last one, or no place at all.
    bool add(int player, int kind, float x, float y, float z, double now)
    {
        const double pause = 0.6;
        const auto   last = m_last.find(player);
        if ((last != m_last.end() && now >= last->second && now - last->second < pause) || !(std::fabs(x) < 20000.0f) || !(std::fabs(y) < 20000.0f) || !(std::fabs(z) < 20000.0f))
            return false;
        m_last[player] = now;
        int own = 0;
        for (size_t i = m_all.size(); i-- > 0;)
            if (m_all[i].mark.player == player && ++own >= 2)
                m_all.erase(m_all.begin() + static_cast<std::ptrdiff_t>(i));
        One one;
        one.mark.id = ++m_count;
        one.mark.player = player;
        one.mark.kind = kind == 1 ? 1 : 0;
        one.mark.x = x;
        one.mark.y = y;
        one.mark.z = z;
        one.at = now;
        m_all.push_back(one);
        return true;
    }
    void step(double now, double stays)
    {
        m_all.erase(std::remove_if(m_all.begin(), m_all.end(), [&](const One& one) { return now - one.at >= stays || now < one.at; }), m_all.end());
    }
    void leaves(int player)
    {
        m_last.erase(player);
        m_all.erase(std::remove_if(m_all.begin(), m_all.end(), [&](const One& one) { return one.mark.player == player; }), m_all.end());
    }
    void clear() { m_all.clear(); m_last.clear(); }
    const std::vector<One>& all() const { return m_all; }

private:
    std::vector<One>      m_all;
    std::map<int, double> m_last;
    int                   m_count = 0;
};

} // namespace squads
} // namespace hfe
} // namespace dice

#endif // GAME_SQUADS_SQUADMARKS_H
