// [CHOSEN, not recovered] docs/navmesh.md. The mesh of a level on disk.

#ifndef AI_AIDLL_AI_NAVMESH_NAVMESHFILE_H
#define AI_AIDLL_AI_NAVMESH_NAVMESHFILE_H

#include <string>
#include <vector>

#include "NavmeshBuilder.h"

namespace dice {
namespace hfe {
namespace ai {

// One body's mesh, fixed to the world or, later, to an object that moves.
struct NavmeshPiece
{
    unsigned int body;                  // NavmeshBody
    std::string frame;                  // the template that carries it, empty for the world
    NavmeshGrid grid;
    std::vector<NavmeshTile> tiles;     // grid.count() of them, by rows along x
};

unsigned long long navmeshHash(const void* data, std::size_t size, unsigned long long seed);

void writeNavmesh(unsigned long long key, const std::vector<NavmeshPiece>& pieces, std::vector<unsigned char>& out);
// False when the file is not for this key, or is not whole.
bool readNavmesh(unsigned long long key, const std::vector<unsigned char>& file, std::vector<NavmeshPiece>& pieces);

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
