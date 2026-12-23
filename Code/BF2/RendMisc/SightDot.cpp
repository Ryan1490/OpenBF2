// [CHOSEN, not recovered] See SightDot.h.
#include "SightDot.h"

#include <cmath>

namespace dice {
namespace hfe {
namespace sightdot {

int seen(const SightDot& dot, const Vec3& eye, float shape, Edge (&edge)[kMostEdges])
{
    const float* const m = dot.glass.m;
    const float x = m[12] - eye.x, y = m[13] - eye.y, z = m[14] - eye.z;                    // from the eye to the middle of the glass
    const float right = x * m[0] + y * m[1] + z * m[2], up = x * m[4] + y * m[5] + z * m[6], ahead = x * m[8] + y * m[9] + z * m[10];
    if (ahead < 0.02f || dot.wide <= 0.0f || dot.high <= 0.0f || dot.across <= 0.0f || shape <= 0.0f)
        return 0;
    // The light leaves the glass everywhere in the same direction for one point of the picture. So a direction from the eye is a place in it.
    const float high = 2.0f * ahead * std::tan(0.5f * dot.across), wide = shape * high;
    const int points = dot.round ? kMostEdges : 4;
    float least[2] = { 2.0f, 2.0f }, most[2] = { -1.0f, -1.0f };
    for (int i = 0; i < points; ++i)
    {
        const float turn = 6.2831853f * (static_cast<float>(i) + (dot.round ? 0.0f : 0.5f)) / static_cast<float>(points);
        const float h = dot.round ? dot.wide * std::cos(turn) : std::cos(turn) > 0.0f ? dot.wide : -dot.wide;
        const float v = dot.round ? dot.high * std::sin(turn) : std::sin(turn) > 0.0f ? dot.high : -dot.high;
        Edge& one = edge[i];
        one.way.x = x + h * m[0] + v * m[4];
        one.way.y = y + h * m[1] + v * m[5];
        one.way.z = z + h * m[2] + v * m[6];
        one.u = 0.5f + (right + h) / wide;
        one.v = 0.5f - (up + v) / high;
        const float at[2] = { one.u, one.v };
        for (int k = 0; k < 2; ++k)
        {
            least[k] = at[k] < least[k] ? at[k] : least[k];
            most[k] = at[k] > most[k] ? at[k] : most[k];
        }
    }
    return least[0] < 1.0f && most[0] > 0.0f && least[1] < 1.0f && most[1] > 0.0f ? points : 0;
}

int glassOf(const SightDot& dot, const Vec3& eye, Edge (&edge)[kMostEdges])
{
    SightDot whole = dot;
    whole.across = 3.0f;                        // a picture that is wider than any glass
    return seen(whole, eye, 1.0f, edge);
}

} // namespace sightdot
} // namespace hfe
} // namespace dice
