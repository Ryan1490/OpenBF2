// [CHOSEN, not recovered] docs/navmesh.md: aiSettings.showNavmesh. Draws the mesh of one body around the player of this machine.

#ifndef AI_AIDLL_AI_NAVMESH_NAVMESHVIEW_H
#define AI_AIDLL_AI_NAVMESH_NAVMESHVIEW_H

#include <vector>

#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {

class NavmeshStore;

class NavmeshView
{
public:
    NavmeshView() : m_version(0), m_distance(0.0f), m_store(0) {}

    void draw(const NavmeshStore& store, unsigned int version, const Vec3& eye, float distance);

private:
    void gather(const NavmeshStore& store, const Vec3& eye, float distance);

    unsigned int m_version;
    float m_distance;
    const NavmeshStore* m_store;
    Vec3 m_eye;
    std::vector<Vec3> m_corners;
    std::vector<unsigned int> m_colours;
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
