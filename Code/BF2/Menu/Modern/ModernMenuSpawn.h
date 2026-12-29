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
    Rml::String kind, name, icon;
    Rml::String worn;                           // what is on it, in words
    std::vector<Rml::String> badges;            // and in pictures: the sight, the colours, what is at the muzzle
    bool        opens = false;                  // there is something else to choose, or to put on it
    Rml::String key;                            // that takes it in the hands; empty: none, or one with a long name
    bool        open = false, narrow = false;   // narrow: a word that is too long for the letters of the others
};

struct ShownItem
{
    Rml::String name, icon, why;                // why: it cannot be had
    bool        chosen = false, narrow = false, opens = false;
};

struct ShownFit
{
    Rml::String id, name;                       // id: none for "nothing"
    bool        chosen = false, off = false;    // off: it cannot be had
    bool        opens = false;                  // but he may open it now
};

struct ShownFits                                // of one type, for the weapon that is chosen
{
    Rml::String           type;
    std::vector<ShownFit> fits;
};

struct ShownWhere
{
    Rml::String name, icon = "none", more;      // more: which one of them it is, or how many there are
    bool        chosen = false, open = true, lands = false;
    int         place = 0;                      // of SpawnScreen::places: the one that a press takes, which is the next one where one of them is chosen already
};

struct ShownWheres                              // of one kind
{
    Rml::String             name;
    std::vector<ShownWhere> places;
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

struct ShownSaid
{
    Rml::String text;
    int         from = 0;                       // SpawnLine::From
};
inline bool operator==(const ShownSaid& a, const ShownSaid& b) { return a.text == b.text && a.from == b.from; }

class Spawn
{
public:
    typedef std::function<std::string(const std::string&)> Text;

    typedef std::function<void(const char* field)> TypeIn;          // that field gets the keyboard once it is there
    typedef std::function<Rml::Element*(const char* id)> Find;      // on the page that is there

    Spawn(Game& game, Card& card, Text text, TypeIn typesIn, Find find)
        : m_game(game), m_card(card), m_text(std::move(text)), m_typesIn(std::move(typesIn)), m_find(std::move(find)) {}

    void bind(Rml::DataModelConstructor& model);
    void use(Rml::DataModelHandle model) { m_model = model; }
    void opened();                              // its page has been loaded
    void refresh(bool here);                    // before every frame. `here`: its own page has the screen, not the one beside it
    const SpawnScreen& now() const { return m_now; }
    void again() { m_next = 0.0; }              // he has done something: what comes of it is there with the next picture
    bool back();                                // Escape. False: it is for the page itself
    void talk(int to);                          // SpawnLine::From: a line to write to them is opened
    bool talks() const { return m_talks || m_names; }       // he is writing: to the others, or the name of a squad that he is about to make
    void without(std::function<bool(const std::string&)> taken) { m_taken = std::move(taken); }      // keys that the page needs for something else
    bool sends();                               // Enter. False: nothing was being written
    void go(bool byKey = false);                // the large button, and Enter, which never takes it back: whoever presses it twice still wants to come in

private:
    void fillItems();
    void open(int slot);                        // in SpawnScreen::slots; -1: none
    void look();
    void trims();
    void view();                                // the thing in three dimensions
    template <class T> void put(T& where, const T& value, const char* name)
    {
        if (where == value)
            return;
        where = value;
        m_model.DirtyVariable(name);
    }
    template <class T> void put(std::vector<T>& where, std::vector<T>& with, const char* name);

    Game&                m_game;
    int                  m_near = 0;            // SpawnPlace::group that the map has come close to
    Card&                m_card;
    Text                 m_text;
    TypeIn               m_typesIn;
    Find                 m_find;
    bool                 shows();           // a weapon stands on this page while he chooses it
    SpawnView            m_view;
    float                m_fromX = 0.0f, m_fromY = 0.0f;            // where the mouse was when it turned the thing last
    Rml::DataModelHandle m_model;
    SpawnScreen          m_now;
    double               m_next = 0.0;          // when the match is looked at again
    bool                 m_here = false;
    int                  m_open = -1;           // ObjectTemplate.itemIndex, as the places of another class are others
    int                  m_over = -1;           // the row of the mates that the pointer is on

    // What cannot be undone is pressed twice: this has been pressed once, and is asked for until then.
    bool sure(const char* what);
    std::string          m_asks;
    double               m_asksUntil = 0.0;

    Rml::String m_men, m_otherMen, m_otherBanner = "none", m_sideText, m_endText, m_always;
    bool        m_mayEnd = false, m_mayRoam = false, m_mayClose = false, m_alone = false, m_asksSide = false, m_asksEnd = false;
    std::string m_slotKeys[10];                 // by SpawnSlot::slot
    Rml::String m_army, m_banner = "none", m_other, m_squad, m_go = "none", m_waits, m_hint, m_itemsOf, m_weight, m_weightPart = "0%";
    bool        m_views = false;
    bool        m_choosing = false, m_ready = false, m_asked = false, m_alive = false, m_weighed = false, m_heavy = false;
    std::vector<ShownClass> m_classes;
    std::vector<ShownSlot>  m_slots;
    std::vector<ShownItem>  m_items;
    std::vector<ShownFits>  m_fits;
    std::vector<ShownWheres> m_where;
    bool        m_lost = false;
    std::vector<ShownMate>  m_mates;
    std::vector<ShownSquad> m_squads;
    bool                    m_squadless = false, m_mayJoin = true, m_squadsFull = false, m_canCommand = false, m_commands = false, m_leads = false, m_locked = false;
    Rml::String             m_commander;
    std::vector<ShownSaid>  m_lines;
    bool                    m_talks = false;
    bool                    m_names = false;
    Rml::String             m_newName;
    bool makes();                               // that squad. False: he was not naming one
    std::function<bool(const std::string&)> m_taken;
    std::string             m_keys[3];          // his keys to write to all, to his side and to his squad
    int                     m_to = SpawnLine::All;
    Rml::String             m_words, m_toText, m_talkKeys, m_question;
};

} // namespace modernmenu

#endif // MENU_MODERN_SPAWN_H
