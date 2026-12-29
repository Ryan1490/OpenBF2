// [CHOSEN, not recovered] docs/combat.md. Ties CombatLog to the game: the server counts what is done to whom and tells it to the one who did it
// and to the one who dies of it; the player of this computer sees and hears it.
#ifndef GAME_COMBAT_COMBATENGINE_H
#define GAME_COMBAT_COMBATENGINE_H

#include "CombatLink.h"

#include "../../Math/Vec3.h"

#include <list>

namespace dice {
namespace hfe {

namespace world { class IPlayer; class IObject; class IArmorGLComp; }

namespace combat {


// ---- the server
// After something has been done to the armor of `owner`, which had `before` hit points.
void took(world::IObject& owner, world::IArmorGLComp& armor, float before, world::IPlayer* attacker, world::IObject* weapon, world::IObject* vehicle, const Vec3& position, bool blast,
          const std::list<world::IPlayer*>& dead);      // those who have just died of it: the game has taken them out of it already
std::string nameOf(world::IObject* weapon, world::IObject* vehicle);            // Hit::weapon
void step();                                    // of the clock of the server
void follows(world::IObject& missile, world::IObject* vehicle);         // a missile in flight has found that one, 0: it has lost it
void roundBegins();
void playerLeft(int player);
bool looksAt(int dead, int killer);             // he asks for the view of the one who has killed him, and may have it: for as long as the rules say

// [TEMP] For the scripts of Platform/InputScript, and only while OPENBF2_MENU_TRACE is set: the player of this computer hits the enemy who is nearest to him,
// or is hit by him, for so many hit points. Through the way that every hit goes.
void tryHit(float damage, bool head, bool byHim);
void tryBurst(int hits);                    // likewise, one after the other as from a rifle
void tryMissile(float metres);              // likewise, one that is not there comes at his vehicle from behind on his right

// ---- the player of this computer
void hitsReceived(const void* data, unsigned int size);         // kHitsBlock
void deathReceived(const void* data, unsigned int size);        // kDeathBlock
void joins();                                   // another server, which has said nothing yet
Missile missile();                              // the one that follows his vehicle, moved on since it was told
std::vector<Hurt> takeHurts();                  // what has been done to him since the last call, when told().hurts
void levelEnds();
void frame();                                   // once for every picture of the game
double now();                                   // the clock of all this
const Rules& told();                            // of the server that he is on; nothing at all on one that does not speak
const std::vector<Number>& numbers();
const Loss& loss();
bool panel();                                   // what death() has beside his name is told
const Death& death();                           // the last one, while killer() is told()
struct Fell { double at = -100.0; bool head = false; };
const Fell& fell();                             // when he has last killed a soldier, and whether it was in the head: of the hits that a server tells of
Killer& killer();

} // namespace combat
} // namespace hfe
} // namespace dice

#endif // GAME_COMBAT_COMBATENGINE_H
