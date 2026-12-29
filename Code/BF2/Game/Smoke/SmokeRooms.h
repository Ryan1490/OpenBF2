// [CHOSEN, not recovered] docs/effects.md, fx.walls: the rooms that effects begin in, so that the renderer keeps their pictures inside.
#ifndef GAME_SMOKE_SMOKEROOMS_H
#define GAME_SMOKE_SMOKEROOMS_H

#if !DEDICATED

namespace dice {
namespace hfe {

struct EffectRoomAsk;

namespace world {
namespace smoke {

// The room about a place. It is worked out beside the game, in some hundredths of a second, and kept for the next effect there; until then, and where nothing but ground is, the answer is none.
void roomFor(EffectRoomAsk& ask);
void roomsGone();               // with the level

} // namespace smoke
} // namespace world
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
#endif // GAME_SMOKE_SMOKEROOMS_H
