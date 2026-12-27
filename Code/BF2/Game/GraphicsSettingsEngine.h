// [CHOSEN, not recovered] docs/graphics-settings.md. Puts the list of Game/GraphicsSettings.h to work: reads and
// writes the values in the running game, follows the profile and the levels, and answers the page. Client only.
#ifndef GAME_GRAPHICSSETTINGSENGINE_H
#define GAME_GRAPHICSSETTINGSENGINE_H

#if !DEDICATED

#include "GraphicsSettings.h"

#include <list>

namespace dice {
namespace hfe {

class ConsoleObject;

namespace graphics {

// ---- what the engine reports ----

// What the player chose for the next start, before there is a window: "window", "borderless", "fullscreen" or nothing.
std::string screenModeAtStart();
bool ownsScreen();                          // exclusive full screen: Windows puts nothing together there

// The renderer that the player chose, also before there is a window: "d3d9" or "dx12". One choice for all profiles of the machine.
std::string   rendererAtStart();
std::string   rendererInUse();              // "d3d9", "dx11" or "dx12"; empty where the engine has only one
bool&         rendererByOptions();          // this process draws with what the options say, and not with what its command line or its environment did
RendererState rendererNow();

void started();                             // the renderer runs and the Default profile's video settings are read
void profileLoaded(const std::string& directory);   // below the profiles' folder, "0001"
bool profileChosen();                       // false on the login page, where only Default is in use
bool profileText(const std::string& file, std::string& text);        // a file beside that of the settings
void keepProfileText(const std::string& file, const std::string& text);
void writeNow();                            // what is still to be written; else a second after the last change
void stopping();

void levelBegins();                         // right before ECCore 2: what waited for this level goes to the renderer

// Around the mod's GameLogicInit.con, at the start of every level: what it leaves changed is the mod's value.
void modScriptsBegin();
void modScriptsEnd();
void modIsRead();                           // openbf2.con has been run again, now that the renderer knows its lines: what it says of a setting is the mod's value
void levelLoaded();
bool levelLoading();                        // between the two

// Once per frame, `seconds` after the last one. `playing` while a level is drawn, `atMenu` in the main menu with
// no game behind it.
void frame(float seconds, bool playing, bool atMenu);

// ---- what the page asks ----

bool active();                              // false before started() and with OPENBF2_GRAPHICS_SETTINGS=0

std::string value(int setting);             // as it will be: what waits for the next level included
bool        waits(int setting);             // chosen, not in force yet
bool        available(int setting);
bool        lightenedNow(int setting);      // by the level or the wanted frame rate
std::vector<std::string> offered(int setting);

void   choose(int setting, const std::string& value);
void   choosePreset(Preset preset);
void   forgetAll();                         // back to Automatic and the mod's values, for what draws the picture
void   forget(const std::vector<int>& which);       // each back to the value of the mod or of the game
Preset preset();                            // Custom as soon as a value differs from the chosen one
Preset automaticPreset();                   // what Automatic stands for on this machine

// A new resolution or screen mode goes back by itself unless it is confirmed.
bool  confirming(float& secondsLeft);
void  confirm(bool keep);

struct Status
{
    float        framesPerSecond;
    unsigned int videoMegabytesUsed, videoMegabytes;    // 0 unknown
};
Status status();
std::string cardName();                         // of the graphics card; empty: not known

// What the engine has beside this list, "openbf2.shaderCache.state": empty, or false, without it.
std::string engineValue(const char* property);
bool        engineRun(const char* command);

std::list<ConsoleObject*>& consoleObjects();     // openbf2.graphics.*, for Core/ModuleRegistry.cpp

} // namespace graphics
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
#endif // GAME_GRAPHICSSETTINGSENGINE_H
