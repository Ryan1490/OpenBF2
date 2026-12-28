// [CHOSEN, not recovered] docs/effects.md, "Of a weapon". Effects that a weapon plays when something happens to it: a shot, or a barrel that has become hot.
#ifndef GAME_EFFECTS_EFFECTMOMENTS_H
#define GAME_EFFECTS_EFFECTMOMENTS_H

namespace dice {
namespace hfe {
namespace world { class IObject; }

namespace effects {

#if !DEDICATED
void fired(world::IObject& weapon);             // a shot leaves it, on this computer's picture of the game
void moments(float seconds);                    // once a picture: barrels cool down
void momentsGone();                             // the level ends
#endif

} // namespace effects
} // namespace hfe
} // namespace dice

#endif // GAME_EFFECTS_EFFECTMOMENTS_H
