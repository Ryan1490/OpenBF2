// [CHOSEN, not recovered] docs/smoke-volume.md. What smoke does not go through, taken from the level that is running.
#ifndef GAME_SMOKE_SMOKEWALLS_H
#define GAME_SMOKE_SMOKEWALLS_H

#include "SmokeVolume.h"

namespace dice {
namespace hfe {
namespace world {
namespace smoke {

// Adds the ground, the water and every face about `middle` that a round does not fly through, three corners to a face, in the world. Not what moves, and not a material that one sees through
// (Material.isSeeThrough: leaves, wire). As far as a volume about that place reaches, or so many metres. The main thread alone. False: nothing but the ground and the water is there.
bool wallsAbout(const Vec3& middle, std::vector<Vec3>& corners, float metres = 1000.0f);

} // namespace smoke
} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_SMOKE_SMOKEWALLS_H
