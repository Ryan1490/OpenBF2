// [CHOSEN, not recovered] docs/navmesh.md. What a mesh looks like to whoever wants to see it: in the game (aiSettings.showNavmesh)
// and in the editor.

#ifndef AI_AIDLL_AI_NAVMESH_NAVMESHPAINT_H
#define AI_AIDLL_AI_NAVMESH_NAVMESHPAINT_H

#include <vector>

#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {

class NavmeshStore;

// Its triangles within `distance` of a place, a little over the floor: three corners and one colour, 0xAARRGGBB, to each. Green
// where the bots go from flag to flag (`main`, the zone of those), another colour for each place apart, orange where they go only
// when they must, red outside the combat area. False when there are more than it shows.
bool paintNavmesh(const NavmeshStore& store, int main, const Vec3& around, float distance, std::vector<Vec3>& corners,
                  std::vector<unsigned int>& colours);

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
