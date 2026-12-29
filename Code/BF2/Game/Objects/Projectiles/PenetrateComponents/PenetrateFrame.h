// [CHOSEN, not recovered] docs/retail-fixes.md, "A shell that touched leaves flew back up": the way that a projectile goes on behind what it has gone through, as numbers
// alone. Code/Tests/penetrate_frame.cpp.
#ifndef BF2_PENETRATEFRAME_H
#define BF2_PENETRATEFRAME_H

#include "../../../../Math/Mat4.h"
#include "../../../../Math/Vec3.h"

#include <cmath>

namespace dice {
namespace hfe {
namespace world {
namespace penetrate_frame {

inline float dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// A frame along what it flies: its third row is the way, and upwards is as near as can be to what is up for the projectile. One that points where it flies has its own.
// False: it hardly moves.
inline bool ofFlight(const Vec3& velocity, float speed, const Mat4& own, Mat4& flight)
{
    if (!(speed > 0.01f))
        return false;
    const float f[3] = { velocity.x / speed, velocity.y / speed, velocity.z / speed };
    const float* const u = std::fabs(dot(own.m + 4, f)) < 0.9f ? own.m + 4 : own.m + 8;
    float       r[3] = { u[1] * f[2] - u[2] * f[1], u[2] * f[0] - u[0] * f[2], u[0] * f[1] - u[1] * f[0] };
    const float wide = std::sqrt(dot(r, r));
    if (!(wide > 0.0001f))
        return false;
    flight = own;
    for (int i = 0; i < 3; ++i)
    {
        flight.m[i] = r[i] /= wide;
        flight.m[8 + i] = f[i];
    }
    flight.m[4] = f[1] * r[2] - f[2] * r[1];
    flight.m[5] = f[2] * r[0] - f[0] * r[2];
    flight.m[6] = f[0] * r[1] - f[1] * r[0];
    return true;
}

// The projectile, turned as its way has been: from the one frame to the other. One that goes straight on is as it was, whatever it points at.
inline Mat4 turned(const Mat4& own, const Mat4& from, const Mat4& to)
{
    Mat4 result = own;
    for (int row = 0; row < 12; row += 4)
        for (int i = 0; i < 3; ++i)
            result.m[row + i] = dot(own.m + row, from.m) * to.m[i] + dot(own.m + row, from.m + 4) * to.m[4 + i] + dot(own.m + row, from.m + 8) * to.m[8 + i];
    return result;
}

} // namespace penetrate_frame
} // namespace world
} // namespace hfe
} // namespace dice

#endif // BF2_PENETRATEFRAME_H
