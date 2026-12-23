// [CHOSEN, not recovered] docs/squads.md. The page of his squad (pages/squad.rml): who is in it and how they are, what its leader does with
// them, and the squads that a player without one can join. Part of ModernMenuUi.cpp's side (C++17, RmlUi).
#ifndef MENU_MODERN_SQUAD_H
#define MENU_MODERN_SQUAD_H

#include "ModernMenuCard.h"
#include "ModernMenuRecord.h"

namespace modernmenu {

struct ShownMan
{
    Rml::String name, icon, about, told, metres, health;        // about: his class and what he holds; health: "34%"
    int         state = 0;                  // dice::hfe::squads::State
    bool        chosen = false, leader = false, talks = false, muted = false;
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

struct ShownFold                            // a line that opens
{
    Rml::String id, name, told;
};

struct ShownRow                             // of what is open: a player, a squad; or who is in a squad that he may join
{
    Rml::String name, told, deed;
    bool        off = false, chosen = false;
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
    void fillRows();
    void fillDuties();
    void fillMap();
    void deed(const std::string& id);
    void row(int place);
    void join();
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
    int                  m_other = 0;           // SquadOther::id, for who has no squad
    std::string          m_open;                // ShownFold::id
    bool                 m_sure = false;        // "remove" has been pressed once
    std::vector<int>     m_asked;               // whom he has invited since the list opened

    Rml::String m_number, m_name, m_chief, m_sides[2], m_tickets[2];
    bool        m_squadless = false, m_leads = false, m_unfolded = false, m_lives = false, m_live = false, m_hasMan = false;
    Rml::String m_title, m_manName, m_manIcon = "none", m_hint;
    Rml::String m_insideName, m_join;         // of the squad that is chosen among those he may join
    bool        m_mayJoin = false, m_mayCreate = false;
    std::vector<ShownMan>    m_men;
    std::vector<ShownDeed>   m_deeds;
    std::vector<ShownFactOf> m_facts;
    std::vector<ShownFold>   m_folds;
    std::vector<ShownRow>    m_rows, m_inside;
    std::vector<ShownDuty>   m_duties;
};

} // namespace modernmenu

#endif // MENU_MODERN_SQUAD_H
