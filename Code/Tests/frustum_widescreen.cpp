// [TEMP][CHOSEN, not recovered] Issue #33: view-frustum culling past the 16:9 cap. Content-free.
//
// The retail frustum scales the half FOV linearly by the aspect ratio. With the 2560:1080 cap the
// free camera (FOV 1.4) asks for a 95 degree horizontal half angle. The side planes then meet the far
// plane on the opposite sides: the left corners land on the right, and QuadTreeCuller, which builds
// its edges from the corners, rejects every moving object.
#include "../BF2/Math/Frustum.h"
#include "../BF2/RendDX9/RendDX9Math.h"

#include <cmath>
#include <cstdio>

using namespace dice::hfe;

static int checks, failures;
static void check(bool ok, const char* what, const char* copy, float fov, float aspect)
{
    ++checks;
    if (ok)
        return;
    ++failures;
    std::printf("FAIL %s: %s, fov %.4f, aspect %.4f\n", copy, what, fov, aspect);
}

static bool inside(const Frustum& f, float x, float y, float z)
{
    for (int i = 0; i < 6; ++i)
    {
        const Plane3& p = f.m_planes[i];
        // Side planes point outwards, like the near and far planes (0,0,-1) and (0,0,1).
        if (p.normal.x * x + p.normal.y * y + p.normal.z * z + p.d > 0.01f)
            return false;
    }
    return true;
}

static void run(const char* copy, bool renderer, float fov, float aspect)
{
    Frustum f;
    if (renderer)
        rendmath::frustumSetPerspective(f, fov, aspect, 0.1f, 900.0f, Mat4::getIdentity());
    else
        f.setPerspective(fov, aspect, 0.1f, 900.0f, Mat4::getIdentity());

    // Everything the projection matrix puts on the screen must pass.
    const float tanY = std::tan(fov * 0.5f), tanX = tanY / aspect;
    bool visible = true;
    for (int ix = -9; ix <= 9; ++ix)
        for (int iy = -9; iy <= 9; ++iy)
            visible = visible && inside(f, 100.0f * tanX * ix * 0.1f, 100.0f * tanY * iy * 0.1f, 100.0f);
    check(visible, "on-screen point rejected", copy, fov, aspect);
    check(!inside(f, 0.0f, 0.0f, -100.0f), "point behind the camera accepted", copy, fov, aspect);
    check(f.m_fov == fov && f.m_aspect == aspect, "setup scalars changed", copy, fov, aspect);

    bool corners = true;
    for (int i = 0; i < 8; ++i)
    {
        const Vec3& c = f.m_corners[i];
        const float side = (i & 2) ? c.x : -c.x;             // 0,1,4,5 on plane 0; 2,3,6,7 on plane 1
        corners = corners && side >= c.z * tanX * 0.999f && c.z > 0.0f;
    }
    check(corners, "corner on the wrong side or inside the screen", copy, fov, aspect);

    // Where the retail angle is usable, it is kept.
    const float retail = fov * 0.5f / aspect;
    if (retail < 1.45f)
        check(std::fabs(-f.m_planes[0].normal.z - std::sin(retail)) < 1e-5f, "retail plane changed",
              copy, fov, aspect);
}

int main()
{
    const float aspects[] = { 3.0f / 4.0f, 10.0f / 16.0f, 9.0f / 16.0f, 1080.0f / 2560.0f,
                              1440.0f / 3440.0f, 1080.0f / 3840.0f };
    const float fovs[] = { 0.4f, 1.0f, 1.141085f, 1.3f, 1.389147f, 1.4f, 1.5f };
    for (float aspect : aspects)
        for (float fov : fovs)
        {
            run("engine", false, fov, aspect);
            run("renderer", true, fov, aspect);
        }
    std::printf("Frustum: %d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
