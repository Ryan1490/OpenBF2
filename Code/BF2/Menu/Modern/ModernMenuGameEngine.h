// [CHOSEN, not recovered] docs/modern-menu.md. What ModernMenuBridge.cpp uses of ModernMenuGame.cpp.
#ifndef MENU_MODERN_GAME_ENGINE_H
#define MENU_MODERN_GAME_ENGINE_H

namespace modernmenu { class Game; }

namespace dice {
namespace hfe {
namespace modern {

modernmenu::Game& engineGame();

} // namespace modern
} // namespace hfe
} // namespace dice

#endif // MENU_MODERN_GAME_ENGINE_H
