// [CHOSEN, not recovered] docs/commander.md, "The right button". What can be done at a place of the map, beside the pointer: orders, and what falls out of the sky or
// looks from there. The page that has the map says what is in it (ModernMenuCommand.cpp, ModernMenuSquad.cpp). Part of ModernMenuUi.cpp's side (C++17, RmlUi).
#ifndef MENU_MODERN_MAPMENU_H
#define MENU_MODERN_MAPMENU_H

#include <RmlUi/Core.h>

#include <functional>
#include <string>
#include <vector>

namespace modernmenu {

struct MenuWho                              // to whom: a squad, or one man of his own
{
    Rml::String name, colour = "#5ab4ff";
    int         id = 0;
    bool        on = false;
};

struct MenuDeed                             // an order, or something that is used there
{
    Rml::String icon = "none", name, told;  // told: why not, or how long
    int         id = 0;
    bool        off = false, waits = false; // waits: it cannot be had now, but it will come back
    bool        on = false;                 // he has it in his hand: the next press on the map
};

bool same(const std::vector<MenuWho>& a, const std::vector<MenuWho>& b);
bool same(const std::vector<MenuDeed>& a, const std::vector<MenuDeed>& b);

class MapMenu
{
public:
    enum Press { Who, Order, Means, Mark, Word };           // Mark: he has seen something there; Word: what he says to them over the radio

    explicit MapMenu(std::function<Rml::Element*(const char* id)> find) : m_find(std::move(find)) {}

    void bind(Rml::DataModelConstructor& model);
    void use(Rml::DataModelHandle model) { m_model = model; }

    // At a place of the page, pixels. What is pressed goes to `pressed`; it closes after an order and after something that is used.
    void open(double left, double top, const std::string& title, const std::function<void(Press what, int id)>& pressed);
    void fill(const std::string& hint, const std::vector<MenuWho>& who, const std::vector<MenuDeed>& deeds, const std::string& meansOf, const std::vector<MenuDeed>& means);
    void also(const std::string& marksOf, const std::vector<MenuDeed>& marks, const std::string& wordsOf, const std::vector<MenuDeed>& words);
    bool close();                           // false: it was not open
    bool isOpen() const { return m_open; }
    void place(Rml::Vector2i size);         // with every picture: all of it is seen, whatever its size

private:
    void press(Press what, int at);

    std::function<Rml::Element*(const char*)> m_find;
    Rml::DataModelHandle                      m_model;
    std::function<void(Press, int)>           m_pressed;
    double                                    m_at[2] = { 0.0, 0.0 };
    bool                                      m_open = false;
    const std::vector<MenuDeed>& listOf(Press what) const { return what == Order ? m_deeds : what == Means ? m_means : what == Mark ? m_marks : m_words; }
    Rml::String                               m_title, m_hint, m_meansOf, m_marksOf, m_wordsOf;
    std::vector<MenuWho>                      m_who;
    std::vector<MenuDeed>                     m_deeds, m_means, m_marks, m_words;
};

} // namespace modernmenu

#endif // MENU_MODERN_MAPMENU_H
