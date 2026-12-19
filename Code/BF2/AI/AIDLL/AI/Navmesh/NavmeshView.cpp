// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshView.h"

#include <algorithm>
#include <cmath>

#include "../../../../External/recastnavigation/Detour/Include/DetourNavMeshQuery.h"
#include "../../../AIInterface/BFKnowledge/DebugRenderer.h"
#include "../Main/CommonSingletonServer.h"
#include "NavmeshStore.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

const float kAbove = 0.08f;                     // metres over the floor
const std::size_t kBatch = 3 * 8192;            // corners the engine draws in one go

// Green where the bots go from flag to flag, another colour for each place apart, red outside the combat area.
unsigned int colourOf(const NavmeshStore& store, dtPolyRef polygon, const dtPoly& what, unsigned int rank)
{
    static const unsigned int kApart[6] = {0x00D08030u, 0x00B050C0u, 0x0050A0D0u, 0x00C0C040u, 0x00D06080u, 0x008070D0u};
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
    else if (what.getArea() == AreaBrink && zone == 0)
        colour = 0x00208028u;
    else if (zone != 0)
        colour = kApart[static_cast<unsigned int>(zone) % 6u];
    const unsigned int shade = 160u + (rank * 37u) % 96u;       // polygons side by side can be told apart
    return 0x70000000u | ((colour >> 16 & 255u) * shade >> 8) << 16 | ((colour >> 8 & 255u) * shade >> 8) << 8
         | ((colour & 255u) * shade >> 8);
}

} // namespace

void NavmeshView::gather(const NavmeshStore& store, const Vec3& eye, float distance)
{
    m_corners.clear();
    m_colours.clear();
    dtNavMeshQuery query;
    if (!store.isOpen() || dtStatusFailed(query.init(store.mesh(), 64)))
        return;
    dtQueryFilter filter;
    const float centre[3] = {eye.x, eye.y, eye.z}, extents[3] = {distance, distance, distance};
    std::vector<dtPolyRef> polygons(16384);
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
        const unsigned int colour = colourOf(store, polygons[i], *polygon, rank);
        for (int j = 0; j < detail.triCount; ++j)
        {
            const unsigned char* const corners = &tile->detailTris[(detail.triBase + j) * 4];
            for (int k = 2; k >= 0; --k)
            {
                const float* const at = corners[k] < polygon->vertCount ? &tile->verts[polygon->verts[corners[k]] * 3]
                    : &tile->detailVerts[(detail.vertBase + corners[k] - polygon->vertCount) * 3];
                const Vec3 corner = {at[0], at[1] + kAbove, at[2]};
                m_corners.push_back(corner);
            }
            m_colours.push_back(colour);
        }
    }
}

void NavmeshView::draw(const NavmeshStore& store, unsigned int version, const Vec3& eye, float distance)
{
    IDebugRenderer* const renderer = static_cast<IDebugRenderer*>(CommonSingletonServer::m_iDebugRenderer);
    if (!renderer)
        return;
    const float x = eye.x - m_eye.x, y = eye.y - m_eye.y, z = eye.z - m_eye.z;
    if (&store != m_store || version != m_version || distance != m_distance || x * x + y * y + z * z > distance * distance * 0.01f)
    {
        gather(store, eye, distance);
        m_store = &store;
        m_version = version;
        m_distance = distance;
        m_eye = eye;
    }
    for (std::size_t i = 0; i < m_corners.size(); i += kBatch)
    {
        const std::size_t end = std::min(m_corners.size(), i + kBatch);
        renderer->drawTriangle(std::vector<Vec3>(m_corners.begin() + i, m_corners.begin() + end),
                               std::vector<unsigned int>(m_colours.begin() + i / 3, m_colours.begin() + end / 3), true);
    }
}

} // namespace ai
} // namespace hfe
} // namespace dice
