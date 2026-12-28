// [CHOSEN, not recovered] docs/arsenal.md. The page of the weapons (pages/arsenal.rml), beside the one on which he chooses where he comes in: a weapon in
// large, what can go on it, and what that changes. He tries things here; what he takes with him changes with one button. Part of ModernMenuUi.cpp's
// side (C++17, RmlUi).
#ifndef MENU_MODERN_ARSENAL_H
#define MENU_MODERN_ARSENAL_H

#include "ModernMenuGame.h"

#include <RmlUi/Core.h>

#include <functional>

namespace modernmenu {

// As every page writes them: "34", "3 \xC3\x97 12", "0.22 s". The name is that of the text "fact.<name>".
const char* factName(dice::hfe::arsenal::Fact fact);
std::string modesTold(const std::function<std::string(const std::string&)>& text, const dice::hfe::arsenal::Facts& facts);
std::string factTold(const std::function<std::string(const std::string&)>& text, dice::hfe::arsenal::Fact fact, const dice::hfe::arsenal::Facts& facts);
// What the number is called for such a thing: a grenade has no speed of a bullet.
std::string factCalled(const std::function<std::string(const std::string&)>& text, dice::hfe::arsenal::Fact fact, const dice::hfe::arsenal::Facts& facts);
std::string fitCalled(const std::function<std::string(const std::string&)>& text, const SpawnFit& fit);
std::string wornTold(const std::function<std::string(const std::string&)>& text, const std::vector<SpawnFit>& fits);         // "ACOG, Desert": what is on the weapon

struct ShownArm                             // a place of his kit, or a weapon that could be there
{
    Rml::String name, kind, icon = "none", key, why;
    Rml::String worn;                       // what is on it
    std::vector<Rml::String> badges;        // and in pictures
    bool        chosen = false, held = false, off = false;       // held: he has it now
};

struct ShownPart                            // an accessory; id: empty for "nothing"
{
    Rml::String id, name, icon = "none";
    Rml::String left;                       // "17/25": it opens with the use of the weapon
    bool        chosen = false, off = false;
};

struct ShownParts
{
    Rml::String            type;
    std::vector<ShownPart> parts;
};

struct ShownStat
{
    Rml::String name, before, after, part = "0%", from = "0%", gain = "0%";        // the bar that both have, then what one of them has more
    int         better = 0;
    bool        plain = false;              // words: there is no bar
};

struct ShownStroke                          // of the picture of the damage
{
    Rml::String left = "0px", top = "0px", width = "0px", turn = "rotate(0deg)";
    bool        other = false;              // of what it is compared with
};

struct ShownLabel                           // of a piece, with a line to where it is
{
    Rml::String type, name, left = "0px", top = "0px", lineLeft = "0px", lineTop = "0px", line = "0px";
    bool        worn = false, there = false;
};

class ArsenalPage
{
public:
    typedef std::function<std::string(const std::string&)> Text;
    typedef std::function<Rml::Element*(const char* id)>   Find;    // on the page that is there

    ArsenalPage(Game& game, Text text, Find find) : m_game(game), m_text(std::move(text)), m_find(std::move(find)) {}

    void bind(Rml::DataModelConstructor& model);
    void use(Rml::DataModelHandle model) { m_model = model; }
    void opened();
    void refresh(const SpawnScreen& spawn, double now);             // before every frame
    void leaves();

private:
    void open(int slot);
    void fillArms();
    void fillParts();
    void fillStats();
    void fillLabels();
    void view();
    void tour(double now);
    std::string value(dice::hfe::arsenal::Fact fact, const dice::hfe::arsenal::Facts& facts) const;
    std::string number(double value, int places) const;
    std::string fitName(const SpawnFit& fit) const;
    const SpawnSlot* slot() const;
    const SpawnItem* tried() const;
    ArsenalThing over() const;              // what the pointer is on, as it would be; without `item`: nothing
    template <class T> void put(T& where, const T& value, const char* name)
    {
        if (where == value)
            return;
        where = value;
        m_model.DirtyVariable(name);
    }

    Game&                m_game;
    Text                 m_text;
    Find                 m_find;
    Rml::DataModelHandle m_model;
    SpawnScreen          m_now;
    std::string          m_kit;             // whose places these are: another side or class begins anew
    int                  m_slot = 0;        // SpawnSlot::slot
    ArsenalThing         m_held, m_tried, m_pinned;                 // pinned: what all others are compared with; without `item`: what he has
    std::string          m_overArm, m_overPart;
    ArsenalSheet         m_sheet, m_base, m_overSheet;
    std::string          m_said;            // what the numbers on the page are of
    double               m_next = 0.0;
    double               m_tourAt = 0.0;    // OPENBF2_ARSENAL_TOUR: when the next one is shown, and which that is
    std::vector<std::string> m_tourLeft;    // "<weapon>" or "<weapon> <accessory>"
    std::string          m_tourOf;          // the place whose weapons those are
    SpawnView            m_view;
    float                m_fromX = 0.0f, m_fromY = 0.0f;

    Rml::String m_name, m_about, m_otherOf, m_statsOf, m_take, m_back, m_reach[3], m_ofTried, m_ofOther;
    bool        m_differs = false, m_mayTake = false, m_pins = false, m_views = false, m_known = false, m_opens = false;
    std::vector<ShownArm>    m_places, m_arms;
    std::vector<ShownParts>  m_parts;
    std::vector<ShownStat>   m_stats;
    std::vector<ShownStroke> m_strokes;
    std::vector<ShownLabel>  m_labels;
};

} // namespace modernmenu

#endif // MENU_MODERN_ARSENAL_H
