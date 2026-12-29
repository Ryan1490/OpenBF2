// [CHOSEN, not recovered] docs/pages.md, "What is heard". Every press on a page, and the pointer on something that can be pressed: the page itself says what it was
// where it knows (Game::say), and the rest is told apart here by what stands there. Which sound that is, contents.con says, and a mod for each button.
#ifndef MENU_MODERN_SOUNDS_H
#define MENU_MODERN_SOUNDS_H

#include <RmlUi/Core.h>

#include <string>

namespace modernmenu {

class Game;

class Sounds final : public Rml::EventListener
{
public:
    explicit Sounds(Game& game) : m_game(game) {}
    void listen(Rml::Context& context);         // once, for as long as the context is there
    void ProcessEvent(Rml::Event& event) override;

private:
    Game&         m_game;
    int           m_before = 0;                 // Game::said when the press began
    Rml::String   m_over;                       // the address of what the pointer is on
    double        m_overAt = -1.0;
};

} // namespace modernmenu

#endif // MENU_MODERN_SOUNDS_H
