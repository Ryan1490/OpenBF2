// [TEMP] [CHOSEN, not recovered] Real Heightmap tiles in a real HeightmapCluster; only the per-tile
// ray query is replaced, to record the segments the cluster walk hands each tile. No map or device.
// Production source: Physics/Heightmap.cpp
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <vector>
#define private public
#define protected public
#include "../BF2/Physics/Heightmap.h"
#include "../BF2/Physics/HeightmapCluster.h"
#undef protected
#undef private
#include "../BF2/Core/EventManager.h"
#include "../BF2/Core/System.h"

using namespace dice::hfe;
using namespace dice::hfe::world;

namespace {
int checks = 0, failures = 0;
#define CHECK(value) do { ++checks; if (!(value)) { ++failures; \
    std::fprintf(stderr, "FAIL %d: %s\n", __LINE__, #value); } } while (0)

bool near(float a, float b) { return std::fabs(a - b) < 0.05f; }

struct Segment { const void* tile; Vec3 from, to; };
std::vector<Segment> segments;

// Ends a runaway walk after eight segments by reporting a hit, so a broken edge fails the
// checks below instead of hanging the check.
struct RecordingTile : Heightmap
{
    bool intersectRayInWorldCoords(const Vec3& from, const Vec3& to, Vec3&, float&, Vec3&,
                                   unsigned char&, bool) override
    {
        segments.push_back(Segment{this, from, to});
        return segments.size() >= 8;
    }
};
} // namespace

extern "C" int bf2ClientCheckMain(int, char**)
{
    g_system = new System();
    eventManager = new EventManager();

    // A 3x3 cluster shaped like a large level: 2048 m tiles, a 1025-sample primary tile at scale 2
    // and 257-sample outer tiles at scale 8, positioned in world units as addHeightmap does.
    auto* cluster = new HeightmapCluster();      // never destroyed: the tiles are not owned
    cluster->setClusterSize(3);
    cluster->setHeightmapSize(2048);
    RecordingTile* tiles[9];
    for (int sz = -1; sz <= 1; ++sz)
        for (int sx = -1; sx <= 1; ++sx)
        {
            const bool primary = sx == 0 && sz == 0;
            RecordingTile* tile = new RecordingTile();
            tile->setSize(primary ? 1025 : 257, primary ? 1025 : 257);
            tile->setScale(primary ? Vec3{2.0f, 0.5f, 2.0f} : Vec3{8.0f, 0.5f, 8.0f});
            tile->setPos(sx * 2048, sz * 2048);
            tiles[(sx + 1) + (sz + 1) * 3] = tile;
            cluster->m_heightmaps[cluster->getGridIndex(sx, sz)] = tile;
        }
    cluster->m_primaryHeightmap = tiles[4];

    // Each edge below sits off the cluster centre, where (pos -/+ half) * scale would differ.
    IHeightmap* const corner = tiles[8];        // sector (1, 1), position (2048, 2048)
    CHECK(corner->getLowBoundaryX() == 1024.0f && corner->getHighBoundaryX() == 3072.0f);
    CHECK(corner->getLowBoundaryZ() == 1024.0f && corner->getHighBoundaryZ() == 3072.0f);
    IHeightmap* const west = tiles[3];          // sector (-1, 0), position (-2048, 0)
    CHECK(west->getLowBoundaryX() == -3072.0f && west->getHighBoundaryX() == -1024.0f);
    IHeightmap* const south = tiles[1];         // sector (0, -1), position (0, -2048)
    CHECK(south->getLowBoundaryZ() == -3072.0f && south->getHighBoundaryZ() == -1024.0f);

    // A ray from the corner tile into the primary tile crosses the shared edges x = 1024 and
    // z = 1024 and visits sectors (1, 1), (0, 1) and (0, 0), in that order.
    Vec3 hit, normal;
    float fraction = 0.0f;
    unsigned char material = 0;
    segments.clear();
    cluster->intersectRayInWorldCoords(Vec3{1500.0f, 50.0f, 1300.0f}, Vec3{500.0f, 10.0f, 900.0f},
                                       hit, fraction, normal, material, true);
    CHECK(segments.size() == 3);
    if (segments.size() == 3)
    {
        CHECK(segments[0].tile == tiles[8] && segments[1].tile == tiles[7]
              && segments[2].tile == tiles[4]);
        CHECK(near(segments[0].to.x, 1024.0f) && near(segments[0].to.z, 1109.6f));
        CHECK(near(segments[1].to.x, 810.0f) && near(segments[1].to.z, 1024.0f));
        CHECK(near(segments[2].to.x, 500.0f) && near(segments[2].to.z, 900.0f));
    }

    // The edges belong to the cluster; beyond them, and for a coordinate that is not a number, the queries
    // answer without asking a tile (BF2.exe 0x6E2110, bf2_w32ded.exe 0x696E90, ELF 0x8386990).
    const float nan = std::numeric_limits<float>::quiet_NaN();
    cluster->setSeaWaterLevel(60.0f);
    CHECK(cluster->isInsideHeightmapCluster(3072.0f, -3072.0f));
    CHECK(!cluster->isInsideHeightmapCluster(3072.5f, 0.0f) && !cluster->isInsideHeightmapCluster(0.0f, -3072.5f));
    CHECK(cluster->getWaterLevelInWorldCoords(-1500.0f, 1300.0f) == 60.0f);
    CHECK(cluster->getWaterLevelInWorldCoords(5000.0f, 0.0f) == 0.0f);
    const bool refused = !cluster->isInsideHeightmapCluster(nan, 0.0f) && !cluster->isInsideHeightmapCluster(0.0f, nan);
    CHECK(refused);
    if (refused)                                 // these tiles hold no samples to read
    {
        CHECK(cluster->getWaterLevelInWorldCoords(nan, nan) == 0.0f);
        CHECK(cluster->getHeightInWorldCoords(nan, 0.0f) == 0.0f);
        CHECK(cluster->getMaterialInWorldCoords(0.0f, nan) == 0);
        cluster->getNormalInWorldCoords(nan, nan, normal);
        CHECK(normal.x == 0.0f && normal.y == 1.0f && normal.z == 0.0f);
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    std::fflush(nullptr);
    std::_Exit(failures ? 1 : 0);
}
