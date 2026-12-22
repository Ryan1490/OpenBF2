// [CHOSEN, not recovered] docs/kits.md. What the spawn page shows and does, on the engine's side. The HUD of the mod stays in the
// mode of its own spawn screen (BF2HudManager, mode 1) and decides when it opens; it is not drawn while the page is there.
#ifndef MENU_MODERN_SPAWNING_H
#define MENU_MODERN_SPAWNING_H

#include "ModernMenuGame.h"

#include <functional>

namespace dice {
namespace hfe {
namespace modern {
namespace spawning {

struct Help                                     // of ModernMenuGame.cpp
{
    std::function<std::string(const std::string& path)> picture;                                // of Menu/HUD/Texture
    std::function<std::string(const std::string& key, const std::string& otherwise)> text;      // of the game's own words
};

// Asked once for each picture of the game: whether the page has the screen. `wanted`: the player has chosen ours.
bool frame(bool wanted);
bool shown();
void stop();                                    // the page cannot be drawn: the screen of the mod comes back

modernmenu::SpawnScreen screen(const std::shared_ptr<const modernmenu::MapCard>& card, const Help& help);
void side(int team);
void kit(int place);
void item(int slot, const std::string& name);
void at(int group);
void squad(int id);                             // to join it; 0: to make one; -1: to leave his
void command(bool takes);                       // to apply for commander, or to resign
void look(int player);                          // over the shoulder of this mate; -1: back to the place
void now(bool wants);
void close();

} // namespace spawning
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // MENU_MODERN_SPAWNING_H
