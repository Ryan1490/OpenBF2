// [CHOSEN, not recovered] docs/lamps.md, "Soldiers and vehicles". What moves in the light of a lamp near the eye throws a shadow: how far the lamp sees past it, in a picture of its own that is
// made with each picture of the game, beside that of the walls. A lamp throws no shadow of what carries it.
#ifndef GEOM_LAMPS_MOVERS_H
#define GEOM_LAMPS_MOVERS_H

#include "../../Math/Vec3.h"
#include <string>
#include <vector>

struct IDirect3DVertexBuffer9;

namespace dice {
namespace hfe {
namespace geom {
namespace lamps {
namespace movers {

const unsigned kPictures = 8, kSide = 256;      // of each picture of the game; texels across

struct Light
{
    Vec3        place;
    float       reach, clear;                   // metres; those in which nothing counts
    const void* carrier;                        // the whole that it hangs on, 0: none
    int         picture = -1;                   // comes back: which of them, -1: nothing stands in its light
};

// The brightest first. `walls`: where the pictures go, from its number `first` of 32 bits on.
void frame(const Vec3& eye, std::vector<Light>& lights, IDirect3DVertexBuffer9* walls, unsigned first);
std::string state();

void forgetLevel();
void releaseDeviceObjects();

} // namespace movers
} // namespace lamps
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_LAMPS_MOVERS_H
