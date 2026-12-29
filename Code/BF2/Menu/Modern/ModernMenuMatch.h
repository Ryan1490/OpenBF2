// [CHOSEN, not recovered] docs/modern-menu.md, "How the match stands". The tickets of both sides and who holds what, at the same place on the pages of a match
// (pages/match.rml), and below the map of the page where he comes in. Part of ModernMenuUi.cpp's side (C++17, RmlUi).
#ifndef MENU_MODERN_MATCH_H
#define MENU_MODERN_MATCH_H

#include "ModernMenuGame.h"

#include <RmlUi/Core.h>

#include <vector>

namespace modernmenu {

struct ShownHold { Rml::String name, classes; };            // a flag: "matchPoint own base lost"

class MatchBar
{
public:
    void bind(Rml::DataModelConstructor& model);
    void show(Rml::DataModelHandle& model, const SpawnScreen* now);     // 0: there is no match
    // The flags from his own bases to those of the enemy: 0 his bases, 1 his others, 2 nobody's, 3 the enemy's others, 4 the enemy's bases.
    static int rankOf(const CardFlag& flag, int mine) { return flag.team == mine ? (flag.base ? 0 : 1) : !flag.team ? 2 : flag.base ? 4 : 3; }

private:
    template <class T> void put(Rml::DataModelHandle& model, T& where, const T& value, const char* name)
    {
        if (where == value)
            return;
        where = value;
        model.DirtyVariable(name);
    }

    bool        m_on = false, m_low[2] = { false, false };  // low: a fifth of the most that there were
    std::string m_level;                                    // whose most tickets those are
    int         m_most = 1;
    Rml::String m_banner[2] = { "none", "none" }, m_tickets[2], m_part[2] = { "0%", "0%" };      // 0: his own side
    std::vector<std::string> m_told;                        // of the flags, as they were shown last
    std::vector<ShownHold>   m_holds;
};

} // namespace modernmenu

#endif // MENU_MODERN_MATCH_H
