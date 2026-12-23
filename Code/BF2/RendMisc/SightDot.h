// [CHOSEN, not recovered] docs/accessories.md, "What one sees in the glass". The mark of a sight is as good as endlessly far away: one sees it in
// the direction in which the weapon points, wherever the eye is behind the glass, and only in the glass. The renderer asks for it once the
// weapon in the player's hands is drawn. That is an event, so its two exports stay the only ones (RendDX9Abi/RendDX9.def).
#ifndef RENDMISC_SIGHTDOT_H
#define RENDMISC_SIGHTDOT_H

#include "../Math/Mat4.h"

namespace dice {
namespace hfe {

// Of the renderer's events, category 11. Its data is a SightDot with `number` set, which the game fills in.
const unsigned int kSightDotEvent = 41;
const int          kSightDots = 4;          // pictures over each other in one sight: marks, and what shines on them

struct SightDot
{
    int   number;                           // which of them, from 0
    char  texture[200];                     // a file of the game; empty: there is none with that number
    float across;                           // radians, from the lower edge of the picture to the upper one
    float red, green, blue;                 // it shines: no light of the level falls on it
    float gain;                             // of the first one: how many times brighter the world is in the glass at most, in one colour; 0: as it is
    float nightRed, nightGreen, nightBlue;
    float wide, high;                       // half of the glass, metres
    bool  round;
    Mat4  glass;                            // in the world: its middle, and the way the sight looks along the third axis
};

namespace sightdot {

struct Edge
{
    Vec3  way;                              // from the eye to a point on the edge of the glass
    float u, v;                             // and what of the picture he sees there; it ends at 0 and 1
};
const int kMostEdges = 32;

// The glass, with the picture far behind it. `shape`: how wide the picture is by its height. How many points the edge has; 0: he sees nothing of
// the picture in it. Code/Tests/sight_dot.cpp.
int seen(const SightDot& dot, const Vec3& eye, float shape, Edge (&edge)[kMostEdges]);

// All of the glass, whatever he sees of the picture in it.
int glassOf(const SightDot& dot, const Vec3& eye, Edge (&edge)[kMostEdges]);

} // namespace sightdot
} // namespace hfe
} // namespace dice

#endif // RENDMISC_SIGHTDOT_H
