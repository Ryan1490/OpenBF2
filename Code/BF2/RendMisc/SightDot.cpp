// [CHOSEN, not recovered] See SightDot.h.
#include "SightDot.h"

#include <cmath>

namespace dice {
namespace hfe {
namespace sightdot {

bool seen(const SightDot& dot, const Vec3& eye, Vec3 (&corners)[4], float& strength)
{
    const float* const m = dot.glass.m;
    const float x = m[12] - eye.x, y = m[13] - eye.y, z = m[14] - eye.z;                    // from the eye to the middle of the glass
    const float right = x * m[0] + y * m[1] + z * m[2], up = x * m[4] + y * m[5] + z * m[6], ahead = x * m[8] + y * m[9] + z * m[10];
    if (ahead < 0.02f || dot.wide <= 0.0f || dot.high <= 0.0f)
        return false;
    const float a = std::fabs(right / dot.wide), b = std::fabs(up / dot.high);
    const float edge = dot.round ? std::sqrt(a * a + b * b) : a > b ? a : b;                // 1: there
    if (edge >= 1.0f)
        return false;
    strength = edge > 0.85f ? (1.0f - edge) / 0.15f : 1.0f;
    // The light leaves the glass everywhere in the same direction, that of the sight: the eye sees the dot there, and at no other place.
    const float half = ahead * std::tan(0.5f * dot.across);
    for (int i = 0; i < 4; ++i)
    {
        const float h = i & 1 ? half : -half, v = i & 2 ? -half : half;
        corners[i].x = ahead * m[8] + h * m[0] + v * m[4];
        corners[i].y = ahead * m[9] + h * m[1] + v * m[5];
        corners[i].z = ahead * m[10] + h * m[2] + v * m[6];
    }
    return true;
}

} // namespace sightdot
} // namespace hfe
} // namespace dice
