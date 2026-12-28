// [CHOSEN, not recovered] docs/modern-menu.md. What ModernMenuBridge.cpp uses of ModernMenuGame.cpp.
#ifndef MENU_MODERN_GAME_ENGINE_H
#define MENU_MODERN_GAME_ENGINE_H

#include <string>

namespace modernmenu { class Game; }

namespace dice {
namespace hfe {
namespace modern {

modernmenu::Game& engineGame();

// openbf2.maps.exportCards: Page::Sheet has the main menu while there are cards left. After each frame of it; `save` is that of
// RendMisc/OverlayFrame.h.
bool sheetsWanted();
void sheetDrawn(bool (*save)(const char* file, int widest), int width);

// The game runs below the loading page, which waits for the player: the pictures of the level are made by then.
bool pageWaits();
void stopWaiting();

// A game is left: its page is there first, then leaveNow() ends the game. leavingGame() is for one that ends by itself, by a server
// that is gone for example: BF2Engine::shutdownGame tells it before anything is taken down, and how far it is.
bool pageLeaves();
std::string levelNamed();                       // the level that is there, in small letters
void leaveNow();

// levelEnds() of ModernMenuBridge.h is under way: the page of the next load, until that has a menu of its own.
bool levelChanges();
bool pageFades();                               // the picture before it is still in the one that is drawn

// A match was asked for: the loading page is there first, then beginNow() starts it. The page stays until the load has a menu
// of its own (begun()), or until the main menu has a message to tell.
bool pageBegins();
void beginNow();
void begun();

} // namespace modern
} // namespace hfe
} // namespace dice

#endif // MENU_MODERN_GAME_ENGINE_H
