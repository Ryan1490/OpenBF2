// [TEMP] [CHOSEN, not recovered] Content-free checks of a round against a target on its way (Physics/SweptTarget.h). Made poses; no engine and no map.
#include "../BF2/Physics/SweptTarget.h"

#include <cmath>
#include <cstdio>

using dice::hfe::Mat4;
using dice::hfe::Vec3;
namespace swept = dice::hfe::world::swept;

namespace {
unsigned checks = 0, failures = 0;
void check(bool condition, const char* message)
{
    ++checks;
    if (!condition) { ++failures; std::printf("FAIL: %s\n", message); }
}
Vec3 vec(float x, float y, float z) { return Vec3{ x, y, z }; }
bool near(const Vec3& a, const Vec3& b, float by = 0.0005f)
{
    return std::fabs(a.x - b.x) < by && std::fabs(a.y - b.y) < by && std::fabs(a.z - b.z) < by;
}
Mat4 pose(float yaw, const Vec3& at)
{
    Mat4 m;
    for (float& v : m.m) v = 0.0f;
    m.m[0] = std::cos(yaw);  m.m[2] = -std::sin(yaw);
    m.m[5] = 1.0f;
    m.m[8] = std::sin(yaw);  m.m[10] = std::cos(yaw);
    m.m[12] = at.x; m.m[13] = at.y; m.m[14] = at.z; m.m[15] = 1.0f;
    return m;
}

// A round that flies along z at `speed` metres a step is aimed at where a head will be. How far from it does it go by? With retail's test, and with ours.
void crossing(float distance, float speed, float across, float& retail, float& ours)
{
    const float flight = distance / std::sqrt(speed * speed - across * across);      // steps: it flies aslant
    const Vec3 aim = vec(across * flight, 0.0f, distance);
    const float whole = std::sqrt(aim.x * aim.x + aim.z * aim.z);
    const float steps = whole / speed;
    const int step = static_cast<int>(std::ceil(steps));        // the one in which it gets there
    const Vec3 way = vec(aim.x / steps, 0.0f, aim.z / steps);
    const Vec3 from = vec(way.x * (step - 1), 0.0f, way.z * (step - 1)), to = vec(way.x * step, 0.0f, way.z * step);
    const Mat4 before = pose(0.3f, vec(across * (step - 1), 0.0f, distance)), after = pose(0.3f, vec(across * step, 0.0f, distance));
    const float t = (distance - from.z) / (to.z - from.z);
    retail = after.m[12] - (from.x + (to.x - from.x) * t);
    const Vec3 seen = swept::carried(from, before, after);
    const float u = (distance - seen.z) / (to.z - seen.z);
    ours = after.m[12] - (seen.x + (to.x - seen.x) * u);
}
}

int main()
{
    // What stands still is tested as before.
    const Mat4 still = pose(0.7f, vec(10.0f, 2.0f, -5.0f));
    check(near(swept::carried(vec(1.0f, 2.0f, 3.0f), still, still), vec(1.0f, 2.0f, 3.0f)), "a point stays where it is on what stands still");

    // Carried along: moved and turned.
    check(near(swept::carried(vec(1.0f, 0.0f, 0.0f), pose(0.0f, vec(0, 0, 0)), pose(0.0f, vec(3, 1, 0))), vec(4.0f, 1.0f, 0.0f)), "moved with it");
    check(near(swept::carried(vec(0.0f, 0.0f, 1.0f), pose(0.0f, vec(0, 0, 0)), pose(1.5707963f, vec(0, 0, 0))), vec(1.0f, 0.0f, 0.0f)), "turned with it");
    const Mat4 a = pose(0.4f, vec(5, 1, 7)), b = pose(1.1f, vec(-2, 3, 9));
    check(near(swept::carried(swept::carried(vec(3, 2, 1), a, b), b, a), vec(3, 2, 1)), "there and back");

    // A part of a vehicle keeps its place on it.
    const Mat4 part = pose(0.9f, vec(6, 2, 7));
    const Mat4 moved = swept::carried(part, a, b);
    check(near(vec(moved.m[12], moved.m[13], moved.m[14]), swept::carried(vec(6, 2, 7), a, b)), "the place of a part");
    check(std::fabs(moved.m[0] * moved.m[8] + moved.m[1] * moved.m[9] + moved.m[2] * moved.m[10]) < 0.0001f, "its axes stay square");
    check(std::fabs(moved.m[8] * moved.m[8] + moved.m[9] * moved.m[9] + moved.m[10] * moved.m[10] - 1.0f) < 0.0001f, "and one long");
    check(near(swept::carried(vec(6, 2, 8), part, moved), swept::carried(vec(6, 2, 8), a, b)), "a point on the part goes as one on the whole");

    // The way there: before, on and past it.
    check(swept::share(vec(0, 0, 0), vec(0, 0, 10), vec(1, 0, 4)) == 0.4f, "a share of the way");
    check(swept::share(vec(0, 0, 0), vec(0, 0, 10), vec(0, 0, -4)) == 0.0f && swept::share(vec(0, 0, 0), vec(0, 0, 10), vec(0, 0, 14)) == 1.0f, "never outside of it");
    check(swept::share(vec(1, 1, 1), vec(1, 1, 1), vec(1, 1, 1)) == 1.0f, "no way at all");
    check(near(swept::offTarget(vec(0, 0, 0), vec(2, 0, 0), 0.25f), vec(-1.5f, 0, 0)), "back to the place in the world");

    // A place that is too far off is a new one.
    check(swept::isMovement(pose(0, vec(0, 0, 0)), pose(0, vec(10, 0, 0)), 1.0f), "a jet moves");
    check(!swept::isMovement(pose(0, vec(0, 0, 0)), pose(0, vec(900, 40, 300)), 1.0f), "a respawn does not");
    check(!swept::isMovement(pose(0, vec(0, 0, 0)), pose(0, vec(std::nanf(""), 0, 0)), 1.0f), "nor does nonsense");

    // The perfect lead at 20 to 80 km/h, 20 to 400 m, a slow and a fast round.
    float worstRetail = 0.0f, worstOurs = 0.0f;
    for (float kmh = 20.0f; kmh <= 80.0f; kmh += 20.0f)
        for (float distance = 20.0f; distance <= 400.0f; distance += 3.7f)
            for (float speed = 400.0f; speed <= 1000.0f; speed += 300.0f)
            {
                float retail, ours;
                crossing(distance, speed / 30.0f, kmh / 3.6f / 30.0f, retail, ours);
                worstRetail = std::fmax(worstRetail, std::fabs(retail));
                worstOurs = std::fmax(worstOurs, std::fabs(ours));
            }
    std::printf("farthest off with a perfect lead: retail %.3f m, ours %.4f m\n", worstRetail, worstOurs);
    check(worstRetail > 0.5f, "retail is half a metre off, or this check is wrong");
    check(worstOurs < 0.003f, "a perfect lead hits");

    std::printf("%u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
