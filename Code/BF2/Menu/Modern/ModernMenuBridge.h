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

// True while a page over the running game has Windows' pointer: the game must neither take the mouse back nor hide the arrow.
bool holdsPointer();

// The arrow of a menu frame: Windows' own on these pages, else `original`, that of the menu which is drawn. An HCURSOR.
void* arrow(void* original);

// docs/modern-menu.md. The original main menu, its loading screen and its end of a round are neither drawn nor run.
bool replacesMenu();
bool loadsLevel();          // the page of a level that is loaded has the screen
bool loadingSettled();      // the loading page has read its pictures
bool openPause();                           // the menu key in a game; false when the original menu is to answer it
void closePause();
void runCommandLine();                      // once per frame of the main menu (ModernMenuGame.cpp)

#else

inline void start() {}
inline void stop() {}
inline bool holdsInput() { return false; }
inline bool holdsPointer() { return false; }
inline bool replacesMenu() { return false; }
inline bool loadsLevel() { return false; }
inline bool loadingSettled() { return true; }
inline bool openPause() { return false; }
inline void closePause() {}
inline void runCommandLine() {}

#endif

} // namespace modern
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
#endif // MENU_MODERN_BRIDGE_H
