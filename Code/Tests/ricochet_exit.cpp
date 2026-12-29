// [TEMP] [CHOSEN, not recovered] Content-free checks of the way a round leaves the surface it bounces off
// (Game/Objects/Projectiles/RicochetComponents/RicochetExit.h). Made directions; no engine and no map.
#include "../BF2/Game/Objects/Projectiles/RicochetComponents/RicochetExit.h"

#include <cmath>
#include <cstdio>

using dice::hfe::Vec3;
using dice::hfe::world::ricochet_exit::keepOutOfSurface;
using dice::hfe::world::ricochet_exit::kLeastSine;

namespace {
unsigned checks = 0, failures = 0;
void check(bool condition, const char* message)
{
    ++checks;
    if (!condition) { ++failures; std::printf("FAIL: %s\n", message); }
}
Vec3 vec(float x, float y, float z) { Vec3 v; v.x = x; v.y = y; v.z = z; return v; }
Vec3 unit(Vec3 v)
{
    const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return vec(v.x / l, v.y / l, v.z / l);
}
float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }
}

int main()
{
    const Vec3 up = vec(0, 1, 0), down = vec(0, -1, 0), in = vec(600, -20, 0);

    Vec3 d = unit(vec(1, 0.1f, 0.05f)), before = d;
    keepOutOfSurface(d, in, up);
    check(d.x == before.x && d.y == before.y && d.z == before.z, "a way out of the surface stays as it is");

    d = before = unit(vec(1, -0.08f, 0.05f));
    keepOutOfSurface(d, in, up);
    check(near(d.x, before.x) && near(d.y, -before.y) && near(d.z, before.z), "a way into the surface is mirrored");

    d = before;
    keepOutOfSurface(d, in, down);
    check(near(d.y, -before.y), "the side comes from the incoming round, not from the normal");

    d = before;
    keepOutOfSurface(d, in, vec(0, 7, 0));
    check(near(d.y, -before.y) && near(dot(d, d), 1), "a normal of any length does");

    d = vec(1, 0, 0);
    keepOutOfSurface(d, in, up);
    check(d.y > 0.9f * kLeastSine && near(dot(d, d), 1), "a way along the surface is lifted off it");

    d = before;
    keepOutOfSurface(d, in, vec(0, 0, 0));
    check(d.x == before.x && d.y == before.y && d.z == before.z, "no normal, no change");

    // Every way that the cone of 0.2 can give, on surfaces that lie in all directions.
    unsigned into = 0, ways = 0;
    for (int n = 0; n < 200; ++n) {
        const float a = n * 0.7f, b = std::cos(n * 1.3f);
        const Vec3 normal = unit(vec(std::cos(a), b, std::sin(a)));
        const Vec3 side = unit(vec(-std::sin(a), 0, std::cos(a)));
        for (int g = 1; g <= 40; ++g) {
            const float s = std::sin(g * 0.0087f), c = std::sqrt(1 - s * s);
            const Vec3 incoming = vec((side.x * c - normal.x * s) * 700, (side.y * c - normal.y * s) * 700, (side.z * c - normal.z * s) * 700);
            for (int k = -10; k <= 10; ++k) {
                Vec3 way = unit(vec(side.x * c + normal.x * (s + k * 0.01f), side.y * c + normal.y * (s + k * 0.01f), side.z * c + normal.z * (s + k * 0.01f)));
                if (dot(way, normal) < 0) ++into;
                keepOutOfSurface(way, incoming, (n + k) & 1 ? normal : vec(-normal.x, -normal.y, -normal.z));
                ++ways;
                if (!(dot(way, normal) > 0.9f * kLeastSine) || !near(dot(way, way), 1)) {
                    check(false, "a round leaves the surface, and at its speed");
                    n = 200; g = 41; break;
                }
            }
        }
    }
    check(into > 1000, "the ways of the cone include ones into the surface");
    std::printf("%u checks, %u failures; %u of %u ways went into the surface before\n", checks, failures, into, ways);
    return failures ? 1 : 0;
}
