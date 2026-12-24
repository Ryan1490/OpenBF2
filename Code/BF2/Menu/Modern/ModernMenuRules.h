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
    Rml::String name, title, value, advice, does, fill = "0%";              // does: what comes of the value that it has now
    bool        rail = false, choice = false, toggle = false, on = false, first = false, last = false, met = false;
    bool        own = false;                // chosen: a click on its advice takes it back
};

struct ShownMatch                           // a configuration; without a name: that of the mod
{
    Rml::String name, label, note;
    bool        chosen = false, asks = false;       // asks: whether it is to be deleted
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

    std::string tab() const { return m_tab; }
    void showTab(const std::string& tab);   // "match", "bots", "rules", "command" or "list"
    bool names() const { return m_names; }  // he writes the name of a configuration: Enter is for that
    bool types()                            // its field has just opened and wants the keyboard; asked once
    {
        const bool now = m_types;
        m_types = false;
        return now;
    }
    void save();
    bool back();                            // Escape: what is open folds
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
    void             showConfig();
    void             name(bool on);

    GameSetup&           m_setup;
    Matches&             m_matches;
    Text                 m_text;
    Rml::DataModelHandle m_model;

    const MapCard* m_card = 0;
    std::string    m_side[2];
    dice::hfe::matchrules::Advice m_advice = { 0, 0, 0, 0 };
    int            m_downTime = -1, m_startDelay = -1;

    Rml::String             m_tab = "match", m_name;    // the name that is being typed
    Rml::String             m_config, m_dropping;       // how the configuration is called; which one he is asked about
    bool                    m_opens = false, m_names = false, m_differs = false, m_kept = false, m_types = false;       // m_kept: it has a name, and can be saved again
    bool                    m_changed = false, m_own = false, m_met = false, m_turns = false;
    std::vector<ShownRule>  m_rows;
    std::vector<ShownMatch> m_saved;
};

} // namespace modernmenu

#endif // MENU_MODERN_RULES_H
