// What one sees in the glass of a sight: docs/accessories.md.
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

bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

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

const Vec3     kEye = { 0.0f, 0.0f, 0.0f };
sightdot::Edge s_edge[sightdot::kMostEdges];
int            s_points = 0;

bool seen(const SightDot& dot, float shape = 1.0f)
{
    s_points = sightdot::seen(dot, kEye, shape, s_edge);
    return s_points > 0;
}

// Whether all the edge shows what a picture far away in the direction `turned` would show there
bool farAway(float turned, float across, float shape)
{
    const float ahead[3] = { std::sin(turned), 0.0f, std::cos(turned) }, right[3] = { std::cos(turned), 0.0f, -std::sin(turned) };
    for (int i = 0; i < s_points; ++i)
    {
        const Vec3& way = s_edge[i].way;
        const float along = way.x * ahead[0] + way.z * ahead[2], aside = way.x * right[0] + way.z * right[2], high = 2.0f * std::tan(0.5f * across);
        if (!near(s_edge[i].u, 0.5f + aside / along / (shape * high)) || !near(s_edge[i].v, 0.5f - way.y / along / high))
            return false;
    }
    return s_points > 0;
}

} // anonymous namespace

int main()
{
    check(seen(sight(0.0f, 0.0f, 0.0f)) && s_points == sightdot::kMostEdges && farAway(0.0f, 0.02f, 1.0f), "straight behind the glass");
    float widest = 0.0f;
    for (int i = 0; i < s_points; ++i)
        widest = std::fmax(widest, std::sqrt(s_edge[i].way.x * s_edge[i].way.x + s_edge[i].way.y * s_edge[i].way.y));
    check(near(widest, 0.012f) && near(s_edge[0].way.z, 0.15f), "nothing of it leaves the glass");
    check(s_edge[sightdot::kMostEdges / 4].way.y > 0.0f && s_edge[sightdot::kMostEdges / 4].v < 0.0f, "the right way up, and smaller than the glass");
    check(seen(sight(0.006f, -0.004f, 0.0f)) && farAway(0.0f, 0.02f, 1.0f), "the weapon sways: the dot stays on the target");
    check(!seen(sight(0.015f, 0.0f, 0.0f)), "and is gone when the glass is no longer before the eye");
    check(seen(sight(0.013f, 0.0f, 0.0f)) && farAway(0.0f, 0.02f, 1.0f), "at the edge of the glass a part of it is seen");
    check(seen(sight(0.15f * std::sin(0.05f), 0.0f, 0.05f)) && farAway(0.05f, 0.02f, 1.0f), "the weapon turns: the dot goes with it");
    SightDot dot = sight(0.0f, 0.0f, 0.0f);
    dot.glass.m[14] = -0.15f;
    check(!seen(dot), "not from the other side");
    dot = sight(0.004f, 0.0f, 0.0f);
    dot.across = 0.5f;
    check(seen(dot, 2.0f) && farAway(0.0f, 0.5f, 2.0f) && s_edge[0].u < 1.0f && s_edge[0].u > 0.0f, "of a picture that is larger than the glass he sees the middle");
    dot = sight(0.0f, 0.0f, 0.0f);
    dot.round = false;
    dot.high = 0.009f;
    check(seen(dot) && s_points == 4 && farAway(0.0f, 0.02f, 1.0f) && near(s_edge[0].way.x, 0.012f) && near(s_edge[0].way.y, 0.009f) && near(s_edge[2].way.x, -0.012f),
          "a glass with corners");
    dot.high = 0.0f;
    check(!seen(dot), "a glass has a size");
    std::printf(s_failed ? "sight dot: %d check(s) failed\n" : "sight dot: all checks passed\n", s_failed);
    return s_failed ? 1 : 0;
}
