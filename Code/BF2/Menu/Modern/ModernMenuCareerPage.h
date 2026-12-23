// [CHOSEN, not recovered] docs/career.md. The page of the career inside the main menu (pages/home.rml): his rank, his weapons, his awards and what is
// counted. Part of ModernMenuUi.cpp's side (C++17, RmlUi).
#ifndef MENU_MODERN_CAREERPAGE_H
#define MENU_MODERN_CAREERPAGE_H

#include "ModernMenuGame.h"

#include <RmlUi/Core.h>

#include <functional>

namespace modernmenu {

struct ShownRank
{
    Rml::String name, picture = "none", points, note;
    bool        has = false, now = false, asks = false;     // asks: a weapon that this rank gave him is still to be chosen
};

struct ShownCareerRow                       // something that is told in a line
{
    Rml::String name, picture = "none", value, note, part = "0%";
    bool        has = false, chosen = false, asks = false, bare = false;    // bare: there is no picture
    int         better = 0;
};

struct ShownAwardBox
{
    Rml::String name, picture = "none", part = "0%";
    int         at = 0;                     // its place in CareerScreen::awards
    bool        one = false, two = false, three = false;    // the levels that he has
    bool        has = false, chosen = false, bare = false;
};

class CareerPage
{
public:
    typedef std::function<std::string(const std::string&)> Text;

    CareerPage(Game& game, Text text) : m_game(game), m_text(text) {}
    void bind(Rml::DataModelConstructor& model);
    void opened();                          // it comes: his rank, nothing is asked
    bool refresh(Rml::DataModelHandle& model, const Rml::String& player);   // false: there is no career for this player
    bool there() const { return m_now.there; }

private:
    void fill(Rml::DataModelHandle& model, const Rml::String& player);
    void fillAwards();
    void fillWeapons();
    std::string grouped(long number) const;                 // 5120: "5 120"
    std::string number(double value, int places) const;
    std::string lasts(long seconds) const;                  // "25 min", "3 h"
    std::string named(const CareerAward& award) const;      // short, for its box
    std::string asks(const CareerNeed& need) const;         // "5 killed as Assault, in one round"
    std::string stands(const CareerNeed& need) const;       // "3 of 5"
    std::string since(const CareerLevel& level) const;
    std::string dayOf(int day) const;
    const CareerNeed* furthest(const CareerLevel& level) const;
    const CareerGun*  gun() const;

    Game&        m_game;
    Text         m_text;
    CareerScreen m_now;
    unsigned     m_version = 0;
    std::string  m_language;                // a text of the page: another one, and all of it is written anew
    bool         m_dirty = true;
    Rml::String  m_player;

    int          m_tab = 0, m_class = -1, m_gun = -1, m_award = -1;
    int          m_asked = 0;               // 1: to open the weapon, 2: to forget everything
    double       m_until = 0.0;

    // ---- what the page shows
    bool         m_shownThere = false;
    Rml::String  m_picture = "none", m_name, m_points, m_line, m_part = "0%", m_from, m_to, m_left, m_next = "none", m_nextName, m_nextOpens;
    Rml::String  m_toOpen, m_toOpenShort, m_lastTitle, m_lastPoints, m_order, m_facts, m_openName, m_openNote, m_fitsOf, m_summary;
    Rml::String  m_awardName, m_awardPicture = "none", m_awardSince, m_awardAbout;
    bool         m_mayOpen = false, m_asksOpen = false, m_asksForget = false, m_noWeapons = false, m_opensAll = false, m_awardHas = false;
    std::vector<ShownRank>      m_ranks;
    std::vector<ShownCareerRow> m_last, m_soon, m_classes, m_guns, m_rows, m_fits, m_levels, m_numbers, m_weapons, m_counts;
    std::vector<ShownAwardBox>  m_badges, m_medals, m_ribbons;
};

} // namespace modernmenu

#endif // MENU_MODERN_CAREERPAGE_H
