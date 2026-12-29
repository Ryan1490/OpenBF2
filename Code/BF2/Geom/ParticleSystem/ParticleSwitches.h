#ifndef BF2_GEOM_PARTICLESYSTEM_PARTICLESWITCHES_H
#define BF2_GEOM_PARTICLESYSTEM_PARTICLESWITCHES_H

// [CHOSEN, not recovered] Room for much more smoke, dust and fire than the original game has. All renderers.
//
// From BF2CE (5005a14bc, GPL-3.0). The game keeps at most 1000 pictures of smoke in the whole level. When 85 % of them are in use, every effect makes fewer. With more of them the work for each picture counts: it was written for 1000.

#include <atomic>

namespace dice {
namespace hfe {
namespace geom {
namespace particles {

// openbf2.effects.room, 1 to 16: so many times the particles of the original game fit into a level. 0 (default): 8 with effects on High, 4 below. Set it before the map loads.
inline std::atomic<int>& room() { static std::atomic<int> value(0); return value; }
// openbf2.effects.fast, 0 or 1 (default), live: the same picture with less work of the processor (ParticleRendererFast.inl).
inline std::atomic<int>& fast() { static std::atomic<int> value(1); return value; }

// openbf2.effects.speed, 1 (default), 0 to 4, live: how fast smoke, fire and sparks go, for whoever makes an effect. 0: they stand still.
inline std::atomic<float>& speed() { static std::atomic<float> value(1.0f); return value; }
// openbf2.effects.live, to be read: the sprites that there are now.
inline std::atomic<int>& live() { static std::atomic<int> value(0); return value; }

} } } } // namespace dice::hfe::geom::particles

#endif
