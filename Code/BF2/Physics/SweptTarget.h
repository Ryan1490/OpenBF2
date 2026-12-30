// [CHOSEN, not recovered] docs/retail-fixes.md, "A round is tested against a target on its way". Arithmetic only: Code/Tests/swept_target.cpp.
//
// In one step a round flies from `from` to `to`, and what it may meet goes from one pose to the next. Retail tests the whole way against the pose
// at the end of the step. Here the way is told as the target sees it: its first point is carried along with the target, and the straight line from
// there to `to` is tested against the pose at the end. A pose is rigid: rows 0 to 2 are its axes, row 3 its place.
#ifndef PHYSICS_SWEPTTARGET_H
#define PHYSICS_SWEPTTARGET_H

#include "../Math/Mat4.h"
#include "../Math/Vec3.h"

#include <cmath>

namespace dice {
namespace hfe {
namespace world {
namespace swept {

const float kStep = 0.033333335f;               // seconds, as the latency history of a node counts them
const float kFarthest = 25.0f;                  // metres a step: more is a new place, and no movement

// `point` belongs to something at `then`. Where is it when that is at `now`?
inline Vec3 carried(const Vec3& point, const Mat4& then, const Mat4& now)
{
    const float x = point.x - then.m[12], y = point.y - then.m[13], z = point.z - then.m[14];
    const float a = x * then.m[0] + y * then.m[1] + z * then.m[2];
    const float b = x * then.m[4] + y * then.m[5] + z * then.m[6];
    const float c = x * then.m[8] + y * then.m[9] + z * then.m[10];
    Vec3 to;
    to.x = a * now.m[0] + b * now.m[4] + c * now.m[8] + now.m[12];
    to.y = a * now.m[1] + b * now.m[5] + c * now.m[9] + now.m[13];
    to.z = a * now.m[2] + b * now.m[6] + c * now.m[10] + now.m[14];
    return to;
}

// The pose of a part of something: it is at `part` while the whole is at `then`, and stays where it is on it.
inline Mat4 carried(const Mat4& part, const Mat4& then, const Mat4& now)
{
    const Vec3 origin = { part.m[12], part.m[13], part.m[14] };
    const Vec3 place = carried(origin, then, now);
    Mat4 to = part;
    for (int row = 0; row < 12; row += 4)
    {
        const Vec3 tip = { origin.x + part.m[row], origin.y + part.m[row + 1], origin.z + part.m[row + 2] };
        const Vec3 there = carried(tip, then, now);
        to.m[row] = there.x - place.x;
        to.m[row + 1] = there.y - place.y;
        to.m[row + 2] = there.z - place.z;
    }
    to.m[12] = place.x; to.m[13] = place.y; to.m[14] = place.z;
    return to;
}

// How much of the way from `from` to `to` lies before `at`, 0 to 1.
inline float share(const Vec3& from, const Vec3& to, const Vec3& at)
{
    const float x = to.x - from.x, y = to.y - from.y, z = to.z - from.z;
    const float whole = x * x + y * y + z * z;
    if (!(whole > 0.0f))
        return 1.0f;
    const float along = ((at.x - from.x) * x + (at.y - from.y) * y + (at.z - from.z) * z) / whole;
    return along < 0.0f ? 0.0f : along > 1.0f ? 1.0f : along;
}

// From the place on the target, which stands at the end of the step, to the place in the world where the round was when it met it.
inline Vec3 offTarget(const Vec3& from, const Vec3& carriedFrom, float share)
{
    const float left = 1.0f - share;
    return Vec3{ (from.x - carriedFrom.x) * left, (from.y - carriedFrom.y) * left, (from.z - carriedFrom.z) * left };
}

// Whether something went from one place to the other, or was put there.
inline bool isMovement(const Mat4& before, const Mat4& after, float steps)
{
    const float x = after.m[12] - before.m[12], y = after.m[13] - before.m[13], z = after.m[14] - before.m[14];
    const float farthest = kFarthest * (steps > 1.0f ? steps : 1.0f);
    return x * x + y * y + z * z <= farthest * farthest;                    // false for a NaN
}

} // namespace swept
} // namespace world
} // namespace hfe
} // namespace dice

#endif
