// [CHOSEN, not recovered] docs/visions.md. A mesh drawn once more as nothing but its shape, at the place and in the detail that it had just now: RendDX9/Vision.cpp. The meshes
// answer with this when they are asked for it; it is no interface, and only this engine knows it.
#ifndef GEOM_HEATDRAW_H
#define GEOM_HEATDRAW_H

namespace dice {
namespace hfe {

struct Mat4;

namespace geom {

const unsigned int kHeatQuery = 0x4F425648u;

// The shader draws warmth a hair nearer to the eye, in metres (openbf2_vision.fx, Placed). The device adds only what a depth buffer of 24 bits rounds away
// far off: three of its steps, 16 centimetres at 300 metres. The 0.00001 of a road were 9 metres there, and a man behind a wall shone through it. A
// reversed depth of floating point keeps the hair at any distance. Tests/heat_depth.cpp
inline float heatBias(bool reversed) { return reversed ? 0.0f : -3.0f / 16777216.0f; }

struct HeatPass                                     // the effect whose pass has begun, and its parameters
{
    void* effect;
    void* bones;                                    // float4x3[26]
    void* world;                                    // float4x4: of the body whose bones they are
    void* unpack;                                   // float4: what the numbers of a vertex are multiplied with
    void* whole;                                    // float4x4: `world` and `clip` in one, multiplied as for the shaders of the mod
    const Mat4* clip;                               // from the world onto the screen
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
