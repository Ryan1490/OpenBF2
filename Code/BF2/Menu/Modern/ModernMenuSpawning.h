// [CHOSEN, not recovered] docs/kits.md. What the spawn page shows and does, on the engine's side. The HUD of the mod stays in the
// mode of its own spawn screen (BF2HudManager, mode 1) and decides when it opens; it is not drawn while the page is there.
#ifndef MENU_MODERN_SPAWNING_H
#define MENU_MODERN_SPAWNING_H

#include "ModernMenuGame.h"

#include <functional>

namespace dice {
namespace hfe {
namespace world { class IPlayer; }
namespace modern {
namespace spawning {

struct Help                                     // of ModernMenuGame.cpp
{
    std::function<std::string(const std::string& path)> picture;                                // of Menu/HUD/Texture
    std::function<std::string(const std::string& key, const std::string& otherwise)> text;      // of the game's own words
};

// HudChat: a line that it is about to show, with the name of who says it. The HUD is not drawn while the page is there. `player` 0: the game.
void heard(const std::wstring& text, world::IPlayer* player, bool squad);
void asked(const std::wstring& text);           // likewise: a question to him, then a line that says which keys answer it

// Asked once for each picture of the game: whether the page has the screen. `wanted`: the player has chosen ours. `scores`: he holds the key
// of the scores, which are the HUD's; the page is back when he lets go of it.
bool frame(bool wanted, bool scores);
bool shown();
void stop();                                    // the page cannot be drawn: the screen of the mod comes back

modernmenu::SpawnScreen screen(const std::shared_ptr<const modernmenu::MapCard>& card, const Help& help);
void side(int team);
void kit(int place);
void item(int slot, const std::string& name);
void fit(int slot, const std::string& accessory);       // on the weapon of that place, or off it
void at(int group);
void squad(int id);                             // to join it; 0: to make one; -1: to leave his
void lock(bool locks);                          // the squad that he leads
void command(bool takes);                       // to apply for commander, or to resign
void answer(bool yes);                          // SpawnScreen::question
void say(int to, const std::string& text);      // modernmenu::SpawnLine::From; `text` as the game keeps it
void look(int player);                          // over the shoulder of this mate; -1: back to the place
bool views();                                   // whether a thing can stand before him in three dimensions
void view(const modernmenu::SpawnView& view);   // in the next picture alone
void now(bool wants);
void close();

} // namespace spawning
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // MENU_MODERN_SPAWNING_H
