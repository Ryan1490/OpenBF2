// [CHOSEN, not recovered] docs/combat.md. What is heard when the player of this computer hits somebody: what the mod has declared with Sound.addSound in its
// Common/Sound/GameSounds.con, as HitIndication, VehicleIndication, HeadshotIndication and KillIndication. Without them nothing: the engine brings no sound of its own.
#ifndef GAME_COMBAT_HITSOUND_H
#define GAME_COMBAT_HITSOUND_H

#include <string>

namespace dice {
namespace hfe {
namespace combat {
namespace hitsound {

void play(int flags);                       // enum Flag of CombatLog.h; as far as the player wants it
void step();                                // once for every picture
void hudCommand(const std::string& command);        // of a button of the HUD: a sound that the HUD plays itself is left to it

} // namespace hitsound
} // namespace combat
} // namespace hfe
} // namespace dice

#endif // GAME_COMBAT_HITSOUND_H
