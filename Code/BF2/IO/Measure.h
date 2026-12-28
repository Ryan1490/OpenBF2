// [CHOSEN, not recovered] docs/retail-fixes.md, "A client looks at what an event of the server names". No engine but the vector: Code/Tests/bitstream_measures.cpp.
#ifndef IO_MEASURE_H
#define IO_MEASURE_H

#include "../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace io {

// A place, a speed or a turn that comes over the wire as it is can be no number at all, or one that no level and no vehicle has. From there it would go into all that is worked out from
// it: the clock of an emitter of particles, the frame of an animation, the place of a bone.
inline bool isMeasure(float value) { return value >= -1.0e7f && value <= 1.0e7f; }
inline bool isMeasure(const Vec3& value) { return isMeasure(value.x) && isMeasure(value.y) && isMeasure(value.z); }

} // namespace io
} // namespace hfe
} // namespace dice

#endif // IO_MEASURE_H
