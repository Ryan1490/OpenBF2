// [CHOSEN, not recovered] The way a round leaves the surface that it bounces off. Retail fix "A ricochet
// never leaves into the surface it bounces off" (docs/retail-fixes.md). From AndreasLauvhjell/OpenBF2CE
// 81d17cd8f (GPL-3.0).
#ifndef GAME_OBJECTS_PROJECTILES_RICOCHETCOMPONENTS_RICOCHETEXIT_H
#define GAME_OBJECTS_PROJECTILES_RICOCHETCOMPONENTS_RICOCHETEXIT_H

#include "../../../../Math/Vec3.h"

#include <cfloat>
#include <cmath>

namespace dice {
namespace hfe {
namespace world {
namespace ricochet_exit {

/// The least sine of the angle between a bounced round and its surface (0.3 degrees).
const float kLeastSine = 0.005f;

/// Mirrors a direction that points into the surface out of it again, and lifts one that is flatter than
/// kLeastSine. `direction` has unit length, before and after. The normal may point to either side: the
/// incoming velocity tells which side the round came from. A normal without a length changes nothing.
inline void keepOutOfSurface(Vec3& direction, const Vec3& incoming, const Vec3& normal)
{
    const float lengthSquared = normal.x * normal.x + normal.y * normal.y + normal.z * normal.z;
    if (!(lengthSquared >= FLT_EPSILON))
        return;
    const float along = incoming.x * normal.x + incoming.y * normal.y + incoming.z * normal.z;
    const float scale = (along > 0.0f ? -1.0f : 1.0f) / std::sqrt(lengthSquared);
    const float outX = normal.x * scale, outY = normal.y * scale, outZ = normal.z * scale;

    const float sine = direction.x * outX + direction.y * outY + direction.z * outZ;
    const float wanted = std::fabs(sine) > kLeastSine ? std::fabs(sine) : kLeastSine;
    if (!(sine < wanted))
        return;
    const float x = direction.x + outX * (wanted - sine);
    const float y = direction.y + outY * (wanted - sine);
    const float z = direction.z + outZ * (wanted - sine);
    const float length = std::sqrt(x * x + y * y + z * z);
    if (!(length >= FLT_EPSILON))
        return;
    direction.x = x / length;
    direction.y = y / length;
    direction.z = z / length;
}

} // namespace ricochet_exit
} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_PROJECTILES_RICOCHETCOMPONENTS_RICOCHETEXIT_H
