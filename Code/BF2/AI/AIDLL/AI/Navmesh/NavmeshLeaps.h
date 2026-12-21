// [CHOSEN, not recovered] docs/navmesh.md. The way down from a place nothing else leads away from: off its edge, by parachute
// where it is high.

#ifndef AI_AIDLL_AI_NAVMESH_NAVMESHLEAPS_H
#define AI_AIDLL_AI_NAVMESH_NAVMESHLEAPS_H

#include <functional>
#include <vector>

#include "NavmeshStore.h"

namespace dice {
namespace hfe {
namespace ai {

struct NavmeshAdditions;

// Metres down from which it takes the parachute. Who steps off lower than that is hurt, not more than a fifth of him.
const float kLeapDrop = 6.5f;

// Every edge of those places he can jump off, a few to each place, the best first. `from` is where he starts his run, `to` lies
// straight ahead of him, where he comes down or on the way there. `shut`: by zone, the places to get out of; `good`: where he may
// come down. On that many threads; `breathe` is called on this one meanwhile. How many places have one.
int findLeaps(const NavmeshScene& scene, const NavmeshAdditions& additions, const NavmeshStore& store, const std::vector<char>& shut,
              const std::vector<char>& good, int threads, const std::function<void()>& breathe, std::vector<NavmeshJoin>& out);

// How high he has to jump to run that way from there, 0 for not at all, and in how many metres he meets it. -1: he does not get
// over it. At his feet, as findLeaps() saw it.
float leapsOver(const NavmeshScene& scene, const NavmeshAdditions& additions, const Vec3& from, const Vec3& along, float& metres);

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
