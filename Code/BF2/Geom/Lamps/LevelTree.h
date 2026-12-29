// [CHOSEN, not recovered] docs/lamps.md. What stands about the player, on the graphics card, as a tree that its programs follow lines through (FaceTree.h). The game gives the faces a few at a
// time, a thread builds the tree, and it goes to the card in parts: no picture waits for any of it.
#ifndef GEOM_LAMPS_LEVELTREE_H
#define GEOM_LAMPS_LEVELTREE_H

#include "../../Math/Vec3.h"
#include <string>

struct IDirect3DVertexBuffer9;

namespace dice {
namespace hfe {
namespace geom {
namespace lamps {
namespace leveltree {

void     frame(const Vec3& eye, bool wanted);
unsigned number();                              // of the tree that is there; another one, another number; 0: none yet
bool     covers(const Vec3& place);
// How far one sees from a place in every way, into picture `slot` of `walls` (openbf2_lampwalls.hlsl). `clear`: metres in which nothing counts; `low`: nor does the ground. False: it cannot be done.
bool     lookAround(const Vec3& place, float reach, float clear, bool low, IDirect3DVertexBuffer9* walls, unsigned slot);
IDirect3DVertexBuffer9* nodes();                // TreeNode
IDirect3DVertexBuffer9* faces();                // TreeFace
unsigned nodeCount();
std::string state();

void forgetLevel();
void releaseDeviceObjects();

} // namespace leveltree
} // namespace lamps
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_LAMPS_LEVELTREE_H
