// [CHOSEN, not recovered] docs/lamps.md. What the game tells the renderer for its lamps: whether the mod wants them, and what stands about the player (RendMisc/LampViews.h).
#ifndef GAME_LAMPS_LAMPSENGINE_H
#define GAME_LAMPS_LAMPSENGINE_H

namespace dice {
namespace hfe {
namespace lamps {

void listen();              // from before the renderer is there: it asks when it makes its shaders

} // namespace lamps
} // namespace hfe
} // namespace dice

#endif // GAME_LAMPS_LAMPSENGINE_H
