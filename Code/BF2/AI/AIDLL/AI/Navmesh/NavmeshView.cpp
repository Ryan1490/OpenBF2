// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshView.h"

#include <algorithm>

#include "../../../AIInterface/BFKnowledge/DebugRenderer.h"
#include "../Main/CommonSingletonServer.h"
#include "NavmeshPaint.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

const std::size_t kBatch = 3 * 8192;            // corners the engine draws in one go

} // namespace

void NavmeshView::draw(const NavmeshStore& store, int main, unsigned int version, const Vec3& eye, float distance)
{
    IDebugRenderer* const renderer = static_cast<IDebugRenderer*>(CommonSingletonServer::m_iDebugRenderer);
    if (!renderer)
        return;
    const float x = eye.x - m_eye.x, y = eye.y - m_eye.y, z = eye.z - m_eye.z;
    if (&store != m_store || main != m_main || version != m_version || distance != m_distance
        || x * x + y * y + z * z > distance * distance * 0.01f)
    {
        paintNavmesh(store, main, eye, distance, m_corners, m_colours);
        m_store = &store;
        m_main = main;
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
