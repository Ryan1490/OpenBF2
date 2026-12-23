// [CHOSEN, not recovered] docs/combat.md. What is heard when the player of this computer hits somebody. Three short sounds of our own
// (Code/Shaders/openbf2_hit*.wav), or those of the mod.
#ifndef GAME_COMBAT_HITSOUND_H
#define GAME_COMBAT_HITSOUND_H

namespace dice {
namespace hfe {
namespace combat {
namespace hitsound {

enum Kind { Body, IntoHead, Killed, KindCount };

void play(int kind);                        // as far as the player wants it
void step();                                // once for every picture
void forget();                              // another mod or level

} // namespace hitsound
} // namespace combat
} // namespace hfe
} // namespace dice

#endif // GAME_COMBAT_HITSOUND_H
