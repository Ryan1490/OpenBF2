// [CHOSEN, not recovered] docs/effects.md. What the fx. lines of a mod say about one source of particles, as the renderer has it. The game keeps them
// (Game/Effects/EffectStore.h); the renderer asks for those of a template by its name, and again when they have changed (category 11, as RendMisc/FeelLook.h).
#ifndef RENDMISC_EFFECTLINES_H
#define RENDMISC_EFFECTLINES_H

#include "../Math/Vec3.h"

namespace dice {
namespace hfe {

const unsigned int kEffectLinesEvent = 49;              // EffectLinesAsk
const unsigned int kEffectChainEvent = 50;              // EffectChain: another effect begins

struct EffectPoint { float at, value; };                // of a curve: 0 is birth and 1 the end

struct EffectLines
{
    enum { kBursts = 8, kPoints = 9, kChains = 6 };
    enum Shape { NoShape, Cone, Ring, Disc, Row, Camera };
    enum Moment { Birth, Hit, Death };

    struct Burst { float at; int many; };
    struct Chain { Moment when; const char* effect; float chance, many; };      // `many`: a second, 0: as many as come

    int    bursts = 0;
    Burst  burst[kBursts];
    float  perMetre = 0.0f;
    Shape  shape = NoShape;
    float  size = 0.0f, width = 0.0f;                   // cone: angle in degrees and radius

    float  turbulence = 0.0f, eddy = 1.0f;              // metres a second squared, metres
    float  vortex = 0.0f, vortexRadius = 1.0f;          // turns a second, metres
    float  hugGround = 0.0f;

    int    sizePoints = 0, opacityPoints = 0;
    EffectPoint sizeCurve[kPoints], opacityCurve[kPoints];
    float  hot[2] = { 0.0f, 0.0f };                     // degrees above absolute zero, at birth and at the end; 0: its own colours
    float  groundColour = 0.0f;                         // how much of that of the ground where it begins

    int    chains = 0;
    Chain  chain[kChains];

    // Of those that only decorate; all but the first need Direct3D 12 (docs/effects.md, "On the graphics card").
    bool   decor = false;
    float  count = 1.0f;                                // the card makes so many of each one
    bool   solid = false;                               // hides what is behind it, like a stone
    float  rest = 0.0f;                                 // seconds that one lies where it fell
    float  stretch = 0.0f;                              // seconds of its way that one is long
    float  lit = 0.0f;                                  // how much of the light of the level it takes
    float  softEdge = 0.0f;                             // metres
    const char* relief[2] = { 0, 0 };                   // two textures: what comes through of the light from each of six sides
    const char* motionMap = 0;                          // how it moves from one picture of its sheet to the next,
    float  motion = 0.0f;                               // at most, of the width of a picture
    bool   hasLook() const { return softEdge > 0.0f || relief[0] || motionMap; }
};

struct EffectLinesAsk
{
    unsigned           size = sizeof(EffectLines);      // a renderer that was made for another game gets none
    const char*        name = 0;                        // of the template; 0: only the version is wanted
    unsigned           version = 0;                     // comes back: another one than last time, and everything known is old
    const EffectLines* lines = 0;                       // comes back: 0, the mod says nothing about it
};

struct EffectChain
{
    const char* effect;
    Vec3        at, up;
};

// Of a curve at `t`.
inline float effectCurve(const EffectPoint* points, int count, float t)
{
    if (count <= 0) return 1.0f;
    if (t <= points[0].at) return points[0].value;
    for (int i = 1; i < count; ++i)
        if (t < points[i].at)
        {
            const float wide = points[i].at - points[i - 1].at;
            return wide > 0.0f ? points[i - 1].value + (points[i].value - points[i - 1].value) * (t - points[i - 1].at) / wide : points[i].value;
        }
    return points[count - 1].value;
}

} // namespace hfe
} // namespace dice

#endif // RENDMISC_EFFECTLINES_H
