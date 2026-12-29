// [CHOSEN, not recovered] docs/retail-fixes.md, "A shot aimed through a camera leaves from the camera". No game data.
#undef NDEBUG                   // these checks are asserts, also in an optimized build
#include "../BF2/Game/Objects/Weapons/ShownMuzzle.h"

#include <cassert>
#include <cstdio>
#include <initializer_list>

using namespace dice::hfe;
using namespace dice::hfe::world::shown_muzzle;

namespace {

float dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// A camera at x, y, z that looks so far round and up.
Mat4 camera(float x, float y, float z, float round, float up)
{
    Mat4 at = {};
    const float c = std::cos(round), s = std::sin(round), cu = std::cos(up), su = std::sin(up);
    const float rows[16] = {c, 0, -s, 0, -s * su, cu, -c * su, 0, s * cu, su, c * cu, 0, x, y, z, 1};
    for (int i = 0; i < 16; ++i)
        at.m[i] = rows[i];
    return at;
}

} // namespace

int main()
{
    int looked = 0;
    for (float round : {0.0f, 0.7f, 2.4f, -3.0f})
        for (float up : {-0.3f, 0.0f, 0.5f, 1.2f})
            for (float over : {-1.0f, 25.0f, 100.0f})
            {
                // A tank: the muzzle is 3.8 m ahead of the eye, 0.67 m to its right and a little below.
                const Mat4 eye = camera(100.0f, 20.0f, -300.0f, round, up);
                const Vec3 muzzle = {eye.m[12] + eye.m[8] * 3.8f + eye.m[0] * 0.67f - eye.m[4] * 0.07f, eye.m[13] + eye.m[9] * 3.8f + eye.m[1] * 0.67f - eye.m[5] * 0.07f,
                                     eye.m[14] + eye.m[10] * 3.8f + eye.m[2] * 0.67f - eye.m[6] * 0.07f};
                const Way way = wayOf(eye, muzzle, over);
                const float ends = over > 0.0f ? over : kOver;
                assert(way.over == ends);
                float last = -1.0f, beside = 1.0f;
                for (float flown = 0.0f; flown < ends + 5.0f; flown += 0.5f)
                {
                    Mat4 at = eye, shown = {};
                    for (int i = 0; i < 3; ++i)
                        at.m[12 + i] += eye.m[8 + i] * flown;
                    const bool moved = shownAt(way, at, shown);
                    assert(moved == (flown < ends - 0.001f) || std::fabs(flown - ends) < 0.01f);
                    if (!moved)
                        continue;
                    const float from[3] = {shown.m[12] - eye.m[12], shown.m[13] - eye.m[13], shown.m[14] - eye.m[14]};
                    if (flown == 0.0f)
                        assert(std::fabs(shown.m[12] - muzzle.x) < 0.001f && std::fabs(shown.m[13] - muzzle.y) < 0.001f && std::fabs(shown.m[14] - muzzle.z) < 0.001f);
                    // It goes on without a stop, comes nearer to the path all the time, and looks the way that it goes.
                    const float along = dot(from, &eye.m[8]);
                    const float off[3] = {from[0] - eye.m[8] * along, from[1] - eye.m[9] * along, from[2] - eye.m[10] * along}, side = std::sqrt(dot(off, off));
                    assert(along > last && side <= beside + 0.001f);
                    last = along;
                    beside = side;
                    for (int row = 0; row < 12; row += 4)
                        assert(std::fabs(dot(&shown.m[row], &shown.m[row]) - 1.0f) < 0.001f);
                    assert(std::fabs(dot(&shown.m[0], &shown.m[4])) < 0.001f && std::fabs(dot(&shown.m[0], &shown.m[8])) < 0.001f && std::fabs(dot(&shown.m[4], &shown.m[8])) < 0.001f);
                    assert(dot(&shown.m[8], &eye.m[8]) > 0.995f && dot(&shown.m[4], &eye.m[4]) > 0.99f);
                    ++looked;
                }
                assert(beside < 0.01f);
            }
    // In a line with the barrel, beside itself with distance, or without numbers: it stays where it is.
    const Mat4 eye = camera(0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    Mat4 shown;
    for (const Vec3& muzzle : {Vec3{0.0f, 0.0f, 4.0f}, Vec3{0.01f, 0.0f, 4.0f}, Vec3{30.0f, 0.0f, 0.0f}, Vec3{std::sqrt(-1.0f), 0.0f, 0.0f}})
        assert(!shownAt(wayOf(eye, muzzle, 50.0f), eye, shown));
    assert(!shownAt(Way(), eye, shown));
    // The mesh of a tracer comes out of the barrel: its end is never behind the muzzle, and it is as long as it was made as soon as there is room for it.
    for (float reaches : {0.0f, 0.3f, 1.5f, 4.8f, 60.0f})
        for (float flown = 0.0f; flown < 90.0f; flown += 0.05f)
        {
            const float share = outOfTheBarrel(flown, reaches);
            assert(share > 0.0f && share <= 1.0f && share * reaches <= flown + 0.02f * reaches + 0.0001f && (flown < reaches || share == 1.0f));
        }
    std::printf("Shown muzzle OK: %d places, from the muzzle onto the path\n", looked);
    return 0;
}
