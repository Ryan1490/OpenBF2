// [CHOSEN, not recovered] docs/lamps.md. openbf2.lamps.shots: a shot lights what is about it, though the effect at the muzzle has no lamp. Most weapons of a mod have none.
#ifndef GAME_LAMPS_SHOTLAMPS_H
#define GAME_LAMPS_SHOTLAMPS_H

namespace dice {
namespace hfe {
struct Mat4;
struct LampShotsAsk;
namespace world { class IObject; class EffectBundleTemplate; }
namespace lamps {

void fired(world::IObject& weapon, const Mat4& from);   // a shot leaves it, on this computer's picture of the game
void shots(LampShotsAsk& ask);                          // those since the last question
void shotsGone();                                       // with their level
bool effectHasLamp(const world::EffectBundleTemplate& effect);          // among its parts, or theirs

} // namespace lamps
} // namespace hfe
} // namespace dice

#endif // GAME_LAMPS_SHOTLAMPS_H
