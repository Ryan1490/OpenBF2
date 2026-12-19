// [CHOSEN, not recovered] A point or spot light of the level in the fast lightmap trace: the shipped intensity trace's
// answer for one sample (LightmapGeneration::traceIntensity) from the distances around the lamp, which
// DirectionTracer::distancesAround draws once, where the shipped trace draws the scene again for every sample.
// Engine-free.

#ifndef BF2_GEOM_LIGHTMAPGENERATION_LIGHTMAPLAMP_H
#define BF2_GEOM_LIGHTMAPGENERATION_LIGHTMAPLAMP_H

#include <vector>

namespace dice {
namespace hfe {
namespace geom {

struct LightmapLamp
{
    float axes[3][3];                           // the light's rotation, its x, y and z axes in the world
    float position[3];
    float radius;                               // attenuationRange2: no light beyond
    float fovDegrees;                           // the square window around the lamp the shipped trace looks through
    float intensity;
    float shadowIntensity;
    float softness;
    float brightness;                           // the colour's mean
    float scale[3];                             // of the 0.1 m sphere the shipped trace draws at the lamp
    float viewDistance;
    bool  spot;
    float direction[3];                         // a spot's, and its cone angle in radians
    float coneAngle;
};

// The term's shaping, as the generator has it (TracerLight's).
struct LightmapLampTerm
{
    float power;                                // responseCurve's exponent
    bool  noPhongAngle;
};

// What the lamp adds to a sample. `distances` holds the six faces of distancesAround, `size` texels a side.
float lampLight(const LightmapLamp& lamp, const LightmapLampTerm& term, const std::vector<float>& distances,
                unsigned int size, const float* position, const float* normal);

// The texel of distancesAround's array that looks along `direction`.
unsigned int distanceTexel(const float* direction, unsigned int size);

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_GEOM_LIGHTMAPGENERATION_LIGHTMAPLAMP_H
