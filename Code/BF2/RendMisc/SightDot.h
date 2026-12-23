// [CHOSEN, not recovered] docs/accessories.md, "The dot of a sight". In a red dot sight one sees a mark that stands in the direction in which
// the weapon points, wherever the eye is behind the glass, and only in the glass. The renderer asks for it once the weapon in the player's hands
// is drawn. That is an event, so its two exports stay the only ones (RendDX9Abi/RendDX9.def).
#ifndef RENDMISC_SIGHTDOT_H
#define RENDMISC_SIGHTDOT_H

#include "../Math/Mat4.h"

namespace dice {
namespace hfe {

// Of the renderer's events, category 11. Its data is an empty SightDot, which the game fills in.
const unsigned int kSightDotEvent = 41;

struct SightDot
{
    char  texture[200];                     // a file of the game; empty: there is no dot
    float across;                           // radians, from one edge of the picture to the other
    float red, green, blue;                 // it shines: no light of the level falls on it
    float wide, high;                       // half of the glass, metres
    bool  round;
    Mat4  glass;                            // in the world: its middle, and the way the sight looks along the third axis
};

namespace sightdot {

// The ways from the eye to the corners of the picture, which lies on the glass. False when the eye does not look through that. It fades at
// the edge: `strength`, 0 to 1. Code/Tests/sight_dot.cpp.
bool seen(const SightDot& dot, const Vec3& eye, Vec3 (&corners)[4], float& strength);

} // namespace sightdot
} // namespace hfe
} // namespace dice

#endif // RENDMISC_SIGHTDOT_H
