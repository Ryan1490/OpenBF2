// [CHOSEN, not recovered] docs/kits.md. What the spawn page shows and does, on the engine's side. The HUD of the mod stays in the
// mode of its own spawn screen (BF2HudManager, mode 1) and decides when it opens; it is not drawn while the page is there.
#ifndef MENU_MODERN_SPAWNING_H
#define MENU_MODERN_SPAWNING_H

#include "ModernMenuGame.h"

#include <functional>

namespace dice {
namespace hfe {
namespace world { class IObjectTemplate; class IPlayer; }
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
void fell(world::IPlayer* killer, world::IPlayer& victim, const std::string& weapon, const std::string& picture);     // likewise: weapon, a key of the game's words
void radioed(const std::wstring& text, world::IPlayer* player);
void told(const std::string& who, const std::string& what, int tone);          // likewise what the pages themselves tell him, both as FieldMessage has them: 1 of his side, 2 bad news
std::vector<modernmenu::FeedLine> feed(const Help& help);            // what of it is not old yet

// Asked once for each picture of the game: whether the page has the screen. `wanted`: the player has chosen ours. `scores`: he holds the key
// of the scores, which are the HUD's; the page is back when he lets go of it.
bool frame(bool wanted, bool scores);
bool shown();
bool waits(std::string& army);                  // he is on that page to come in: of which army
bool interfaceDrawn();                          // a film or a picture may be without the HUD
void stop();                                    // the page cannot be drawn: the screen of the mod comes back

modernmenu::SpawnScreen screen(const std::shared_ptr<const modernmenu::MapCard>& card, const Help& help);
std::string classOf(world::IPlayer& player, const Help& help, std::string& icon);       // as the mod calls it, and its picture
std::string classCalled(int team, int place, const Help& help, std::string& icon);      // likewise, of a side; empty: it has none
std::string weaponName(const std::string& item, const Help& help);
std::string weaponPicture(const std::string& item, const Help& help);
std::string vehicleCalled(const std::string& name, const Help& help, std::string& picture);     // by its template
std::vector<modernmenu::CardPerson> people(const Help& help);        // his side on the map
float groundAt(float x, float z);
bool emptyNear(double x, double z, double within, double& east, double& north);         // the vehicle with nobody in it that is nearest to there, as the map shows them
std::string plainName(const std::string& item);                                         // "usrif_m4" is "M4": better than no name
modernmenu::ArsenalThing stands(int slot);              // what he has in that place of his kit now, with what is on it
modernmenu::ArsenalThing asItComes(int slot, const std::string& item);       // a weapon that he does not have, with what the mod has put on it
modernmenu::ArsenalThing pressed(const modernmenu::ArsenalThing& thing, const std::string& fit);    // that goes on it, or off
std::vector<modernmenu::SpawnFit> fits(const modernmenu::ArsenalThing& thing);
const world::IObjectTemplate* templateOf(const modernmenu::ArsenalThing& thing);
void equip(const modernmenu::ArsenalThing& thing);      // he has it from now on
void side(int team);
void kit(int place);
void item(int slot, const std::string& name);
void fit(int slot, const std::string& accessory);       // on the weapon of that place, or off it
void at(int group);
void squad(int id);                             // to join it; 0: to make one; -1: to leave his
void squadNamed(const std::string& name);       // to make one that he has named; empty: with the next name of the game
void lock(bool locks);                          // the squad that he leads
void command(bool takes);                       // to apply for commander, or to resign
void answer(bool yes);                          // SpawnScreen::question
void say(int to, const std::string& text);      // modernmenu::SpawnLine::From; `text` as the game keeps it
void look(int player);                          // over the shoulder of this mate; -1: back to the place
bool lookedIn();                                // he lives, and has opened the page himself
bool views(bool alive = false);                 // whether a thing can stand before him in three dimensions; `alive`: on a page that shows it then, too
void view(const modernmenu::SpawnView& view);   // in the next picture alone
void dismiss();                                 // the page goes and nothing else happens: he neither comes in nor gives up
void open();                                    // the page, whatever he does: for his next life
void now(bool wants);
void close();
void end();                                     // of this life: he dies, or lies there and waits for nobody
void roam();                                    // with the free camera, until he opens the page again
void alone(bool on);                            // he comes back by himself, as in the original game
void openNext();                                // one more of what his class can unlock, by his rank: docs/career.md

} // namespace spawning
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // MENU_MODERN_SPAWNING_H
