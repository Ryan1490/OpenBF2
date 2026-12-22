// [CHOSEN, not recovered] docs/kits.md. The page on which a player chooses where and with what he comes into the game
// (pages/spawn.rml), in place of the spawn screen that the mod draws with the HUD. Part of ModernMenuUi.cpp's side (C++17, RmlUi).
#ifndef MENU_MODERN_SPAWN_H
#define MENU_MODERN_SPAWN_H

#include "ModernMenuCard.h"

namespace modernmenu {

struct ShownClass
{
    Rml::String name, icon;
    bool        chosen = false;
};

struct ShownSlot
{
    Rml::String kind, name, icon, count;        // count: how many things there are to choose from; empty: only this one
    bool        open = false, narrow = false;   // narrow: a word that is too long for the letters of the others
};

struct ShownItem
{
    Rml::String name, icon, why;                // why: it cannot be had
    bool        chosen = false, narrow = false;
};

struct ShownWhere
{
    Rml::String name;
    bool        chosen = false, open = true;
};

struct ShownMate
{
    Rml::String name, icon;
    bool        alive = false, leader = false;
};

struct ShownSquad
{
    Rml::String name, members;
    bool        open = true;
};

class Spawn
{
public:
    typedef std::function<std::string(const std::string&)> Text;

    Spawn(Game& game, Card& card, Text text) : m_game(game), m_card(card), m_text(std::move(text)) {}

    void bind(Rml::DataModelConstructor& model);
    void use(Rml::DataModelHandle model) { m_model = model; }
    void opened();                              // its page has been loaded
    void refresh();                             // before every frame
    bool back();                                // Escape. False: it is for the page itself
    void go();                                  // the large button, and Enter

private:
    void fillItems();
    void open(int slot);                        // in SpawnScreen::slots; -1: none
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
    Text                 m_text;
    Rml::DataModelHandle m_model;
    SpawnScreen          m_now;
    int                  m_open = -1;           // ObjectTemplate.itemIndex, as the places of another class are others

    Rml::String m_army, m_banner = "none", m_other, m_squad, m_go, m_hint, m_itemsOf, m_weight, m_weightPart = "0%";
    bool        m_choosing = false, m_ready = false, m_asked = false, m_alive = false, m_weighed = false, m_heavy = false;
    std::vector<ShownClass> m_classes;
    std::vector<ShownSlot>  m_slots;
    std::vector<ShownItem>  m_items;
    std::vector<ShownWhere> m_where;
    std::vector<ShownMate>  m_mates;
    std::vector<ShownSquad> m_squads;
    bool                    m_squadless = false, m_canCommand = false, m_commands = false;
    Rml::String             m_commander;
};

} // namespace modernmenu

#endif // MENU_MODERN_SPAWN_H
