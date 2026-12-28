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

// HeatHair.x for a matrix `clip`, rows of the world onto the screen. Its third column is so many of the fourth and a number on top: that one, over the
// distance, is what depth tells distances apart by. The shader gets it as in Direct3D 9, where nearer is less, with a reversed projection too: the layer
// of Direct3D 12 turns round what a shader adds to its depth (docs/direct3d-12.md, "Vertex shaders").
inline float heatHair(const float* clip)
{
    const double across = double(clip[3]) * clip[3] + double(clip[7]) * clip[7] + double(clip[11]) * clip[11];
    if (!(across > 0.0))
        return 0.0f;
    const double along = (double(clip[2]) * clip[3] + double(clip[6]) * clip[7] + double(clip[10]) * clip[11]) / across, number = clip[14] - along * clip[15];
    return static_cast<float>(number < 0.0 ? number : -number);
}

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
