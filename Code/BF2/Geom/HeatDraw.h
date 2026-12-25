// [CHOSEN, not recovered] docs/visions.md. A mesh drawn once more as nothing but its shape, at the place and in the detail that it had just now: RendDX9/Vision.cpp. The meshes
// answer with this when they are asked for it; it is no interface, and only this engine knows it.
#ifndef GEOM_HEATDRAW_H
#define GEOM_HEATDRAW_H

namespace dice {
namespace hfe {
namespace geom {

const unsigned int kHeatQuery = 0x4F425648u;

struct HeatPass                                     // the effect whose pass has begun, and its parameters
{
    void* effect;
    void* bones;                                    // float4x3[26]
    void* world;                                    // float4x4: of the body whose bones they are
    void* unpack;                                   // float4: what the numbers of a vertex are multiplied with
};

struct HeatDrawer
{
    bool skinned;                                   // two bones to a vertex, in the space of the body; else one part, in the world
    void (*draw)(void* mesh, const HeatPass& pass);
};

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_HEATDRAW_H
