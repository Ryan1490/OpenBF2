// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshPaint.h"

#include "../../../../External/recastnavigation/Detour/Include/DetourNavMeshQuery.h"
#include "NavmeshStore.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

const float kAbove = 0.08f;                     // metres over the floor
const int kMostPolygons = 65536;

unsigned int colourOf(const NavmeshStore& store, int main, dtPolyRef polygon, const dtPoly& what, unsigned int rank)
{
    // None of them like those that say something else.
    static const unsigned int kApart[6] = {0x00B050C0u, 0x0050A0D0u, 0x00E070A0u, 0x008070D0u, 0x0030B0B0u, 0x00D040B0u};
    unsigned int colour = 0x0030B040u;
    const int zone = store.zoneOf(polygon);
    if (what.flags & FlagOutside)
        colour = 0x00C02020u;
    else if (what.getArea() == AreaSwim)
        colour = 0x002050C0u;
    else if (what.getArea() == AreaLie)
        colour = 0x00808080u;
    else if (what.getArea() == AreaCrouch)
        colour = 0x00C0B020u;
    else if (zone == main && (what.flags & (FlagDear | FlagDearer)))
        colour = 0x00D07010u;
    else if (what.getArea() == AreaBrink && zone == main)
        colour = 0x00208028u;
    else if (zone != main)
        colour = kApart[static_cast<unsigned int>(zone) % 6u];
    const unsigned int shade = 160u + (rank * 37u) % 96u;       // polygons side by side can be told apart
    return 0x70000000u | ((colour >> 16 & 255u) * shade >> 8) << 16 | ((colour >> 8 & 255u) * shade >> 8) << 8
         | ((colour & 255u) * shade >> 8);
}

} // namespace

bool paintNavmesh(const NavmeshStore& store, int main, const Vec3& around, float distance, std::vector<Vec3>& corners,
                  std::vector<unsigned int>& colours)
{
    corners.clear();
    colours.clear();
    dtNavMeshQuery query;
    if (!store.isOpen() || dtStatusFailed(query.init(store.mesh(), 64)))
        return true;
    dtQueryFilter filter;
    const float centre[3] = {around.x, around.y, around.z}, extents[3] = {distance, distance, distance};
    std::vector<dtPolyRef> polygons(kMostPolygons);
    int count = 0;
    query.queryPolygons(centre, extents, &filter, &polygons[0], &count, static_cast<int>(polygons.size()));
    for (int i = 0; i < count; ++i)
    {
        const dtMeshTile* tile = 0;
        const dtPoly* polygon = 0;
        if (dtStatusFailed(store.mesh()->getTileAndPolyByRef(polygons[i], &tile, &polygon)) || polygon->getType() != DT_POLYTYPE_GROUND)
            continue;
        const unsigned int rank = static_cast<unsigned int>(polygon - tile->polys);
        const dtPolyDetail& detail = tile->detailMeshes[rank];
        const unsigned int colour = colourOf(store, main, polygons[i], *polygon, rank);
        for (int j = 0; j < detail.triCount; ++j)
        {
            const unsigned char* const ranks = &tile->detailTris[(detail.triBase + j) * 4];
            for (int k = 2; k >= 0; --k)
            {
                const float* const at = ranks[k] < polygon->vertCount ? &tile->verts[polygon->verts[ranks[k]] * 3]
                    : &tile->detailVerts[(detail.vertBase + ranks[k] - polygon->vertCount) * 3];
                const Vec3 corner = {at[0], at[1] + kAbove, at[2]};
                corners.push_back(corner);
            }
            colours.push_back(colour);
        }
    }
    return count < kMostPolygons;
}

} // namespace ai
} // namespace hfe
} // namespace dice
