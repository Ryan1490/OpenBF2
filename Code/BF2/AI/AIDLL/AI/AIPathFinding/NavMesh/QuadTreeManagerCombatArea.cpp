// [CHOSEN, not recovered] "Bots' navigation mesh ends at the combat area" in docs/retail-fixes.md.
// From AverageAlien's fork (github.com/AverageAlien/OpenBF2, 57780727).

#include "QuadTreeManager.h"

#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

#include "QuadTree.h"
#include "../Cluster/ClusterGraph.h"
#include "../../Main/AIPathfinding.h"
#include "../../Main/CommonSingletonServer.h"
#include "../../../../AIInterface/BFKnowledge/BFGame.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

// A level may list more cost types than its cluster file was made with (Sharqi's Vehicle map adds
// LandingCraft to a file of two): their portals and costs would lie past the arrays.
bool holdsCosts(const Cluster* clusters, unsigned int count, unsigned int portals, unsigned int costs, unsigned int types)
{
    for (unsigned int i = 0; i < count; ++i)
    {
        const unsigned int own = clusters[i].m_numberOfPortals;
        if (clusters[i].m_firstPortal + types * own > portals
            || clusters[i].m_firstPortalCost + types * (own * (own - 1) / 2) > costs)
            return false;
    }
    return true;
}

} // namespace

void QuadTreeManager::blockPolygonsOutsideCombatArea(int map, const std::string& name)
{
    const char* const setting = std::getenv("OPENBF2_NAVMESH_COMBATAREA");
    if (setting && std::string(setting) == "0")
        return;
    const IAIGame* const game = static_cast<const IAIGame*>(CommonSingletonServer::m_iaiGame);
    AIPathfinding* const pathfinding = static_cast<AIPathfinding*>(IAIPathfinding::instance);
    if (!game || !pathfinding)
        return;
    for (unsigned int island = 0; island < m_quadTrees.size(); ++island)
    {
        QuadTree* const tree = m_quadTrees[island].first;
        ClusterGraph* const graph = m_quadTrees[island].second;
        unsigned int closed = 0, open = 0;
        std::set<unsigned short> clusters;
        for (unsigned int p = 0; p < tree->m_numberOfPolygons; ++p)
        {
            Polygon& polygon = tree->m_polygons[p];
            if (polygon.m_material == 0)
                continue;
            Vec3 centre = {0.0f, 0.0f, 0.0f};
            tree->getCentreOfPolygon(centre, p);
            const int inside = game->isInsideGroundCombatArea(centre);
            if (inside < 0)
                return;
            ++open;
            if (inside)
                continue;
            polygon.m_material = 0;             // what the shipped generator gives to what lies outside
            clusters.insert(polygon.cluster);
            ++closed;
        }
        std::fprintf(stderr, "[AI] %s %u: %u of %u open polygons lie outside the combat area and are closed\n",
                     name.c_str(), island, closed, open);
        if (!closed)
            continue;

        unsigned short types = 0;
        while (pathfinding->isValidClusterType(map, types)
               && holdsCosts(graph->m_clusters, graph->m_numberOfClusters, graph->m_numberOfPortals,
                             graph->m_numberOfPortalCosts, types + 1u))
            ++types;
        for (unsigned short cluster = 0; cluster < graph->m_numberOfClusters; ++cluster)
            for (unsigned short type = 0; type < types; ++type)
                for (unsigned short i = 0; i < graph->m_clusters[cluster].m_numberOfPortals; ++i)
                {
                    const unsigned int polygon = graph->getClusterPortal(cluster, type, i)->m_polygon;
                    if (polygon < tree->m_numberOfPolygons && tree->m_polygons[polygon].m_material == 0)
                        clusters.insert(cluster);
                }

        // The way through a cluster that lost a polygon is longer now, or gone.
        std::vector<float> costs;
        for (std::set<unsigned short>::const_iterator it = clusters.begin(); it != clusters.end(); ++it)
        {
            if (*it >= graph->m_numberOfClusters)
                continue;
            const unsigned short portals = graph->m_clusters[*it].m_numberOfPortals;
            for (unsigned short type = 0; type < types; ++type)
                for (unsigned short i = 0; i < portals; ++i)
                    for (unsigned short j = static_cast<unsigned short>(i + 1); j < portals; ++j)
                    {
                        const ClusterPortal* const from = graph->getClusterPortal(*it, type, i);
                        const ClusterPortal* const to = graph->getClusterPortal(*it, type, j);
                        std::set<unsigned short> allowed;
                        allowed.insert(*it);
                        allowed.insert(from->m_neighbourCluster);
                        allowed.insert(to->m_neighbourCluster);
                        costs.clear();
                        pathfinding->getPortalCost(costs, type, map, island, to->m_position, to->m_polygon,
                                                   from->m_position, from->m_polygon, allowed);
                        graph->setCostBetweenClustersPortals(*it, i, j, type, costs.empty() ? -1.0f : costs[0]);
                    }
        }
    }
}

} // namespace ai
} // namespace hfe
} // namespace dice
