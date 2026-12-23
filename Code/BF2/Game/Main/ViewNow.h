// [CHOSEN, not recovered] docs/combat.md. From where the picture that is being drawn is seen, written by BF2Render once nothing moves the view any more. What
// a page lays over something in the world, a number over somebody who was hit, finds its place with it.
#ifndef GAME_MAIN_VIEWNOW_H
#define GAME_MAIN_VIEWNOW_H

#include "../../Math/Mat4.h"
#include "../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace viewnow {

struct Sight
{
    Mat4  camera = Mat4::getIdentity();
    float across = 1.0f, down = 1.0f;       // of the projection
    bool  known = false;
};

inline Sight& sight()
{
    static Sight s_sight;
    return s_sight;
}

inline void set(const Mat4& camera, const Mat4* projection)
{
    Sight& now = sight();
    now.camera = camera;
    now.across = projection ? projection->m[0] : 1.0f;
    now.down = projection ? projection->m[5] : 1.0f;
    now.known = projection != 0;
}

// 0 to 1 from the left and from the top of the picture, further where it lies beside it. false: it is behind who looks.
inline bool place(const Vec3& at, float& x, float& y)
{
    const Sight& now = sight();
    const float* const m = now.camera.m;
    const float dx = at.x - m[12], dy = at.y - m[13], dz = at.z - m[14], ahead = dx * m[8] + dy * m[9] + dz * m[10];
    if (!now.known || ahead < 0.1f)
        return false;
    x = 0.5f + 0.5f * now.across * (dx * m[0] + dy * m[1] + dz * m[2]) / ahead;
    y = 0.5f - 0.5f * now.down * (dx * m[4] + dy * m[5] + dz * m[6]) / ahead;
    return true;
}

} // namespace viewnow
} // namespace hfe
} // namespace dice

#endif // GAME_MAIN_VIEWNOW_H
