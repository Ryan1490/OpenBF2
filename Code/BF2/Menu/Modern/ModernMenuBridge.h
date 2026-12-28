// [CHOSEN, not recovered] docs/graphics-settings.md. The engine side of the pages drawn with RmlUi: when they are shown,
// what the keyboard and the mouse do meanwhile, and their way to the settings. Windows client only; elsewhere, and
// without the files of the pages, the functions do nothing.
#ifndef MENU_MODERN_BRIDGE_H
#define MENU_MODERN_BRIDGE_H

#if !DEDICATED

#if defined(_WIN32)
#include <windows.h>
#endif

namespace dice {
namespace hfe {
namespace modern {

#if defined(_WIN32)

void start();                               // the renderer runs
void stop();                                // while the Direct3D device still lives

// Every message of the game window, before the game looks at it. True when the page took it.
bool windowMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

// True while the page has the keyboard and the mouse, and until the key that closed it is up again.
bool holdsInput();

// The page of the spawn holds the input, but as on the screen of the mod the key of the console opens that, and it has the keyboard then.
bool leavesConsole();

// True while a page over the running game has Windows' pointer: the game must neither take the mouse back nor hide the arrow.
bool holdsPointer();

// The arrow of a menu frame: Windows' own on these pages, else `original`, that of the menu which is drawn. An HCURSOR.
void* arrow(void* original);

// docs/modern-menu.md. The original main menu, its loading screen and its end of a round are neither drawn nor run.
bool replacesMenu();
bool loadsLevel();          // the page of a level that is loaded has the screen
bool loadingSettled();      // the loading page has read its pictures
// A load does not come back to the loop that reads the messages of Windows. Those of the mouse, and the plain keys, are for its page:
// they are read with its pictures. No other one is, as the game is in the middle of its work.
void readLoadingInput();
bool loadingInUse();        // the player moves something on that page: it may cost the load a little more
// The seconds that the loop of the game gives a picture, `wanted` by itself. A page of the main menu follows the screen instead: this
// waits for its next picture, and answers 0, or answers what that screen takes.
double pace(double wanted);
void rest(double seconds);                      // for about so long, never longer
bool openPause();                           // the menu key in a game; false when the original menu is to answer it
void closePause();
void leavingGame(int part);                 // the game is being taken down, `part` percent of it: a page says so meanwhile
void levelEnds(double share);               // its level is, 0 to 1 of it, by the main loop alone: the page of the next one is there from the beginning
void loadOpens();                           // and from here on the load has a menu of its own
void runCommandLine();                      // once per frame of the main menu (ModernMenuGame.cpp)

#else

inline void start() {}
inline void stop() {}
inline bool holdsInput() { return false; }
inline bool leavesConsole() { return false; }
inline bool holdsPointer() { return false; }
inline bool replacesMenu() { return false; }
inline bool loadsLevel() { return false; }
inline bool loadingSettled() { return true; }
inline void readLoadingInput() {}
inline bool loadingInUse() { return false; }
inline double pace(double wanted) { return wanted; }
inline void rest(double) {}
inline bool openPause() { return false; }
inline void closePause() {}
inline void leavingGame(int) {}
inline void levelEnds(double) {}
inline void loadOpens() {}
inline void runCommandLine() {}

#endif

} // namespace modern
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
#endif // MENU_MODERN_BRIDGE_H
