// [CHOSEN, not recovered] docs/squads.md, "What he asks for". The column of a leader on the page of his squad: the order of his commander, what he can ask him for with what
// has become of it, and what has been said. Nothing is used from here: they are requests. Part of ModernMenuUi.cpp's side (C++17, RmlUi) and of pages/squad.rml.
#ifndef MENU_MODERN_ASKING_H
#define MENU_MODERN_ASKING_H

#include "ModernMenuDials.h"
#include "ModernMenuGame.h"

#include <RmlUi/Core.h>

#include <functional>
#include <string>
#include <vector>

namespace modernmenu {

const int kOwnMeans = 100;                      // MenuDeed::id of what is not one of the four requests of the game: the place in SquadScreen::means

struct ShownAsk                             // one asset, as his commander has it
{
    int         id = -1;                    // as MenuDeed::id
    Rml::String icon = "none", name, key, told, part = "0%";
    int         tone = 0;                   // 0 ready, 1 on its way, 2 it takes time, 3 there is none
    bool        on = false, off = false, bar = false;
    bool        sets = false, open = false; // he can say how he would like to have it; that is unfolded below
    std::vector<ShownDial> dials;           // while it is
};
struct ShownSaying { Rml::String at, who, text; int tone = 0; };          // 0 plain, 2 good, 3 bad

inline bool operator==(const ShownAsk& a, const ShownAsk& b)
{
    return a.id == b.id && a.icon == b.icon && a.name == b.name && a.key == b.key && a.told == b.told && a.part == b.part && a.tone == b.tone && a.on == b.on && a.off == b.off && a.bar == b.bar
        && a.sets == b.sets && a.open == b.open && a.dials == b.dials;
}
inline bool operator==(const ShownSaying& a, const ShownSaying& b) { return a.at == b.at && a.who == b.who && a.text == b.text && a.tone == b.tone; }

class AskColumn
{
public:
    typedef std::function<std::string(const std::string&)> Text;

    AskColumn(Game& game, Text text) : m_game(game), m_text(std::move(text)), m_dials(m_text) {}

    // orders: 0 no, 1 yes, 2 where it is; again: something has been set, the page is to be filled anew
    void bind(Rml::DataModelConstructor& model, std::function<void(int id)> asks, std::function<void(int what)> orders, std::function<void()> again);
    void use(Rml::DataModelHandle model) { m_model = model; }
    void opened() { m_whole = false; m_sets = -1; }

    // there: he leads and is in the match, and looks at nobody; may: he can order now; picked: MenuDeed::id of what waits for a place on the map.
    // metres: how far the order of the commander is, in words.
    void fill(const SquadScreen& now, const std::string& commander, const std::string& metres, bool there, bool may, int picked);
    int  pressed(int virtualKey) const;     // MenuDeed::id of what that key asks for; -1: none
    bool takes(const std::string& key) const;               // that letter is one of them: it does not open the line to write in
    // How it stands with one of them, for the menu on the map as well. tone: as ShownAsk::tone.
    std::string standOf(const SquadMeans& one, int& tone) const;
    static int idOf(const SquadMeans& one, std::size_t place);

    // How he would like to have it: goes along with his request.
    std::vector<int> set(const SquadMeans& one) const { return m_dials.touched(one.asset); }
    double wide(const SquadMeans& one, bool& cone) const;   // metres about the place that he points at; 0: a point
    bool   wheel(const SquadMeans& one, float by) { return m_dials.turnRadius(one.asset, by > 0.0f ? 1 : -1); }

private:
    template <class T> void put(T& where, const T& value, const char* name)
    {
        if (where == value)
            return;
        where = value;
        m_model.DirtyVariable(name);
    }
    std::string worded(const std::string& key, const SquadMeans& one) const;            // "ask.refused.artillery", or "ask.refused" where that one has no words of its own
    void turned(int dial, int by, int notch);               // of what is unfolded; notch -1: by so much

    Game&                    m_game;
    Text                     m_text;
    AssetDials               m_dials;
    std::vector<SquadMeans>  m_means;       // as the page has them, in its order
    int                      m_sets = -1, m_picked = -1;            // whose dials are unfolded, and what he has in his hand: ShownAsk::id
    std::function<void()>    m_again;
    Rml::DataModelHandle     m_model;
    bool                     m_there = false, m_ordered = false, m_answers = false, m_whole = false, m_more = false;
    Rml::String              m_order, m_orderTold, m_of, m_commander;
    std::vector<ShownAsk>    m_asks;
    std::vector<ShownSaying> m_said;
};

} // namespace modernmenu

#endif // MENU_MODERN_ASKING_H
