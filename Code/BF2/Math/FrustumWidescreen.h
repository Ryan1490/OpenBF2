#ifndef MATH_FRUSTUM_WIDESCREEN_H
#define MATH_FRUSTUM_WIDESCREEN_H

// [CHOSEN, not recovered] Horizontal half angle of a culling frustum on wide screens (issue #33).

#include <cmath>

namespace dice {
namespace hfe {

// Retail takes (fov / 2) / aspect, which is wider than the projection but grows past 90 degrees
// when a wide FOV meets a wide screen: the free camera's 1.4 at 2560:1080. The side planes then
// cross the far plane on the opposite sides, the corners swap, and QuadTreeCuller, which builds its
// edges from the corners, rejects every moving object. From 1.5 radians on, use the projection's own
// angle. Every narrower frustum keeps the retail value; retail's 16:9 cap never gets this far with
// the shipped cameras.
inline float frustumHorizontalHalfAngle(float retailHalfAngle, float halfFov, float aspect)
{
    if (!(retailHalfAngle >= 1.5f) || !(halfFov > 0.0f && halfFov < 1.5f) || !(aspect > 0.0f))
        return retailHalfAngle;
    return std::atan(std::tan(halfFov) / aspect);
}

} // namespace hfe
} // namespace dice

#endif // MATH_FRUSTUM_WIDESCREEN_H
