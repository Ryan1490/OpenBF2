// [CHOSEN, not recovered] docs/match-rules.md. The rules of a match on one's own computer, as the rows of Create a match:
// the match, the bots of the map, the finer rules, and what was saved under a name. Part of ModernMenuUi.cpp's side.
#ifndef MENU_MODERN_RULES_H
#define MENU_MODERN_RULES_H

#include "ModernMenuCards.h"
#include "ModernMenuSetup.h"

#include <RmlUi/Core.h>

#include <functional>

namespace modernmenu {

struct ShownRule
{
    Rml::String name, title, value, advice, fill = "0%";
    bool        rail = false, choice = false, toggle = false, on = false, first = false, last = false, met = false;
    bool        own = false;                // chosen: a click on its advice takes it back
};

struct ShownMatch
{
    Rml::String name, note;
    bool        chosen = false;
};

class Rules
{
public:
    typedef std::function<std::string(const std::string&)> Text;

    Rules(GameSetup& setup, Matches& matches, Text text);

    // `changed` is called after every action of the player; `click` also makes the sound of a button.
    void bind(Rml::DataModelConstructor& model, std::function<void(bool click)> changed);
    void use(Rml::DataModelHandle model) { m_model = model; }

    // Before a frame. `sides` are how the two are called, "Chine" and "CH"; `card` is without the rules, or null. The server's own
    // seconds on the ground and until a round begins; -1: not told.
    void show(const MapCard* card, const std::string (&names)[2], int downTime, int startDelay);

    void showTab(const std::string& tab);   // "match", "bots", "rules", "command", "list" or "saved"
    bool changed();                         // whether the file is to be written; asked once
    bool turns()                            // another tab with this picture; asked once
    {
        const bool now = m_turns;
        m_turns = false;
        return now;
    }

private:
    std::vector<int> values(const std::string& name) const;
    int*             place(const std::string& name);
    std::string      told(const std::string& name, int value) const;
    int              standard(const std::string& name) const;           // what it is when nothing was chosen
    std::string      unchosen(const std::string& name) const;           // what that comes to: "Veteran", "12 s"; empty: not known
    int              current(const std::string& name) const;            // the value, or the number that nothing chosen comes to
    int              advised(const std::string& name) const;            // -2: nothing
    void             set(const std::string& name, int value);
    void             row(std::vector<ShownRule>& rows, const std::string& name, const std::string& title = std::string());
    void             pick(const std::string& name);

    GameSetup&           m_setup;
    Matches&             m_matches;
    Text                 m_text;
    Rml::DataModelHandle m_model;

    const MapCard* m_card = 0;
    std::string    m_side[2];
    dice::hfe::matchrules::Advice m_advice = { 0, 0, 0, 0 };
    int            m_downTime = -1, m_startDelay = -1;

    Rml::String             m_tab = "match", m_name;    // the name that is being typed
    bool                    m_changed = false, m_own = false, m_met = false, m_turns = false;
    std::vector<ShownRule>  m_rows;
    std::vector<ShownMatch> m_saved;
};

} // namespace modernmenu

#endif // MENU_MODERN_RULES_H
