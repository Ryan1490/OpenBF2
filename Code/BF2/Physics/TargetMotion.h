// [CHOSEN, not recovered] docs/retail-fixes.md, "A round is tested against a target on its way". Where something was a moment ago, for a round that is on its way to it.
#ifndef PHYSICS_TARGETMOTION_H
#define PHYSICS_TARGETMOTION_H

#include "../Math/Mat4.h"

namespace dice {
namespace hfe {
namespace world {

class IObject;

namespace target_motion {

// [TEMP] BF2_RETAIL_SHOTS=1: rounds, tracers and the moment of a shot as in the original, to have both in one build. RETIRE-WHEN: seen in a match.
bool asRetail();

// Whether the thing that `other` belongs to can move at all.
bool canMove(const IObject& other);

// The pose of `other` `steps` steps before the end of the step that is worked out. A part keeps its place on its vehicle, and who sits in it his.
// The server remembers sixteen steps of what is replicated; everybody else the last one.
Mat4 poseBefore(IObject& other, float steps);

} // namespace target_motion
} // namespace world
} // namespace hfe
} // namespace dice

#endif
