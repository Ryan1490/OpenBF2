// [CHOSEN, not recovered] docs/effects.md, "Of a weapon". Effects that a weapon plays when something happens to it: a shot, or a barrel that has become hot.
#ifndef GAME_EFFECTS_EFFECTMOMENTS_H
#define GAME_EFFECTS_EFFECTMOMENTS_H

#include "../../Math/Vec3.h"
#include "../../RendMisc/EffectLines.h"

namespace dice {
namespace hfe {
namespace world { class IObject; }

namespace effects {

#if !DEDICATED
// How what this effect hangs on is, 0 to 1: how hard its engine works, how hot its barrel is, how much of its life it has lost, how full its magazine is.
float measured(const world::IObject& effect, EffectLines::Driver by);
void fired(world::IObject& weapon);             // a shot leaves it, on this computer's picture of the game
void moments(float seconds);                    // once a picture: barrels cool down
void momentsGone();                             // the level ends
Vec3 muzzleAt(const world::IObject& weapon);    // where its fire comes out, as whoever sees it sees it
#endif

} // namespace effects
} // namespace hfe
} // namespace dice

#endif // GAME_EFFECTS_EFFECTMOMENTS_H
