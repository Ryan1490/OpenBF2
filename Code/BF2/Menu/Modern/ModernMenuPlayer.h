// [CHOSEN, not recovered] docs/graphics-settings.md, "Sound and controls". The engine side of the sound and controls pages:
// the values of the player's profile, and the capture of a key. Windows client only.
#ifndef MENU_MODERN_PLAYER_H
#define MENU_MODERN_PLAYER_H

#include "ModernMenuUi.h"

namespace dice {
namespace hfe {
namespace modern {
namespace player {

void begin();                               // the page opens: the edited copies of the control maps are those in use
void end();                                 // it closes: the profile is written if something changed
void frame();                               // while it is shown: looks for the key that is waited for
void offerKeys();                           // once for each profile: a second key for yes and for no, docs/squads.md

std::vector<modernmenu::SettingRow> sound();
std::vector<modernmenu::SettingRow> play(bool hud);      // General.con: what is seen of it on the screen, or the rest
std::vector<modernmenu::SettingRow> controls();             // of the chosen control map
void step(const std::string& name, int direction);
void slide(const std::string& name, float fraction, bool done);
void reset(const std::string& tab);

std::vector<std::string> maps();
std::string map();
void chooseMap(const std::string& name);
const char kCommander[] = "Commander";      // of maps(): no map of the game, but the keys of our page for him (docs/commander.md)
std::vector<modernmenu::BindingRow> bindings();
void bind(const std::string& name, bool second);            // the next key, button or stick is taken
void clear(const std::string& name, bool second);
bool capturing();                           // the keyboard and the mouse belong to the capture
std::string keyOf(const std::string& action);       // of a soldier's action, as BindingRow::first
// The map of a page goes with the keys that he walks with, and with the arrows.
void walks(bool on);                                // once for each picture; on: a page of the match is there, and nothing is being written
bool walksWith(unsigned int key);
void walk(double& across, double& down);            // -1 to 1
bool offers(const std::string& group);      // whether the settings below that heading belong to the keys that are chosen: those of a soldier on foot, of the commander
bool canExchange();                         // the action that lost its key can have the one its thief had
void exchange();
std::string notice(std::string& about);     // the name of a text, and of the action it is about

} // namespace player
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // MENU_MODERN_PLAYER_H
