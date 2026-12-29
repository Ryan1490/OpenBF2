// [CHOSEN, not recovered] docs/lamps.md. What light comes from all sides at some twenty thousand places about the camera, worked out by the graphics card: how much of the sky reaches them past the
// walls, and what comes back from what the sun, the sky and the lamps light. Surfaces read it from two pictures.
#ifndef GEOM_LAMPS_PROBES_H
#define GEOM_LAMPS_PROBES_H

#include "../../Math/Vec3.h"
#include <string>

struct IDirect3DBaseTexture9;
struct IDirect3DVertexBuffer9;

namespace dice {
namespace hfe {
namespace geom {
namespace lamps {
namespace probes {

enum { Grids = 3 };

// Works at some of them. The lamps as the surfaces have them (0: none): their steady light comes back from walls as well. False: there are none to read.
bool frame(const Vec3& eye, float seconds, IDirect3DVertexBuffer9* lamps, IDirect3DVertexBuffer9* cells, IDirect3DVertexBuffer9* walls);
const float (&grids())[Grids][4];           // the first probe of each in whole steps, and metres of a step
IDirect3DBaseTexture9* light();
IDirect3DBaseTexture9* far_();
std::string state();

void forgetLevel();
void releaseDeviceObjects();

} // namespace probes
} // namespace lamps
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_LAMPS_PROBES_H
