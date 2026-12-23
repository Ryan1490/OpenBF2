// [CHOSEN, not recovered] docs/records.md. What a man of the squad or of the side has done in this round, on the pages of the squad and of the commander
// (pages/record.rml). Part of ModernMenuUi.cpp's side (C++17, RmlUi).
#ifndef MENU_MODERN_RECORD_H
#define MENU_MODERN_RECORD_H

#include "ModernMenuGame.h"

#include <RmlUi/Core.h>

#include <functional>

namespace modernmenu {

struct ShownRecord                          // a line of it
{
    Rml::String name, value, part = "0%", mean = "0%";
    int         tone = 0;                   // 1: good, 2: bad, 3: little of it is left
};

class RecordBlock
{
public:
    typedef std::function<std::string(const std::string&)> Text;

    RecordBlock(Game& game, Text text) : m_game(game), m_text(std::move(text)) {}
    void bind(Rml::DataModelConstructor& model);
    void show(Rml::DataModelHandle& model, int player);     // before every picture of a page that has it; -1: of nobody

private:
    void fill(Rml::DataModelHandle& model);

    Game&        m_game;
    Text         m_text;
    RecordScreen m_now;
    unsigned int m_number = 0;
    int          m_player = -1;
    bool         m_on = false;
    Rml::String  m_about;
    std::vector<ShownRecord> m_deeds, m_loads, m_weapons, m_moments;
};

} // namespace modernmenu

#endif // MENU_MODERN_RECORD_H
