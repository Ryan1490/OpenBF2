// [CHOSEN, not recovered] The fast visibility calculation of the lightmap generator (OpenBF2, not retail).
//
// The shipped generator (LightmapGeneration.cpp) draws one 16 x 16 view per sample and light. This one turns
// the loop round: for each light it picks directions inside the light's view cone, rasterises the whole scene
// once per direction into per-pixel fragment lists, and tests every sample against the list of its pixel.
// The lists keep every surface along the ray, so a light's view distance (10 m for a sky light, 500 m for the
// sun in the levels DICE shipped) limits the shadows as the far plane of the shipped views does.
//
// It runs on its own Direct3D 11 device, beside the renderer's Direct3D 9 one, and knows nothing of the engine:
// plain arrays in, two sums per sample out. d3d11.dll and d3dcompiler_47.dll are loaded at run time, so the
// image gains no import; create() answers null where they are missing and the caller keeps the shipped trace.

#ifndef BF2_GEOM_LIGHTMAPGENERATION_DIRECTIONTRACER_H
#define BF2_GEOM_LIGHTMAPGENERATION_DIRECTIONTRACER_H

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace geom {

// A world-space occluder vertex; u and v are read only under an alpha texture.
struct TracerVertex
{
    float x, y, z;
    float u, v;
};

// The coverage of an alpha-tested material: one byte per texel, wrapped, kept where above `threshold`.
struct TracerAlphaTexture
{
    unsigned int               width;
    unsigned int               height;
    std::vector<unsigned char> alpha;
    unsigned char              threshold;       // the shipped silhouette shader's AlphaRef is 50
};

// A run of triangles. A trace draws the ranges whose mask shares a bit with its own.
struct TracerRange
{
    unsigned int firstIndex;
    unsigned int indexCount;
    int          alphaTexture;                  // index into TracerScene::textures, -1 for a solid surface
    unsigned int mask;
    bool         oneSided;                      // seen only from the side its triangles wind counter-clockwise on
};

struct TracerScene
{
    std::vector<TracerVertex>       vertices;
    std::vector<unsigned int>       indices;    // triangle lists
    std::vector<TracerRange>        ranges;
    std::vector<TracerAlphaTexture> textures;
};

struct TracerSample
{
    float position[3];                          // already moved off the surface (sampleOffset)
    float normal[3];
};

// The two sums a trace accumulates: the sun's (direct) and the sky's (GI) contributions.
struct TracerResult
{
    float direct;
    float sky;
};

// How a light's angle term is made, as the shipped intensity trace does (LightmapGeneration::traceIntensity).
struct TracerLight
{
    TracerLight();

    float        direction[3];                  // toward the light; not normalised, its length scales the term
    float        fovDegrees;                    // the square view cone's full angle
    float        viewDistance;                  // metres along the cone's axis; farther occluders are not seen
    float        intensity;                     // above 0: adds term * visibility * intensity
    float        shadowIntensity;               // intensity <= 0: subtracts (1 - visibility) * shadowIntensity
    float        softness;
    float        responsePower;                 // the phong angle mode's exponent, 1 for none
    bool         noPhongAngle;                  // the term is 1 above 0.1 for a directional light, else 0
    bool         thresholdTerm;                 // the term is 1 from 0.1 up, else 0 (generationMethod bit 2)
    bool         darkenedBySun;                 // the term is multiplied by 1 - the sun's (generationMethod bit 0)
    float        sunDirection[3];               // for darkenedBySun
    bool         sky;                           // sums into TracerResult::sky, else into direct
    unsigned int mask;                          // the scene ranges that cast shadows for it
    unsigned int directions;                    // how many directions fill the cone
    float        texel;                         // metres per pixel of the rasterised scene
};

// A run of samples with a scene of its own: it sees the ranges that share a bit with both its mask and the light's
// (the meshes at the samples' own level of detail, say).
struct TracerSampleGroup
{
    unsigned int first;
    unsigned int count;
    unsigned int mask;
};

class DirectionTracer
{
public:
    // Null, with the reason in `error`, without Direct3D 11 hardware or the shader compiler. `software`
    // uses the WARP rasteriser instead (the checks on machines without a graphics card).
    static DirectionTracer* create(bool software, std::string& error);
    ~DirectionTracer();

    // The most samples one trace holds on this device.
    unsigned int maxSamples() const;

    // Uploads the occluders; the arrays may be freed afterwards. Replaces an earlier scene.
    bool setScene(const TracerScene& scene, std::string& error);

    // Starts a set of `count` samples (at most maxSamples()) with cleared sums.
    bool beginSamples(unsigned int count, std::string& error);
    // Fills samples [first, first + count). Every sample of the set is filled before trace().
    void setSamples(unsigned int first, const TracerSample* samples, unsigned int count);

    // Adds `light`'s contribution to every sample of `groups`.
    bool trace(const TracerLight& light, const std::vector<TracerSampleGroup>& groups, std::string& error);

    // Copies the sums of samples [first, first + count).
    bool readResults(unsigned int first, unsigned int count, TracerResult* out, std::string& error);

    // The distance from `centre` to the nearest surface of the ranges sharing a bit with `mask`, around it: six square
    // faces of `size` texels a side, +x -x +y -y +z -z, where face a looks along axis a with axis a+1 to the right
    // and axis a+2 up (LightmapLamp.h, distanceTexel). 1e30 where there is none.
    bool distancesAround(const float* centre, unsigned int mask, unsigned int size, std::vector<float>& distances,
                         std::string& error);

    // Rasterised scenes and the most fragments one held, since create().
    unsigned int passCount() const;
    unsigned int peakFragments() const;
    const std::string& deviceName() const;

private:
    struct State;
    explicit DirectionTracer(State* state);
    DirectionTracer(const DirectionTracer&);
    DirectionTracer& operator=(const DirectionTracer&);

    State* m_state;
};

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_GEOM_LIGHTMAPGENERATION_DIRECTIONTRACER_H
