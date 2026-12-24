// [CHOSEN, not recovered] See LightmapLamp.h.

// The editor's RendDX9 flavour and the stand-alone check are its only images.
#if (defined(BF2_IMAGE_RENDDX9) && defined(BF2_IMAGE_EDITOR) && BF2_IMAGE_EDITOR) || defined(BF2_LIGHTMAP_CHECK)

#include "LightmapLamp.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {
namespace geom {

namespace {

const float kMarkerRadius = 0.1f;               // the sphere of the generator's constructor

inline float dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline float unit(float value) { return value > 1.0f ? 1.0f : value > 0.0f ? value : 0.0f; }

// A circle's share of the square of half-side 1 around its centre.
float circleInSquare(float radius)
{
    if (radius <= 1.0f)
        return 0.78539816f * radius * radius;
    if (radius >= 1.41421356f)
        return 1.0f;
    return std::sqrt(radius * radius - 1.0f) + radius * radius * (0.78539816f - std::acos(1.0f / radius));
}

} // anonymous namespace

unsigned int distanceTexel(const float* direction, unsigned int size)
{
    int axis = 0;
    for (int i = 1; i < 3; ++i)
        if (std::fabs(direction[i]) > std::fabs(direction[axis]))
            axis = i;
    const float length = std::max(std::fabs(direction[axis]), 1.0e-20f);
    const float u = direction[(axis + 1) % 3] / length, v = direction[(axis + 2) % 3] / length;
    const int last = static_cast<int>(size) - 1;
    const int x = std::min(last, std::max(0, static_cast<int>((u * 0.5f + 0.5f) * static_cast<float>(size))));
    const int y = std::min(last, std::max(0, static_cast<int>((0.5f - v * 0.5f) * static_cast<float>(size))));
    const unsigned int face = static_cast<unsigned int>(2 * axis + (direction[axis] < 0.0f ? 1 : 0));
    return (face * size + static_cast<unsigned int>(y)) * size + static_cast<unsigned int>(x);
}

float lampLight(const LightmapLamp& lamp, const LightmapLampTerm& term, const std::vector<float>& distances,
                unsigned int size, const float* position, const float* normal)
{
    float to[3] = { lamp.position[0] - position[0], lamp.position[1] - position[1], lamp.position[2] - position[2] };
    const float distance = std::sqrt(dot(to, to));
    if (distance >= lamp.radius || distance < 1.0e-4f)
        return 0.0f;
    for (int i = 0; i < 3; ++i)
        to[i] /= distance;
    const float share = distance / lamp.radius;
    float response = unit(1.0f - share * share);
    if (!term.noPhongAngle)
    {
        const float facing = dot(normal, to);
        response *= facing <= 0.0f ? 0.0f : unit(term.power == 1.0f ? facing : std::pow(facing, term.power));
    }
    if (response <= 0.0f && lamp.softness == 0.0f && lamp.intensity > 0.0f)
        return 0.0f;

    // The sample's view: forward to the lamp, right and up as calcLookAtMatrix makes them.
    float right[3] = { to[2], 0.0f, -to[0] };
    const float across = std::sqrt(dot(right, right));
    if (across > 1.0e-5f)
        for (int i = 0; i < 3; ++i)
            right[i] /= across;
    else
        right[0] = 1.0f, right[2] = 0.0f;
    const float up[3] = { to[1] * right[2] - to[2] * right[1], to[2] * right[0] - to[0] * right[2],
                          to[0] * right[1] - to[1] * right[0] };

    // Is the lamp itself in sight? Nine directions around the sample's, a texel apart, soften the texels' steps.
    const float slack = 0.03f + 3.0f * distance / static_cast<float>(size);
    const float spread = 2.0f / static_cast<float>(size);
    float clear = 0.0f;
    for (int i = 0; i < 9; ++i)
    {
        float from[3];
        for (int k = 0; k < 3; ++k)
            from[k] = -to[k] + spread * (static_cast<float>(i % 3 - 1) * right[k] + static_cast<float>(i / 3 - 1) * up[k]);
        clear += distances[distanceTexel(from, size)] >= distance - slack ? 1.0f / 9.0f : 0.0f;
    }

    // The window's share the marker sphere fills. The shipped trace overwrites the diagonal of the marker's
    // world-view matrix with the light's scale, which stretches the sphere; its outline's area follows.
    const float half = distance * std::tan(0.5f * 0.017453292f * lamp.fovDegrees);
    float x[3], y[3];
    for (int i = 0; i < 3; ++i)
    {
        x[i] = dot(lamp.axes[i], right);
        y[i] = dot(lamp.axes[i], up);
    }
    x[0] = lamp.scale[0];
    y[1] = lamp.scale[1];
    const float stretch = std::sqrt(std::sqrt(std::max(0.0f, dot(x, x) * dot(y, y) - dot(x, y) * dot(x, y))));
    const float marker = half > 0.0f ? circleInSquare(kMarkerRadius * stretch / half) : 1.0f;

    // The rest of the window is lit where nothing lies behind the lamp up to the view distance: 0 in a room.
    float open = 0.0f;
    if (marker < 1.0f && clear > 0.0f)
        for (int i = 0; i < 16; ++i)
        {
            const float a = (static_cast<float>(i % 4) - 1.5f) * 0.5f * half / distance;
            const float b = (static_cast<float>(i / 4) - 1.5f) * 0.5f * half / distance;
            float behind[3];
            for (int k = 0; k < 3; ++k)
                behind[k] = to[k] + a * right[k] + b * up[k];
            open += distances[distanceTexel(behind, size)] >= lamp.viewDistance - distance ? 1.0f / 16.0f : 0.0f;
        }

    float shown = lamp.brightness;
    if (lamp.spot)
    {
        const float along = unit(-dot(to, lamp.direction));
        shown *= unit(along * along - (1.0f - lamp.coneAngle));
    }
    const float lit = clear * (marker * unit(shown) + (1.0f - marker) * open);
    if (lamp.intensity > 0.0f)
        return (response + lamp.softness) / (lamp.softness + 1.0f) * lamp.intensity * lit;
    return -unit((1.0f - lit) * lamp.shadowIntensity);
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_EDITOR || BF2_LIGHTMAP_CHECK
