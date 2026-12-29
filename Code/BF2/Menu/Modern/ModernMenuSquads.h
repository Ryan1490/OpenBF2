// [CHOSEN, not recovered] docs/squads.md. What the page of the squad shows and does, on the engine's side. It is the second page of the
// player who waits to come in, or who opens it from the match: ModernMenuSpawning.h has the first one and the screen.
#ifndef MENU_MODERN_SQUADS_H
#define MENU_MODERN_SQUADS_H

#include "ModernMenuSpawning.h"
#include "../../Math/Vec3.h"

namespace dice {
namespace hfe {
struct SquadOrder;
namespace world { class IObject; }
namespace modern {
namespace squading {

bool offered();                                 // the mod has nothing against it
bool open();                                    // the player has turned to it
void turnTo(int page);                          // 0: where and with what he comes in, 1: his squad
bool standsIn();                                // for the screens of the squads of the game: ours is the one that is turned to. false: a mod has taken it away

void calls(int event, unsigned short object);    // of the HUD: somebody calls for a medic, for ammunition or for a repair
bool watches();                                 // he is in the match and looks at it: not at the scores, a map or a page of the mod
bool plays();                                   // he is in the match, in a squad, and looks at it: not at the scores, a map or a page of the mod
bool roams();                                   // he is dead and looks around with the free camera
bool flew();                                    // his key has opened the page out of the free camera: it brings him back there
bool lies();                                    // he waits for a medic, and nothing else has the screen
modernmenu::FieldScreen field(const spawning::Help& help);
modernmenu::SquadMan man(world::IPlayer& player, const spawning::Help& help);           // how anybody of his side is, and where
void whereNow(std::vector<modernmenu::CardStand>& all);         // each of these players and vehicles, at this moment
modernmenu::SquadDuty duty(SquadOrder* order, world::IObject* from, const modernmenu::MapCard* card);
modernmenu::SquadDuty placed(const Vec3& at, world::IObject* from, const modernmenu::MapCard* card);        // the flag there, and how far it is

modernmenu::SquadScreen screen(const std::shared_ptr<const modernmenu::MapCard>& card, const spawning::Help& help);
void lead(int player);                          // the lead goes to him
void take();                                    // it comes to the player himself, from a bot or from who does nothing
bool stayed();                                  // he has said so, of the squad that he is in now
void stays();                                   // he does not want to lead this squad, wherever he has said so
void frees(int player);                         // what he has told that one alone is over
void remove(int player);
void invite(int player);
void mute(int player, bool on);
void answer(bool yes);                          // the order of the commander

} // namespace squading
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // MENU_MODERN_SQUADS_H
