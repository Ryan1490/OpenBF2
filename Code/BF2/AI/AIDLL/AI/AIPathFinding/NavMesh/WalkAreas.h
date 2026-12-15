// [CHOSEN, not recovered] docs/retail-fixes.md: Bots use boats to cross water.
// Plain graph work, tested by Code/Tests/water_rules.cpp.
#ifndef AI_AIDLL_AI_AIPATHFINDING_NAVMESH_WALKAREAS_H
#define AI_AIDLL_AI_AIPATHFINDING_NAVMESH_WALKAREAS_H

#include <vector>

namespace dice {
namespace hfe {
namespace ai {
namespace walk {

const unsigned int kNoArea = 0xFFFFFFFFu;

// Numbers the parts of a navigation mesh that are joined without swimming: areas[polygon], kNoArea for
// a polygon that cannot be walked. `edges(polygon)` is how many sides it has, `neighbour(polygon, side)`
// the polygon there or 0xFFFFFFFF.
template<class Walkable, class Edges, class Neighbour>
void number(std::vector<unsigned int>& areas, unsigned int polygons, Walkable walkable, Edges edges, Neighbour neighbour)
{
    areas.assign(polygons, kNoArea);
    std::vector<unsigned int> open;
    unsigned int area = 0;
    for (unsigned int first = 0; first < polygons; ++first)
    {
        if (areas[first] != kNoArea || !walkable(first))
            continue;
        areas[first] = area;
        open.push_back(first);
        while (!open.empty())
        {
            const unsigned int polygon = open.back();
            open.pop_back();
            for (unsigned int side = 0; side < edges(polygon); ++side)
            {
                const unsigned int next = neighbour(polygon, side);
                if (next < polygons && areas[next] == kNoArea && walkable(next))
                {
                    areas[next] = area;
                    open.push_back(next);
                }
            }
        }
        ++area;
    }
}

} // namespace walk
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIPATHFINDING_NAVMESH_WALKAREAS_H
