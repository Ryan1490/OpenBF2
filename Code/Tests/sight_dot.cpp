// The dot of a sight: docs/accessories.md.
#include "../BF2/RendMisc/SightDot.h"

#include <cmath>
#include <cstdio>

using namespace dice::hfe;

namespace {

int s_failed = 0;

void check(bool right, const char* what)
{
    if (right)
        return;
    ++s_failed;
    std::printf("sight dot: %s\n", what);
}

bool near(float a, float b) { return std::fabs(a - b) < 1e-5f; }

// 15 cm before the eye, moved aside and turned to the right
SightDot sight(float x, float y, float turned)
{
    SightDot dot = {};
    dot.across = 0.02f;
    dot.wide = dot.high = 0.012f;
    dot.round = true;
    float* const m = dot.glass.m;
    m[0] = m[10] = std::cos(turned);
    m[2] = -std::sin(turned);
    m[8] = std::sin(turned);
    m[5] = m[15] = 1.0f;
    m[12] = x;
    m[13] = y;
    m[14] = 0.15f;
    return dot;
}

Vec3 middle(const Vec3 (&corners)[4])
{
    Vec3 at = { 0.0f, 0.0f, 0.0f };
    for (const Vec3& corner : corners)
    {
        at.x += 0.25f * corner.x;
        at.y += 0.25f * corner.y;
        at.z += 0.25f * corner.z;
    }
    return at;
}

} // anonymous namespace

int main()
{
    const Vec3 eye = { 0.0f, 0.0f, 0.0f };
    Vec3 corners[4];
    float strength = 0.0f;
    const auto seen = [&](const SightDot& dot) { return sightdot::seen(dot, eye, corners, strength); };
    check(seen(sight(0.0f, 0.0f, 0.0f)) && strength == 1.0f, "straight behind the glass");
    check(near(middle(corners).x, 0.0f) && near(middle(corners).z, 0.15f), "it is on the glass, where the weapon points");
    check(near(corners[1].x - corners[0].x, 2.0f * 0.15f * std::tan(0.01f)) && corners[0].y > corners[2].y, "as large as it should be, and the right way up");
    check(seen(sight(0.006f, -0.004f, 0.0f)) && near(middle(corners).x, 0.0f) && near(middle(corners).y, 0.0f), "the weapon sways: the dot stays on the target");
    check(!seen(sight(0.013f, 0.0f, 0.0f)), "and is gone when the glass is no longer before the eye");
    check(seen(sight(0.0115f, 0.0f, 0.0f)) && strength > 0.1f && strength < 0.6f, "it fades at the edge of the glass");
    check(seen(sight(0.15f * std::sin(0.05f), 0.0f, 0.05f)) && near(middle(corners).x / middle(corners).z, std::tan(0.05f)), "the weapon turns: the dot goes with it");
    SightDot dot = sight(0.0f, 0.0f, 0.0f);
    dot.glass.m[14] = -0.15f;
    check(!seen(dot), "not from the other side");
    dot = sight(0.010f, 0.010f, 0.0f);
    check(!seen(dot), "a round glass has no corners");
    dot.round = false;
    check(seen(dot), "another one has");
    dot.high = 0.009f;
    check(!seen(dot), "as wide and as high as it is");
    std::printf(s_failed ? "sight dot: %d check(s) failed\n" : "sight dot: all checks passed\n", s_failed);
    return s_failed ? 1 : 0;
}
