// [CHOSEN, not recovered] What a moved object changes in a level's lightmaps. A fast trace writes the scene it used
// next to the lightmaps; a later one reads it, finds the objects only one of the two scenes has, and traces again
// only the lightmaps their shadows could reach (FastLightmapTrace.cpp). Engine-free.

#ifndef BF2_GEOM_LIGHTMAPGENERATION_LIGHTMAPCHANGES_H
#define BF2_GEOM_LIGHTMAPGENERATION_LIGHTMAPCHANGES_H

#include <set>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace geom {

struct LightmapBox
{
    float low[3], high[3];
};

// The box around `box` placed by a row-major 4x4 transform.
LightmapBox lightmapPlacedBox(const LightmapBox& box, const float* transform);

// A caster, or a lamp with the box its light reaches. `key` is one line of text: a caster's starts with its lightmaps'
// name without the geom and lod (template=x=y=z, lower case, whole metres), then comes its placement.
struct LightmapSceneObject
{
    std::string key;
    LightmapBox box;
};

struct LightmapScene
{
    std::string                      setup;     // one line: all that changes every lightmap
    std::vector<LightmapSceneObject> objects;
};

// As text, a line per object. False for text that is not a whole scene.
std::string writeLightmapScene(const LightmapScene& scene);
bool readLightmapScene(const std::string& text, LightmapScene& scene);

// A light's reach: the shadows of directional lights, and the distance in which the sky's are.
struct LightmapReach
{
    struct Sun
    {
        float direction[3];                     // toward the light
        float distance;
        float fovDegrees;
    };
    std::vector<Sun> suns;
    float            sky;
};

// The objects only one of the scenes has, by their place in it. Two equal objects of one scene are two.
void lightmapSceneChanges(const LightmapScene& before, const LightmapScene& after, std::vector<size_t>& gone,
                          std::vector<size_t>& added);

// Whether `file`, an object's lightmap (template=<geom and lod>=x=y=z.dds), is one of an object `before` has and
// `after` has not.
class LightmapsGone
{
public:
    LightmapsGone(const LightmapScene& before, const LightmapScene& after);
    bool has(const std::string& file) const;

private:
    std::set<std::string> m_names;
};

// Whether something that came or went in `changed` can alter the light in `target`.
bool lightmapBoxReached(const LightmapBox& target, const LightmapBox& changed, const LightmapReach& reach);

inline bool lightmapBoxesMeet(const LightmapBox& a, const LightmapBox& b, float margin)
{
    for (int i = 0; i < 3; ++i)
        if (a.low[i] > b.high[i] + margin || b.low[i] > a.high[i] + margin)
            return false;
    return true;
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_GEOM_LIGHTMAPGENERATION_LIGHTMAPCHANGES_H
