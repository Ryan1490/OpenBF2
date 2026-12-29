// [CHOSEN, not recovered] docs/lamps.md. openbf2.lamps.fires: a fire that goes on lights what is about it, though its effect has no lamp. Those on wrecks and on the ground of a level have none.
#ifndef GAME_LAMPS_FIRELAMPS_H
#define GAME_LAMPS_FIRELAMPS_H

namespace dice {
namespace hfe {
struct LampShotsAsk;
namespace world { class EffectBundle; }
namespace lamps {

void fireStarts(world::EffectBundle& effect, float lives);     // seconds; 0 and less: until it is told to stop
void fireEnds(const world::EffectBundle& effect);
void fires(LampShotsAsk& ask);                                 // the nearest of those that burn now
void firesGone();                                              // with their level

} // namespace lamps
} // namespace hfe
} // namespace dice

#endif // GAME_LAMPS_FIRELAMPS_H
