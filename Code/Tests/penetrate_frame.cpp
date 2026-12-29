// [CHOSEN, not recovered] docs/retail-fixes.md, "A shell that touched leaves flew back up": the way of a projectile behind what it has gone through. Without the engine.
#include "../BF2/Game/Objects/Projectiles/PenetrateComponents/PenetrateFrame.h"

#include <cmath>
#include <cstdio>

using namespace dice::hfe;
namespace frame = dice::hfe::world::penetrate_frame;

namespace {

int s_failed = 0;

void check(bool holds, const char* what)
{
    if (holds)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what);
}

const double kDegrees = 57.29577951;

Vec3 climbing(double degrees, double speed) { return Vec3{ 0.0f, static_cast<float>(speed * std::sin(degrees / kDegrees)), static_cast<float>(speed * std::cos(degrees / kDegrees)) }; }

// As a barrel leaves it: it points where it flies.
Mat4 pointing(double degrees)
{
    Mat4 one;
    for (int i = 0; i < 16; ++i)
        one.m[i] = i % 5 == 0 ? 1.0f : 0.0f;
    const float s = static_cast<float>(std::sin(degrees / kDegrees)), c = static_cast<float>(std::cos(degrees / kDegrees));
    one.m[4] = 0.0f; one.m[5] = c;  one.m[6] = -s;
    one.m[8] = 0.0f; one.m[9] = s;  one.m[10] = c;
    one.m[12] = 10.0f; one.m[13] = 20.0f; one.m[14] = 30.0f;
    return one;
}

double between(const float* a, const float* b)
{
    const double d = double(a[0]) * b[0] + double(a[1]) * b[1] + double(a[2]) * b[2];
    return std::acos(d > 1.0 ? 1.0 : d < -1.0 ? -1.0 : d) * kDegrees;
}

double apart(const Mat4& a, const Mat4& b)
{
    double most = 0.0;
    for (int i = 0; i < 16; ++i)
        most = std::fmax(most, std::fabs(double(a.m[i]) - b.m[i]));
    return most;
}

bool square(const Mat4& one)
{
    for (int r = 0; r < 3; ++r)
        for (int q = 0; q < 3; ++q)
        {
            const float* const a = one.m + 4 * r;
            const float* const b = one.m + 4 * q;
            if (std::fabs(a[0] * b[0] + a[1] * b[1] + a[2] * b[2] - (r == q ? 1.0f : 0.0f)) > 0.0002f)
                return false;
        }
    // and not turned inside out: up x forward is right
    const float* const u = one.m + 4; const float* const f = one.m + 8;
    const float right[3] = { u[1] * f[2] - u[2] * f[1], u[2] * f[0] - u[0] * f[2], u[0] * f[1] - u[1] * f[0] };
    return between(right, one.m) < 0.1;
}

} // anonymous namespace

int main()
{
    // Fired up at 60 degrees, on its way down at 50.
    const Mat4 up = pointing(60.0);
    const Vec3 down = climbing(-50.0, 90.0);
    Mat4 flight;
    check(frame::ofFlight(down, 90.0f, up, flight), "one that flies has a way");
    const float way[3] = { down.x / 90.0f, down.y / 90.0f, down.z / 90.0f };
    check(between(up.m + 8, way) > 109.0, "the original sends it back up: the test has the case");
    check(between(flight.m + 8, way) < 0.05, "its way out is the way that it flies");
    check(square(flight), "a frame");
    check(flight.m[12] == 10.0f && flight.m[13] == 20.0f && flight.m[14] == 30.0f && flight.m[15] == up.m[15], "where it is stays");

    // Nothing turns it aside: it is as it was, whatever it points at.
    check(apart(frame::turned(up, flight, flight), up) < 0.0001, "straight on, it is not turned");

    // A bullet points where it flies: nothing is new for it.
    const Mat4 flat = pointing(3.0);
    Mat4 same;
    check(frame::ofFlight(climbing(3.0, 900.0), 900.0f, flat, same) && apart(same, flat) < 0.0001, "one that points along its way keeps its own frame");

    // Turned aside by 10 degrees: the way is, and what it points at goes along by as much.
    const Mat4 aside = pointing(-40.0);
    Mat4 there;
    check(frame::ofFlight(climbing(-40.0, 90.0), 90.0f, aside, there), "the way after it");
    const Mat4 after = frame::turned(up, flight, there);
    check(square(after), "still a frame");
    check(std::fabs(between(after.m + 8, up.m + 8) - 10.0) < 0.05, "it points 10 degrees further round");
    check(after.m[12] == 10.0f && after.m[14] == 30.0f, "and has not moved");

    // It falls along what is up for it, or against it; it tumbles; it lies there.
    Mat4 one;
    check(frame::ofFlight(Vec3{ 0.0f, -40.0f, 0.0f }, 40.0f, pointing(0.0), one) && square(one) && one.m[9] < -0.9999f, "straight down");
    check(frame::ofFlight(Vec3{ 0.0f, 40.0f, 0.0f }, 40.0f, pointing(0.0), one) && square(one) && one.m[9] > 0.9999f, "straight up");
    for (int i = 0; i < 360; i += 7)
        for (int k = -90; k <= 90; k += 9)
        {
            const Vec3 to = climbing(k, 25.0);
            const Vec3 any = Vec3{ static_cast<float>(to.z * std::sin(i / kDegrees)), to.y, static_cast<float>(to.z * std::cos(i / kDegrees)) };
            const float want[3] = { any.x / 25.0f, any.y / 25.0f, any.z / 25.0f };
            if (!frame::ofFlight(any, 25.0f, pointing(i * 0.5 - 90.0), one) || !square(one) || between(one.m + 8, want) > 0.1)
            {
                check(false, "every way out of every posture");
                i = 360;
                break;
            }
        }
    check(!frame::ofFlight(Vec3{ 0.0f, 0.0f, 0.0f }, 0.0f, up, one), "one that lies still has no way: the original goes on with its own");

    if (!s_failed)
        std::printf("penetrate_frame: all held\n");
    return s_failed ? 1 : 0;
}
