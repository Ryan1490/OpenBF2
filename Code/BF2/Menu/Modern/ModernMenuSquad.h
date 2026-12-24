// [CHOSEN, not recovered] docs/squads.md. The page of his squad (pages/squad.rml): who is in it and how they are, what its leader does with
// them, and the squads that a player without one can join. Part of ModernMenuUi.cpp's side (C++17, RmlUi).
#ifndef MENU_MODERN_SQUAD_H
#define MENU_MODERN_SQUAD_H

#include "ModernMenuCard.h"
#include "ModernMenuRecord.h"

#include <map>
#include <set>

namespace modernmenu {

struct ShownMan                             // of his squad, himself first
{
    int         player = -1;
    Rml::String number, name, tag, icon, about, told, metres, health;       // number: as on the map
    int         state = 0;                  // dice::hfe::squads::State
    bool        chosen = false, self = false, talks = false, muted = false;
};

struct ListedMate                            // of a squad in the list of all of them
{
    int         player = -1, state = 4;
    Rml::String name, icon, told, deed;     // deed: he may be asked to come over
    bool        leader = false, self = false, off = false;
};

struct ListedSquad
{
    int         id = 0;                     // 0: whoever has none
    Rml::String number, name, full, deed;   // deed: what pressing the button does; none: there is no button
    bool        own = false, locked = false, open = false, off = false, leaves = false;
    std::vector<ListedMate> men;             // while it is unfolded
};

struct ShownDeed                            // a button for whoever is chosen
{
    Rml::String id, name;
    bool        off = false, strong = false, danger = false;
};

struct ShownFactOf                          // about whoever is chosen
{
    Rml::String name, value, part = "0%";   // part: of the bar below it, where there is one
    int         state = 0;
    bool        bar = false;
};

struct ShownDuty                            // an order
{
    Rml::String from, name, told;
    bool        asks = false;               // to be accepted or refused
};

class SquadPage
{
public:
    typedef std::function<std::string(const std::string&)> Text;

    SquadPage(Game& game, Card& card, RecordBlock& record, Text text) : m_game(game), m_card(card), m_record(record), m_text(std::move(text)) {}

    void bind(Rml::DataModelConstructor& model);
    void use(Rml::DataModelHandle model) { m_model = model; }
    void opened();                              // its page has been loaded
    void refresh(const SpawnScreen& spawn, double now);         // before every frame
    void leaves();                              // another page has the screen: nobody is looked at any more
    bool back();                                // Escape: what is open folds. False: it is for the page itself

private:
    const SquadMan* man() const;                // who is chosen
    void look();
    void fill();
    void fillMen();
    void fillDeeds();
    void fillSquads();
    void fillDuties();
    void fillMap();
    void deed(const std::string& id);
    void enter(int squad);                      // joins it, or leaves his own
    void call(int player);
    void turn(bool all);
    std::string told(const SquadMan& man) const;
    std::string distance(int metres) const;
    template <class T> void put(T& where, const T& value, const char* name)
    {
        if (where == value)
            return;
        where = value;
        m_model.DirtyVariable(name);
    }
    template <class T> void put(std::vector<T>& where, std::vector<T>& with, const char* name);

    Game&                m_game;
    Card&                m_card;
    RecordBlock&         m_record;
    Text                 m_text;
    Rml::DataModelHandle m_model;
    SquadScreen          m_now;
    SpawnScreen          m_spawn;
    double               m_next = 0.0;          // the data are asked for a few times a second, not with every picture
    int                  m_man = -1;            // SquadMan::player
    bool                 m_sheet = false;       // what he has done is unfolded
    bool                 m_watches = false;     // a leader who is alive looks through one of his men
    bool                 m_all = false;         // all squads of his side, else his own
    int                  m_had = 0;             // the number of his squad, when it was last looked at
    std::set<int>        m_open;                // the squads that are unfolded
    bool                 m_sure = false;        // "remove" has been pressed once
    std::map<int, double> m_asked;              // whom he has asked to come, and when
    double               m_at = 0.0;

    Rml::String m_number, m_name, m_full, m_lock, m_sides[2], m_tickets[2];
    bool        m_squadless = false, m_leads = false, m_locked = false, m_lives = false, m_live = false, m_hasMan = false, m_lists = false, m_none = false;
    Rml::String m_title, m_manName, m_manIcon = "none", m_hint, m_listHint, m_unfolds;
    bool        m_mayCreate = false;
    std::vector<ShownMan>    m_men;
    std::vector<ShownDeed>   m_deeds;
    std::vector<ShownFactOf> m_facts;
    std::vector<ListedSquad>  m_squads;
    std::vector<ShownDuty>   m_duties;
};

} // namespace modernmenu

#endif // MENU_MODERN_SQUAD_H
