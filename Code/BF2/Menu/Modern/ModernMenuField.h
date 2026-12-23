// [CHOSEN, not recovered] docs/squads.md. What our pages show over the match while he plays (pages/field.rml): the squad of the player.
// It lies in a context of its own, whose document stays: coming back from a page reads nothing. Part of ModernMenuUi.cpp's side
// (C++17, RmlUi).
#ifndef MENU_MODERN_FIELD_H
#define MENU_MODERN_FIELD_H

#include "ModernMenuGame.h"

#include <RmlUi/Core.h>

#include <functional>

namespace modernmenu {

struct ShownComrade
{
    Rml::String name, icon, told, health;
    int         state = 0;                  // dice::hfe::squads::State
    bool        whole = false, talks = false;           // whole: more than a bar
};

class Field
{
public:
    typedef std::function<std::string(const std::string&)> Text;

    Field(Game& game, Text text) : m_game(game), m_text(std::move(text)) {}
    ~Field();

    bool start();                               // false: it cannot be shown
    void dress();                               // the style, the words or the mod's own page are others
    bool update(int width, int height, float ratio, double now);        // false: there is nothing to draw
    void render() { m_context->Render(); }

private:
    void look();
    bool load();

    Game&                     m_game;
    Text                      m_text;
    Rml::Context*             m_context = nullptr;
    Rml::ElementDocument*     m_document = nullptr;
    Rml::DataModelHandle      m_model;
    std::vector<ShownComrade> m_mates;
    Rml::String               m_says;                                  // to whom he talks
    bool                      m_down = false;                          // he lies there
    bool                      m_roams = false;                         // or is dead and flies about
    Rml::String               m_left, m_part = "0%", m_medic, m_giveKey, m_gives = "0%";
    template <class T> void put(T& where, const T& value, const char* name)
    {
        if (where == value)
            return;
        where = value;
        m_model.DirtyVariable(name);
        m_changed = true;
    }
    double                    m_next = 0.0;
    float                     m_ratio = 0.0f;
    bool                      m_shown = false, m_changed = true, m_moves = false;       // moves: somebody talks, which is drawn alive
};

} // namespace modernmenu

#endif // MENU_MODERN_FIELD_H
