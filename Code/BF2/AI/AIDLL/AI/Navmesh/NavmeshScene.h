// [CHOSEN, not recovered] docs/navmesh.md. What the navigation mesh is made from, laid out so that any part of it can be
// made again at any time, on any thread.

#ifndef AI_AIDLL_AI_NAVMESH_NAVMESHSCENE_H
#define AI_AIDLL_AI_NAVMESH_NAVMESHSCENE_H

#include <memory>
#include <vector>

#include "../../../AIInterface/BFKnowledge/BFNavmeshWorld.h"
#include "NavmeshContract.h"

namespace dice {
namespace hfe {
namespace ai {

struct NavmeshBox
{
    Vec3 low, high;
};

// A place nobody goes to, from the level's own file.
struct NavmeshClosure
{
    Vec3 at;
    float radius;
};

// What the running layer adds to the level. Never changed once handed out: a build in progress keeps the one it began with.
struct NavmeshAdditions
{
    std::vector<std::shared_ptr<const NavmeshShape> > shapes;
    std::vector<NavmeshSolid> solids;
    std::vector<NavmeshBox> boxes;              // one to a solid
    std::vector<NavmeshLimit> limits;           // those for the ground
    std::vector<NavmeshClosure> closures;

    // 1 inside the combat area, 0 outside, -1 without one.
    int inside(float x, float z) const;
    // Whether the limit of the combat area passes through this rectangle.
    bool crosses(float lowX, float lowZ, float highX, float highZ) const;
    bool isShut(float x, float y, float z) const;
};

NavmeshBox boxOf(const NavmeshShape& shape, const NavmeshSolid& solid);

class NavmeshScene
{
public:
    NavmeshLevel level;

    // Once, after `level` is filled. Puts the foot of each ladder on the floor it starts from.
    void index();
    // Every byte the mesh depends on.
    void pack(std::vector<unsigned char>& out) const;

    // Numbers of the solids that reach into this rectangle, in order.
    void solidsIn(float lowX, float lowZ, float highX, float highZ, std::vector<unsigned int>& out) const;
    const std::vector<NavmeshBox>& boxes() const { return m_boxes; }
    float highX() const { return level.ground.originX + (level.ground.width - 1) * level.ground.step; }
    float highZ() const { return level.ground.originZ + (level.ground.depth - 1) * level.ground.step; }
    // The ground and the water at a point of the map. The squares are cut as the engine cuts them.
    float groundAt(float x, float z) const;
    float waterAt(float x, float z) const;
    // The first floor of the scenery or of the ground under `from`, `to` when there is none down to it.
    float floorUnder(float x, float z, float from, float to) const;

private:
    int cellOf(float value, float origin, int count) const;

    int m_across, m_along;
    std::vector<NavmeshBox> m_boxes;
    std::vector<std::vector<unsigned int> > m_cells;
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
