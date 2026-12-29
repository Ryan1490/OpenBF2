// [CHOSEN, not recovered] docs/effects.md. What the fx. lines of a mod say about one source of particles, as the renderer has it. The game keeps them
// (Game/Effects/EffectStore.h); the renderer asks for those of a template by its name, and again when they have changed (category 11, as RendMisc/FeelLook.h).
#ifndef RENDMISC_EFFECTLINES_H
#define RENDMISC_EFFECTLINES_H

#include "../Math/Vec3.h"

namespace dice {
namespace hfe {

const unsigned int kEffectLinesEvent = 49;              // EffectLinesAsk
const unsigned int kEffectChainEvent = 50;              // EffectChain: another effect begins
const unsigned int kEffectScaleEvent = 51;              // EffectScaleAsk: the renderer makes a source just now, and asks how large the effect is that it belongs to
const unsigned int kEffectRayEvent = 52;                // EffectRay: how far one sees from there
const unsigned int kEffectDriveEvent = 53;              // EffectDriveAsk: how what carries the source is
const unsigned int kEffectRoomEvent = 56;               // EffectRoomAsk: the walls about a source

struct EffectPoint { float at, value; };                // of a curve: 0 is birth and 1 the end

struct EffectLines
{
    enum { kBursts = 8, kPoints = 9, kChains = 6, kWhens = 4, kDrives = 6 };
    enum Shape { NoShape, Cone, Ring, Disc, Row, Camera };
    enum Moment { Birth, Hit, Death };
    enum State { Dry = 1, Wet = 2, Rain = 4, Snow = 8, Day = 16, Night = 32, Water = 64, Air = 128 };

    enum Driven { Count, Size, Opacity, Speed, Life };
    enum Driver { BySpeed, ByHeight, ByWind, ByRain, ByWet, ByEngine, ByHeat, ByDamage, ByAmmo };   // from ByEngine on the game is asked: 0 to 1

    struct Burst { float at; int many; };
    struct Drive { Driven what; Driver by; float from, to, least, most; };          // times `least` at `from` and `most` at `to`
    struct Chain { Moment when; const char* effect; float chance, many; };      // `many`: a second, 0: as many as come

    int    bursts = 0;
    Burst  burst[kBursts];
    float  perMetre = 0.0f;
    Shape  shape = NoShape;
    float  size = 0.0f, width = 0.0f;                   // cone: angle in degrees and radius
    float  fromGround = 0.0f;                           // on the ground under the source, up to this height of it; 0: at the source
    float  fromRay = 0.0f;                              // where a line from the source meets something, up to this far; 0: at the source
    float  beam = 0.0f, beamWidth = 0.02f;              // one picture from the source to where such a line ends; 0: no beam. Metres
    const char* trail = 0;                              // of a mesh: the sprites that each piece leaves behind it

    float  turbulence = 0.0f, eddy = 1.0f;              // metres a second squared, metres
    float  vortex = 0.0f, vortexRadius = 1.0f;          // turns a second, metres
    float  hugGround = 0.0f;
    float  walls = 0.0f;                                // metres: walls stop them as far as that from the source, and near one they are no larger than there is room

    int    sizePoints = 0, opacityPoints = 0;
    EffectPoint sizeCurve[kPoints], opacityCurve[kPoints];
    float  hot[2] = { 0.0f, 0.0f };                     // degrees above absolute zero, at birth and at the end; 0: its own colours
    float  groundColour = 0.0f;                         // how much of that of the ground where it begins

    int      whens = 0;                                 // something is born only while each of them has one State that is so
    unsigned when[kWhens];
    int    drives = 0;
    Drive  drive[kDrives];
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
    float  glow = 0.0f;                                 // of the flames in the fourth channel of the second one
    float  haze = 0.0f;                                 // it is not seen and bends what is behind it, by so much of the height of the picture at 10 m
    const char* motionMap = 0;                          // how it moves from one picture of its sheet to the next,
    float  motion = 0.0f;                               // at most, of the width of a picture
    bool   hasLook() const { return softEdge > 0.0f || haze > 0.0f || relief[0] || motionMap; }
};

struct EffectLinesAsk
{
    unsigned           size = sizeof(EffectLines);      // a renderer that was made for another game gets none
    const char*        name = 0;                        // of the template; 0: only the version is wanted
    unsigned           version = 0;                     // comes back: another one than last time, and everything known is old
    const EffectLines* lines = 0;                       // comes back: 0, the mod says nothing about it
};

struct EffectScaleAsk { float scale = 1.0f; };

struct EffectDriveAsk
{
    const void*         source;                         // the instance
    EffectLines::Driver by;
    float               is;                             // comes back; 0 when what carries it has nothing of the kind
};

struct EffectRoomAsk
{
    float                at[3];                         // the source
    float                metres;
    const unsigned char* texels;                        // comes back, as the next one: Game/Smoke/SmokeVolume.h, Cells. 0: nothing is there, or not known yet. Good for this update
    float                low[3];
    float                inside[3];                     // comes back with `texels`: a place that is surely on the side of the walls where the source is
    bool                 making;                        // comes back: walls are there, and what they leave free is still being worked out
};

struct EffectRay
{
    const void* source;                                 // the instance that it comes from: what carries that does not stop it
    Vec3        from, way;                              // `way` is as long as it goes at most
    float       free;                                   // comes back: the share of `way` before the first thing on it; 1: nothing is there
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
