#ifndef BF2_GEOM_PARTICLESYSTEM_PARTICLESWITCHES_H
#define BF2_GEOM_PARTICLESYSTEM_PARTICLESWITCHES_H

// [CHOSEN, not recovered] Room for much more smoke, dust and fire than the original game has. All renderers.
//
// The game keeps at most 1000 pictures of smoke in the whole level. When 85 % of them are in use, every effect makes fewer. With more of them the work for each picture counts: it was written for 1000.

#include <atomic>

namespace dice {
namespace hfe {
namespace geom {
namespace particles {

// openbf2.effects.room, 1 (default) to 16: so many times the particles of the original game fit into a level. Set it before the map loads.
inline std::atomic<int>& room() { static std::atomic<int> value(1); return value; }
// openbf2.effects.fast, 0 (default) or 1, live: the same picture with less work of the processor (ParticleRendererFast.inl).
inline std::atomic<int>& fast() { static std::atomic<int> value(0); return value; }

} } } } // namespace dice::hfe::geom::particles

#endif
