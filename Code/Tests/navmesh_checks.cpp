// Checks of the bots' navigation mesh (docs/navmesh.md) on small scenes made here: what stops, what holds, what joins.
// Needs no game data: Code\Tests\navmesh_checks.cmd.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <thread>
#include <vector>

#include "../BF2/AI/AIDLL/AI/Navmesh/NavmeshBuilder.h"
#include "../BF2/AI/AIDLL/AI/Navmesh/NavmeshEdits.h"
#include "../BF2/AI/AIDLL/AI/Navmesh/NavmeshFile.h"
#include "../BF2/AI/AIDLL/AI/Navmesh/NavmeshJobs.h"
#include "../BF2/AI/AIDLL/AI/Navmesh/NavmeshLeaps.h"
#include "../BF2/AI/AIDLL/AI/Navmesh/NavmeshMemory.h"
#include "../BF2/AI/AIDLL/AI/Navmesh/NavmeshModel.h"
#include "../BF2/AI/AIDLL/AI/Navmesh/NavmeshOwn.h"
#include "../BF2/AI/AIDLL/AI/Navmesh/NavmeshPilot.h"
#include "../BF2/AI/AIDLL/AI/Navmesh/NavmeshScene.h"
#include "../BF2/AI/AIDLL/AI/Navmesh/NavmeshStore.h"
#include "../BF2/AI/AIDLL/AI/Navmesh/NavmeshWays.h"
#include "../BF2/External/recastnavigation/Detour/Include/DetourAlloc.h"
#include "../BF2/External/recastnavigation/Detour/Include/DetourNavMeshBuilder.h"
#include "../BF2/External/recastnavigation/Detour/Include/DetourNavMeshQuery.h"
#include "../BF2/External/recastnavigation/Recast/Include/RecastAlloc.h"
#include "../BF2/Game/NavmeshProgress.h"

using namespace dice::hfe;
using namespace dice::hfe::ai;

namespace {

int g_failures = 0, g_checks = 0;

void check(bool good, const char* what)
{
    ++g_checks;
    if (good)
        return;
    ++g_failures;
    std::printf("FAILED: %s\n", what);
}

const int kSide = 33;                       // samples 2 m apart: 64 m a side, from -32 to 32

// A level of flat ground at height 0, materials 1 (holds) and 2 (ice).
void flat(NavmeshScene& scene)
{
    NavmeshGround& ground = scene.level.ground;
    ground.width = ground.depth = kSide;
    ground.step = 2.0f;
    ground.originX = ground.originZ = -32.0f;
    ground.heights.assign(kSide * kSide, 0.0f);
    ground.materials.assign((kSide - 1) * (kSide - 1), 1);
    ground.water.assign(1, -100.0f);
    const float friction[] = {1.0f, 1.0f, 0.0f};
    scene.level.friction.assign(friction, friction + 3);
}

void face(NavmeshShape& shape, const Vec3& a, const Vec3& b, const Vec3& c, unsigned short material)
{
    const unsigned short first = static_cast<unsigned short>(shape.points.size());
    shape.points.push_back(a);
    shape.points.push_back(b);
    shape.points.push_back(c);
    for (unsigned short i = 0; i < 3; ++i)
        shape.corners.push_back(static_cast<unsigned short>(first + i));
    shape.materials.push_back(material);
}

// A flat piece whose solid side looks up, or down.
void slab(NavmeshShape& shape, float lowX, float lowZ, float highX, float highZ, float y0, float y1, bool up, unsigned short material = 1)
{
    const Vec3 a = {lowX, y0, lowZ}, b = {lowX, y0, highZ}, c = {highX, y1, highZ}, d = {highX, y1, lowZ};
    // The engine's normal is (c - b) x (b - a).
    if (up)
    {
        face(shape, a, c, b, material);
        face(shape, a, d, c, material);
    }
    else
    {
        face(shape, a, b, c, material);
        face(shape, a, c, d, material);
    }
}

void box(NavmeshShape& shape, float lowX, float lowY, float lowZ, float highX, float highY, float highZ)
{
    slab(shape, lowX, lowZ, highX, highZ, highY, highY, true);
    slab(shape, lowX, lowZ, highX, highZ, lowY, lowY, false);
    const Vec3 p[4] = {{lowX, 0, lowZ}, {highX, 0, lowZ}, {highX, 0, highZ}, {lowX, 0, highZ}};
    for (int i = 0; i < 4; ++i)
    {
        Vec3 a = p[i], b = p[(i + 1) % 4], c = b, d = a;
        a.y = b.y = lowY;
        c.y = d.y = highY;
        face(shape, a, b, c, 1);
        face(shape, a, c, d, 1);
    }
}

NavmeshSolid at(int shape, float x = 0.0f, float y = 0.0f, float z = 0.0f)
{
    NavmeshSolid solid;
    solid.object = 1;
    solid.part = 0;
    solid.soldier = solid.vehicle = shape;
    const float place[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1};
    std::memcpy(solid.place, place, sizeof(place));
    solid.name = "thing";
    return solid;
}

void add(NavmeshScene& scene, const NavmeshShape& shape)
{
    scene.level.shapes.push_back(shape);
    scene.level.solids.push_back(at(static_cast<int>(scene.level.shapes.size()) - 1));
}

std::vector<std::string> words(const std::string& line)
{
    std::vector<std::string> out;
    for (std::size_t from = 0; from < line.size();)
    {
        const std::size_t to = std::min(line.find(' ', from), line.size());
        if (to > from)
            out.push_back(line.substr(from, to - from));
        from = to + 1;
    }
    return out;
}

struct World
{
    NavmeshScene scene;
    NavmeshSettings settings;
    std::unique_ptr<NavmeshBuilder> builder;
    NavmeshAdditions additions;
    std::vector<NavmeshJoin> joins;
    std::vector<NavmeshTile> tiles[kNavmeshBodies];
    NavmeshStore stores[kNavmeshBodies];

    World() { flat(scene); }

    // One more line of the level's file.
    void edit(const char* command, const std::string& line)
    {
        NavmeshEdits edits = additions.edits ? *additions.edits : NavmeshEdits();
        std::string wrong;
        check(edits.add(command, words(line), wrong), wrong.c_str());
        additions.edits.reset(new NavmeshEdits(edits));
    }

    void build(int threads = 4)
    {
        scene.index();
        for (std::size_t i = 0; i < joins.size(); ++i)
            if (joins[i].ladder >= 0 && joins[i].ladder < static_cast<int>(scene.level.ladders.size()))
                joins[i] = joinOf(scene, joins[i].ladder);
        builder.reset(new NavmeshBuilder(scene, settings));
        for (int layer = 0; layer < kNavmeshLayers; ++layer)
        {
            const NavmeshGrid grid = builder->gridOf(layer);
            for (int body = 0; body < kNavmeshBodies; ++body)
                if (NavmeshBuilder::layerOf(body) == layer)
                    tiles[body].assign(grid.count(), NavmeshTile());
            std::vector<std::string> errors(grid.count());
            shareOut(grid.count(), threads, [&](int i)
            {
                NavmeshTile out[kNavmeshBodies];
                builder->build(layer, i % grid.across, i / grid.across, &additions, out, errors[i]);
                for (int body = 0; body < kNavmeshBodies; ++body)
                    if (NavmeshBuilder::layerOf(body) == layer)
                        tiles[body][i].swap(out[body]);
            }, std::function<void()>());
            for (std::size_t i = 0; i < errors.size(); ++i)
                check(errors[i].empty(), errors[i].c_str());
            for (int body = 0; body < kNavmeshBodies; ++body)
            {
                if (NavmeshBuilder::layerOf(body) != layer)
                    continue;
                check(stores[body].open(grid, 0.5f), "a store opens");
                for (int i = 0; i < grid.count(); ++i)
                    check(stores[body].put(i % grid.across, i / grid.across, tiles[body][i]), "a square is taken");
                if (body == BodySoldier)
                    stores[body].setJoins(joins);
                stores[body].join();
            }
        }
    }

    // The polygon under or above a point, within half a metre up and down; 0 for none.
    dtPolyRef polygon(int body, float x, float y, float z, float reach = 0.01f) const
    {
        dtNavMeshQuery query;
        query.init(stores[body].mesh(), 512);
        const float centre[3] = {x, y, z}, extents[3] = {reach, 0.5f, reach};
        dtQueryFilter filter;
        dtPolyRef found = 0;
        float nearest[3];
        query.findNearestPoly(centre, extents, &filter, &found, nearest);
        // Detour looks at the boxes of the polygons: the nearest one may be farther than that.
        return found && std::fabs(nearest[0] - x) <= reach && std::fabs(nearest[2] - z) <= reach ? found : 0;
    }
    int area(int body, float x, float y, float z) const
    {
        unsigned char area = 0;
        const dtPolyRef found = polygon(body, x, y, z);
        if (found)
            stores[body].mesh()->getPolyArea(found, &area);
        return area;
    }
    bool walks(int body, float x, float y, float z) const { return polygon(body, x, y, z) != 0; }
    bool joined(int body, const Vec3& a, const Vec3& b) const
    {
        const int from = stores[body].zoneOf(polygon(body, a.x, a.y, a.z)), to = stores[body].zoneOf(polygon(body, b.x, b.y, b.z));
        return from >= 0 && from == to;
    }
};

const Vec3 kWest = {-20.0f, 0.0f, 3.0f}, kEast = {20.0f, 0.0f, 3.0f};

// A wall across the map at x = 0, 3 m high, with a door `width` metres wide around z = 3.07.
void wall(World& world, float width)
{
    NavmeshShape shape;
    const float middle = 3.07f;
    box(shape, -0.2f, -1.0f, -40.0f, 0.2f, 3.0f, middle - width * 0.5f);
    box(shape, -0.2f, -1.0f, middle + width * 0.5f, 0.2f, 3.0f, 40.0f);
    add(world.scene, shape);
}

void openGround()
{
    World world;
    world.build();
    check(world.stores[BodySoldier].zones() == 1, "flat ground is one zone, whatever squares it is cut into");
    const float area = world.stores[BodySoldier].areaOfZone(0);
    check(area > 3900.0f && area <= 4097.0f, "flat ground is open all over");
    check(world.area(BodySoldier, 0.0f, 0.0f, 0.0f) == AreaStand, "he stands on flat ground");
    check(world.walks(BodyTank, 10.0f, 0.0f, 10.0f), "a tank drives on flat ground");
    check(!world.walks(BodyBoat, 0.0f, 0.0f, 0.0f), "no boat on dry ground");
}

void thingsInTheWay()
{
    World world;
    NavmeshShape crate;
    box(crate, -1.0f, 0.0f, -1.0f, 1.0f, 2.0f, 1.0f);
    add(world.scene, crate);
    world.build();
    check(!world.joined(BodySoldier, kWest, {0.0f, 0.0f, 0.0f}), "nobody gets into a crate");
    check(!world.walks(BodySoldier, 1.2f, 0.0f, 0.0f), "he keeps the width of his body from it");
    check(world.walks(BodySoldier, 1.6f, 0.0f, 0.0f), "and no more than that");
    check(!world.walks(BodyTank, 2.8f, 0.0f, 0.0f) && world.walks(BodyTank, 3.6f, 0.0f, 0.0f), "a tank keeps its own width");
    check(!world.joined(BodySoldier, kWest, {0.0f, 2.0f, 0.0f}), "the top of a crate is not joined to the ground");
}

// Where one looks round something: beside each corner that sticks out, on either side of it, and in no corner of a room.
void corners()
{
    World world;
    NavmeshShape house;
    box(house, -4.0f, -1.0f, -3.0f, 4.0f, 3.0f, 3.0f);
    add(world.scene, house);
    world.build();
    const NavmeshStore& store = world.stores[BodySoldier];
    std::vector<Vec3> places;
    store.corners({0.0f, 0.0f, 0.0f}, 12.0f, 2.0f, 2.0f, places);
    check(places.size() == 8, "a house has four corners, and each two sides");
    int beside[4] = {0, 0, 0, 0};
    bool close = true;
    for (std::size_t i = 0; i < places.size(); ++i)
    {
        const Vec3& at = places[i];
        const float x = std::fabs(at.x) - 4.0f, z = std::fabs(at.z) - 3.0f;
        ++beside[(at.x > 0.0f ? 1 : 0) + (at.z > 0.0f ? 2 : 0)];
        // Along one of its walls, a step from the end of it, and no further from the wall than a man is wide.
        close = close && ((x > 0.08f && x < 0.6f && z < -0.1f && z > -0.8f) || (z > 0.08f && z < 0.6f && x < -0.1f && x > -0.8f));
    }
    check(beside[0] == 2 && beside[1] == 2 && beside[2] == 2 && beside[3] == 2, "two at each corner");
    check(close, "right behind the edge of a wall");
    places.clear();
    store.corners({0.0f, 0.0f, 0.0f}, 2.0f, 2.0f, 2.0f, places);
    check(places.empty(), "none further off than asked");
    // The four walls round a yard: from inside, corners in which there is nothing to look round.
    World yard;
    const float walls[4][6] = {{-8.0f, -1.0f, -8.0f, 8.0f, 3.0f, -7.5f}, {-8.0f, -1.0f, 7.5f, 8.0f, 3.0f, 8.0f}, {-8.0f, -1.0f, -8.0f, -7.5f, 3.0f, 8.0f}, {7.5f, -1.0f, -8.0f, 8.0f, 3.0f, 8.0f}};
    for (int i = 0; i < 4; ++i)
    {
        NavmeshShape one;
        box(one, walls[i][0], walls[i][1], walls[i][2], walls[i][3], walls[i][4], walls[i][5]);
        add(yard.scene, one);
    }
    yard.build();
    yard.stores[BodySoldier].corners({0.0f, 0.0f, 0.0f}, 7.3f, 2.0f, 2.0f, places);
    check(places.empty(), "nothing to look round in the corners of a yard");
}

void doors()
{
    const struct { float width; int body; bool passes; const char* what; } cases[] = {
        {0.9f, BodySoldier, true, "a soldier passes a door of 0.9 m"},
        {0.4f, BodySoldier, false, "he does not pass one of 0.4 m"},
        {2.0f, BodyJeep, false, "a jeep does not pass 2 m"},
        {3.2f, BodyJeep, true, "a jeep passes 3.2 m"},
        {3.2f, BodyArmour, false, "an armoured car does not"},
        {4.2f, BodyArmour, true, "an armoured car passes 4.2 m"},
        {4.2f, BodyTank, false, "a tank does not"},
        {5.2f, BodyTank, true, "a tank passes 5.2 m"},
    };
    for (std::size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
    {
        World world;
        wall(world, cases[i].width);
        world.build();
        check(world.joined(cases[i].body, kWest, kEast) == cases[i].passes, cases[i].what);
    }
}

void headroom()
{
    const struct { float roof; int area; const char* what; } cases[] = {
        {3.0f, AreaStand, "he stands under a roof at 3 m"},
        {1.55f, AreaCrouch, "he crouches under one at 1.55 m"},
        {1.0f, AreaLie, "he lies under one at 1 m"},
        {0.5f, 0, "nobody goes under one at 0.5 m"},
    };
    for (std::size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
    {
        World world;
        NavmeshShape roof;
        slab(roof, -4.0f, -4.0f, 4.0f, 4.0f, cases[i].roof, cases[i].roof, false);
        add(world.scene, roof);
        world.build();
        const int area = world.area(BodySoldier, 0.0f, 0.0f, 0.0f);
        check(area == cases[i].area, cases[i].what);
    }
}

void floorsAndSlopes()
{
    // A platform 8 m long whose rise is `slope`, from the ground.
    const struct { float slope; unsigned short material; bool up, holds; const char* what; } cases[] = {
        {0.0f, 1, true, true, "a level floor holds him"},
        {0.0f, 1, false, false, "one that looks down does not: he falls through it"},
        {0.0f, 2, true, true, "a level floor of ice holds him"},
        {0.7f, 1, true, true, "a slope of 0.7 holds him"},
        {1.0f, 1, true, false, "a slope of 1 does not"},
        {0.6f, 2, true, false, "nor does a slope of ice"},
    };
    for (std::size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
    {
        World world;
        NavmeshShape ramp;
        slab(ramp, -4.0f, -4.0f, 4.0f, 4.0f, 6.0f, 6.0f + 8.0f * cases[i].slope, cases[i].up, cases[i].material);
        add(world.scene, ramp);
        world.build();
        check(world.walks(BodySoldier, 0.0f, 6.0f + 4.0f * cases[i].slope, 0.0f) == cases[i].holds, cases[i].what);
    }
    World hill;
    for (int z = 0; z < kSide; ++z)
        for (int x = 0; x < kSide; ++x)
            hill.scene.level.ground.heights[z * kSide + x] = x < 16 ? 0.0f : (x - 16) * 2.0f * (z < 16 ? 0.75f : 1.1f);
    hill.build();
    check(hill.walks(BodySoldier, 10.0f, 7.5f, -10.0f), "he climbs a hill of 0.75");
    check(hill.joined(BodySoldier, {-20.0f, 0.0f, -10.0f}, {20.0f, 15.0f, -10.0f}), "and it is joined to the plain");
    check(!hill.walks(BodySoldier, 10.0f, 11.0f, 10.0f), "not one of 1.1");
}

// Steel and ice give his feet no hold on an edge: half a kerb stops him there.
void slickKerbs()
{
    const struct { float height; unsigned short material; bool passes; const char* what; } cases[] = {
        {0.2f, 1, true, "he walks up a kerb of 0.2 m"},
        {0.08f, 2, true, "and up one of ice of 0.08 m"},
        {0.2f, 2, false, "not up one of ice of 0.2 m"},
    };
    for (std::size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
    {
        World world;
        NavmeshShape plate;
        slab(plate, -4.0f, -4.0f, 4.0f, 4.0f, cases[i].height, cases[i].height, true, cases[i].material);
        add(world.scene, plate);
        world.build();
        check(world.joined(BodySoldier, kWest, {0.0f, cases[i].height, 0.0f}) == cases[i].passes, cases[i].what);
    }
    // A plate of steel that rises from the ground: up over its low end, not over its side.
    World world;
    NavmeshShape ramp;
    slab(ramp, -4.0f, -4.0f, 4.0f, 4.0f, 0.02f, 0.82f, true, 2);
    add(world.scene, ramp);
    world.build();
    check(world.joined(BodySoldier, kWest, {2.0f, 0.62f, 0.0f}), "a ramp of steel is joined over its low end");
    check(world.walks(BodySoldier, -3.6f, 0.06f, 4.1f), "he steps over its side where that is low");
    check(!world.walks(BodySoldier, -2.0f, 0.1f, 4.1f), "he keeps off it where it is not");
}

// What holds him is the top of a thing, not what lies in it.
void buried()
{
    {
        // The floor of a house goes on into the steep bank behind it.
        World world;
        NavmeshGround& ground = world.scene.level.ground;
        for (int z = 0; z < kSide; ++z)
            for (int x = 0; x < kSide; ++x)
                ground.heights[z * kSide + x] = std::max(0.0f, std::min(12.0f, 1.5f * (ground.originX + x * ground.step)));
        NavmeshShape house;
        box(house, -6.0f, -1.0f, -6.0f, 8.0f, 0.02f, 6.0f);
        add(world.scene, house);
        world.build();
        check(world.walks(BodySoldier, -3.0f, 0.0f, 0.0f) && !world.walks(BodySoldier, 4.0f, 6.0f, 0.0f), "a floor in a steep bank does not hold him on it");
        check(!world.walks(BodyJeep, 4.0f, 6.0f, 0.0f), "nor a jeep");
    }
    for (int order = 0; order < 2; ++order)
    {
        // A steep wall that stands on a floor, whichever comes first.
        World world;
        NavmeshShape floor, steep;
        box(floor, -8.0f, -1.0f, -6.0f, 8.0f, 0.3f, 6.0f);
        slab(steep, 0.0f, -6.0f, 2.0f, 6.0f, 0.3f, 6.3f, true);
        add(world.scene, order ? floor : steep);
        add(world.scene, order ? steep : floor);
        world.build();
        check(world.walks(BodySoldier, -2.0f, 0.3f, 0.0f) && !world.walks(BodySoldier, 1.0f, 3.3f, 0.0f), "nor the floor a steep wall stands on");
    }
}

void kerbs()
{
    const struct { float height; bool joined; const char* what; } cases[] = {
        {0.2f, true, "he walks up a kerb of 0.2 m"}, {0.6f, false, "he does not walk up one of 0.6 m"}};
    for (std::size_t i = 0; i < 2; ++i)
    {
        World world;
        NavmeshShape step;
        box(step, 0.0f, -1.0f, -40.0f, 40.0f, cases[i].height, 40.0f);
        add(world.scene, step);
        world.build();
        check(world.joined(BodySoldier, kWest, {20.0f, cases[i].height, 3.0f}) == cases[i].joined, cases[i].what);
    }
    // Heights are cut into cells: wherever the two floors lie in theirs, what is too high for him stays so. 0.26 m holds him
    // in the game, time after time.
    for (int i = 0; i < 12; ++i)
    {
        const bool low = i % 2 == 0;
        const float ground = 0.5f + 0.004f * static_cast<float>(i / 2), rise = low ? 0.22f : 0.26f;
        World world;
        NavmeshShape west, east;
        box(west, -40.0f, -1.0f, -40.0f, 0.0f, ground, 40.0f);
        box(east, 0.0f, -1.0f, -40.0f, 40.0f, ground + rise, 40.0f);
        add(world.scene, west);
        add(world.scene, east);
        world.build();
        check(world.joined(BodySoldier, {-20.0f, ground, 3.0f}, {20.0f, ground + rise, 3.0f}) == low,
              low ? "a kerb of 0.22 m is within his step, however high it lies" : "one of 0.26 m is not");
    }
}

// Two floors 6 m up, and between them only what is `rise` high, with sides of ice over the hole: the door of a ship.
void sills()
{
    const struct { float rise, run, half; bool joined; const char* what; } cases[] = {
        {0.19f, 0.28f, 0.09f, true, "he steps over a bevelled sill of 0.19 m, though nothing there holds him"},
        {0.08f, 0.0f, 0.4f, true, "and over one of 0.08 m with upright sides"},
        {0.24f, 0.0f, 0.4f, false, "not over one of 0.24 m with upright sides"},
        {0.45f, 0.4f, 0.09f, false, "not over one of 0.45 m"},
        {1.5f, 1.5f, 0.09f, false, "nor does he climb a bank of ice"}};
    for (std::size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
    {
        World world;
        NavmeshShape floors;
        const float half = cases[i].half, foot = cases[i].run + half, rise = 6.0f + cases[i].rise;
        slab(floors, -10.0f, -10.0f, -foot, 10.0f, 6.0f, 6.0f, true);
        slab(floors, foot, -10.0f, 10.0f, 10.0f, 6.0f, 6.0f, true);
        slab(floors, -foot, 2.5f, -half, 3.6f, 6.0f, rise, true, 2);
        slab(floors, -half, 2.5f, half, 3.6f, rise, rise, true, 2);
        slab(floors, half, 2.5f, foot, 3.6f, rise, 6.0f, true, 2);
        add(world.scene, floors);
        world.build();
        check(world.joined(BodySoldier, {-5.0f, 6.0f, 3.0f}, {5.0f, 6.0f, 3.0f}) == cases[i].joined, cases[i].what);
    }
}

// What holds nobody is no stair: from the ground to the floor over it is one step in all.
void banks()
{
    const struct { float rise; bool soldier, jeep; const char* what; } cases[] = {
        {0.2f, true, true, "he walks up a bevelled kerb of 0.2 m, and a jeep drives up it"},
        {0.48f, false, true, "he does not get up a steep bank of 0.48 m, a jeep does"},
        {0.95f, false, false, "nor does a jeep get up one of 0.95 m"}};
    for (std::size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
    {
        World world;
        NavmeshShape pipe;
        const float rise = cases[i].rise;
        slab(pipe, -4.0f - rise / 1.7f, -20.0f, -4.0f, 20.0f, 0.0f, rise, true);
        slab(pipe, -4.0f, -20.0f, 8.0f, 20.0f, rise, rise, true);
        add(world.scene, pipe);
        world.build();
        const Vec3 top = {2.0f, rise, 0.0f};
        check(world.joined(BodySoldier, kWest, top) == cases[i].soldier && world.joined(BodyJeep, kWest, top) == cases[i].jeep,
              cases[i].what);
    }
}

// The ground climbs along the pipe as the pipe does: what counts is the ground beside him, not that further up.
void banksOnSlopes()
{
    World world;
    NavmeshGround& ground = world.scene.level.ground;
    for (int z = 0; z < kSide; ++z)
        for (int x = 0; x < kSide; ++x)
            ground.heights[z * kSide + x] = 0.4f * (ground.originX + x * ground.step);
    NavmeshShape pipe;
    slab(pipe, -12.0f, -0.3f, 12.0f, 0.0f, -4.8f, 4.8f, true);
    for (std::size_t i = 0; i < pipe.points.size(); ++i)
        pipe.points[i].y += pipe.points[i].z > -0.1f ? 0.42f : 0.0f;
    slab(pipe, -12.0f, 0.0f, 12.0f, 1.5f, -4.38f, 5.22f, true);
    add(world.scene, pipe);
    world.build();
    check(!world.joined(BodySoldier, {0.0f, 0.0f, -2.0f}, {0.0f, 0.42f, 0.8f}), "nor up a bank of 0.42 m along a slope");
}

void water()
{
    World world;
    NavmeshGround& ground = world.scene.level.ground;
    ground.water.assign(1, 0.0f);
    for (int z = 0; z < kSide; ++z)
        for (int x = 0; x < kSide; ++x)
            ground.heights[z * kSide + x] = x < 10 ? 1.0f : x < 18 ? -0.6f : -4.0f;
    world.build();
    check(world.area(BodySoldier, -8.0f, -0.6f, 0.0f) == AreaStand, "he wades through 0.6 m");
    check(world.area(BodySoldier, 20.0f, -1.0f, 0.0f) == AreaSwim, "he swims in 4 m, his feet a metre down");
    check(!world.walks(BodySoldier, 20.0f, -4.0f, 0.0f), "nobody walks on the bottom");
    World harbour;
    harbour.scene.level.ground.water.assign(1, 0.0f);
    harbour.scene.level.ground.heights.assign(kSide * kSide, -4.0f);
    NavmeshShape pier;
    box(pier, 4.0f, -5.0f, -40.0f, 12.0f, 0.4f, 40.0f);
    add(harbour.scene, pier);
    harbour.build();
    check(harbour.walks(BodyBoat, -10.0f, 0.0f, 0.0f), "a boat sails in 4 m");
    check(!harbour.joined(BodyBoat, {-10.0f, 0.0f, 0.0f}, {20.0f, 0.0f, 0.0f}), "not over a pier 0.4 m out of the water");
    check(world.stores[BodySoldier].zoneOf(world.polygon(BodySoldier, 20.0f, -1.0f, 0.0f)) < 0, "bots on foot keep out of it");
    check(world.walks(BodyJeep, -8.0f, -0.6f, 0.0f) && !world.walks(BodyJeep, 20.0f, -4.0f, 0.0f), "a jeep fords 0.6 m, not 4 m");
    check(world.walks(BodyBoat, 20.0f, 0.0f, 0.0f) && !world.walks(BodyBoat, -8.0f, 0.0f, 0.0f), "a boat needs depth");
}

void combatArea()
{
    World world;
    NavmeshLimit limit;
    const Vec2 corners[] = {{-40.0f, -40.0f}, {5.0f, -40.0f}, {5.0f, 40.0f}, {-40.0f, 40.0f}};
    limit.corners.assign(corners, corners + 4);
    limit.excludes = false;
    limit.ground = true;
    world.additions.limits.push_back(limit);
    check(world.additions.inside(0.0f, 0.0f) == 1 && world.additions.inside(10.0f, 0.0f) == 0, "inside and outside");
    check(world.additions.crosses(0.0f, 0.0f, 10.0f, 10.0f) && !world.additions.crosses(10.0f, 0.0f, 20.0f, 10.0f),
          "the limit passes through one square and not the other");
    world.build();
    unsigned short flags = 0;
    world.stores[BodySoldier].mesh()->getPolyFlags(world.polygon(BodySoldier, 5.6f, 0.0f, 0.0f), &flags);
    check(flags & FlagOutside, "the mesh is cut along the limit: outside on one side");
    world.stores[BodySoldier].mesh()->getPolyFlags(world.polygon(BodySoldier, 4.4f, 0.0f, 0.0f), &flags);
    check(flags && !(flags & FlagOutside), "inside on the other");
    check(!world.joined(BodySoldier, kWest, {7.0f, 0.0f, 3.0f}), "what is outside is in no zone");
    NavmeshStore& store = world.stores[BodySoldier];
    const dtPolyRef far = world.polygon(BodySoldier, 25.0f, 0.0f, 0.0f);
    const dtMeshTile* tile = 0;
    const dtPoly* poly = 0;
    check(far && dtStatusSucceed(store.mesh()->getTileAndPolyByRef(far, &tile, &poly)), "a polygon far outside");
    if (tile)
    {
        store.setOutside(tile->header->x, tile->header->y, true);
        store.mesh()->getPolyFlags(far, &flags);
        check(flags & FlagOutside, "a whole square is put outside");
    }
    NavmeshLimit hole = limit;
    const Vec2 inner[] = {{-12.0f, -2.0f}, {-8.0f, -2.0f}, {-8.0f, 2.0f}, {-12.0f, 2.0f}};
    hole.corners.assign(inner, inner + 4);
    hole.excludes = true;
    world.additions.limits.push_back(hole);
    check(world.additions.inside(-10.0f, 0.0f) == 0 && world.additions.inside(-20.0f, 0.0f) == 1, "an exclusion wins");
}

void whatTheLayerAdds()
{
    World world;
    world.build();
    const std::vector<NavmeshTile> before = world.tiles[BodySoldier];
    std::shared_ptr<NavmeshShape> pole(new NavmeshShape);
    box(*pole, -0.5f, 0.0f, -0.5f, 0.5f, 5.0f, 0.5f);
    world.additions.shapes.push_back(pole);
    world.additions.solids.push_back(at(0, 10.0f, 0.0f, 10.0f));
    world.additions.boxes.push_back(boxOf(*pole, world.additions.solids[0]));
    world.build();
    check(!world.walks(BodySoldier, 10.0f, 0.0f, 10.0f) && !world.walks(BodyTank, 12.0f, 0.0f, 10.0f)
              && world.walks(BodyTank, 13.0f, 0.0f, 10.0f), "a pole is gone round");
    int changed = 0;
    for (std::size_t i = 0; i < before.size(); ++i)
        changed += before[i] != world.tiles[BodySoldier][i];
    check(changed >= 1 && changed <= 4, "only the squares it stands in change");
    world.additions = NavmeshAdditions();
    world.edit("closeNavmesh", "-10/0/-10 3");
    world.build();
    check(!world.walks(BodySoldier, -10.0f, 0.0f, -10.0f) && world.walks(BodySoldier, -14.0f, 0.0f, -10.0f), "a place is shut by hand");
    world.additions = NavmeshAdditions();
    world.build();
    check(before == world.tiles[BodySoldier], "and all is as before without them");
}

void addedWays()
{
    for (int both = 0; both < 2; ++both)
    {
        World world;
        NavmeshShape step;
        box(step, 0.0f, -1.0f, -40.0f, 40.0f, 1.0f, 40.0f);
        add(world.scene, step);
        const NavmeshJoin join = {{-0.8f, 0.0f, 3.0f}, {0.8f, 1.0f, 3.0f}, CrossJump, both != 0, -1, 0.0f};
        world.joins.push_back(join);
        world.build();
        check(world.joined(BodySoldier, kWest, {20.0f, 1.0f, 3.0f}) == (both != 0), "a jump both ways joins two floors, one way does not");
        check(world.stores[BodySoldier].laid(0) == (both ? 2 : 1), "and it is laid the way it was asked for");
    }
    // Detour joins a square to the eight around it alone.
    World world;
    const NavmeshJoin near = {{-20.0f, 0.0f, 3.0f}, {-5.0f, 0.0f, 3.0f}, CrossJump, true, -1, 0.0f},
                      far = {{-20.0f, 0.0f, 3.0f}, {20.0f, 0.0f, 3.0f}, CrossJump, true, -1, 0.0f};
    world.joins.push_back(near);
    world.joins.push_back(far);
    world.build();
    check(world.stores[BodySoldier].laid(0) == 2 && world.stores[BodySoldier].laid(1) == 0, "a way longer than a square is not laid");
}

// A platform 6 m up that nothing but a ladder leads to. The ladder stands against its west side and looks east.
void platform(World& world, float top = 6.0f, float foot = 0.0f)
{
    NavmeshShape shape;
    box(shape, 0.0f, -1.0f, -6.0f, 12.0f, 6.0f, 6.0f);
    add(world.scene, shape);
    const NavmeshLadder ladder = {{-0.1f, foot, 0.0f}, {-0.1f, top, 0.0f}, {1.0f, 0.0f, 0.0f}};
    world.scene.level.ladders.push_back(ladder);
    const NavmeshJoin join = {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, CrossLadder, true, 0, 0.0f};     // build() lays it
    world.joins.push_back(join);
}

const Vec3 kGround = {-10.0f, 0.0f, 3.0f}, kUp = {8.0f, 6.0f, 3.0f};

void ladders()
{
    const struct { float top, foot; int ways; const char* what; } cases[] = {
        {6.0f, 0.0f, 2, "a ladder up to a floor is climbed both ways"},
        {7.8f, 0.0f, 1, "one that ends 1.8 m above the floor is climbed up alone: nobody reaches its top to get on"},
        {9.5f, 0.0f, 0, "one that ends 3.5 m above the floor leads nowhere"},
        {6.0f, 0.8f, 2, "a foot 0.8 m above the ground is within his reach"},
        {6.0f, 1.8f, 0, "a foot 1.8 m above the ground is not"},
    };
    for (std::size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
    {
        World world;
        platform(world, cases[i].top, cases[i].foot);
        world.build();
        const NavmeshStore& store = world.stores[BodySoldier];
        check(store.laid(0) == cases[i].ways, cases[i].what);
        check(world.joined(BodySoldier, kGround, kUp) == (cases[i].ways == 2), "both floors are of one zone when he can come back");
        const NavmeshRoom *const down = store.room(store.roomOf(world.polygon(BodySoldier, kGround.x, 0.0f, kGround.z))),
                          *const up = store.room(store.roomOf(world.polygon(BodySoldier, kUp.x, kUp.y, kUp.z)));
        check(down && up && down->floor != up->floor, "on foot alone they stay two");
    }

    // What he would come to stand on at its top is too narrow to hold a floor: the one far below it is no end of that ladder.
    for (int post = 0; post < 2; ++post)
    {
        World world;
        platform(world, 7.8f);
        NavmeshShape shape;
        box(shape, 0.55f, 6.0f, -0.1f, 0.75f, 7.5f, 0.1f);
        if (post)
            add(world.scene, shape);
        world.build();
        check(world.stores[BodySoldier].laid(0) == (post ? 0 : 1), "a ladder that leaves him on top of a post leads nowhere");
    }

    // A ladder whose mesh goes down behind a floor starts from that floor, and one under water 1.2 m under its surface.
    {
        World world;
        platform(world);
        NavmeshShape terrace;
        box(terrace, -8.0f, -1.0f, -6.0f, 0.0f, 2.0f, 6.0f);
        add(world.scene, terrace);
        world.build();
        check(std::fabs(world.scene.level.ladders[0].foot.y - 2.0f) < 1e-3f, "the foot of a ladder is the first floor under its top");
        check(std::fabs(world.scene.floorUnder(-4.0f, 0.0f, 1.5f, -3.0f)) < 1e-3f, "the ground counts, the underside of a floor does not");
        World wet;
        platform(wet, 6.0f, -20.0f);
        wet.scene.level.ground.heights.assign(wet.scene.level.ground.heights.size(), -30.0f);
        wet.scene.level.ground.water.assign(1, 2.0f);
        wet.scene.index();
        check(std::fabs(wet.scene.level.ladders[0].foot.y - 0.8f) < 1e-3f, "a ladder that stands in the sea starts 1.2 m under it");
    }

    // The square of either end made again: the way comes back with it, and goes when its floor does.
    World world;
    platform(world);
    world.build();
    NavmeshStore& store = world.stores[BodySoldier];
    const int polygons = store.polygons();
    const NavmeshGrid& grid = store.grid();
    for (int end = 0; end < 2; ++end)
    {
        // Every square he reaches from there: the ladder may stand on the border of two.
        const float x = end ? 0.65f : -0.85f, reach = 0.85f;
        const int low = static_cast<int>((x - reach - grid.originX) / grid.size), high = static_cast<int>((x + reach - grid.originX) / grid.size);
        const int near = static_cast<int>((-reach - grid.originZ) / grid.size), far = static_cast<int>((reach - grid.originZ) / grid.size);
        for (int i = 0; i < grid.count(); ++i)
            if (i % grid.across >= low && i % grid.across <= high && i / grid.across >= near && i / grid.across <= far)
                store.put(i % grid.across, i / grid.across, NavmeshTile());
        store.join();
        check(store.laid(0) == 0, "no floor at one end, no way");
        for (int i = 0; i < grid.count(); ++i)
            store.put(i % grid.across, i / grid.across, world.tiles[BodySoldier][i]);
        store.join();
        check(store.laid(0) == 2 && world.joined(BodySoldier, kGround, kUp), "the floor comes back, and the way with it");
    }
    check(store.polygons() == polygons, "nothing is left over");
    store.setJoins(std::vector<NavmeshJoin>());
    store.join();
    bool same = true;
    for (int i = 0; i < grid.count(); ++i)
    {
        const dtMeshTile* const tile = store.mesh()->getTileAt(i % grid.across, i / grid.across, 0);
        same = same && (!tile || !tile->header || !tile->header->offMeshConCount);
    }
    check(same && store.polygons() == polygons - 1 && !world.joined(BodySoldier, kGround, kUp), "without its ladder a square is what it was");
}

void tries()
{
    NavmeshTries tries(4), few(2);
    const auto vain = [&](int times, double time)
    {
        bool out = false;
        for (int i = 0; i < times; ++i)
            out = tries.tried(2, true, false, time);
        return out;
    };
    check(!vain(3, 10.0) && !tries.isOut(2, true), "three times in vain is nothing");
    check(vain(1, 13.0) && tries.isOut(2, true), "after the fourth a ladder is left out");
    check(!tries.isOut(2, false) && !tries.isOut(3, true), "from that end, and no other ladder");
    check(!tries.update(72.0) && tries.isOut(2, true) && tries.update(74.0) && !tries.isOut(2, true) && !tries.update(75.0),
          "a minute later it is tried again");
    check(vain(4, 80.0) && !tries.update(190.0) && tries.update(201.0), "and left out twice as long");
    check(!vain(3, 210.0) && !tries.tried(2, true, true, 211.0) && !vain(3, 212.0), "who gets onto it begins the count anew");
    check(vain(1, 213.0) && tries.update(274.0), "that somebody got onto it once does not keep it for good");
    check(vain(4, 280.0) && tries.tried(2, true, true, 281.0) && !tries.isOut(2, true) && !tries.update(900.0),
          "who was on his way gets onto it after all: it is back at once");
    check(!few.tried(0, false, false, 1.0) && !few.tried(1, false, false, 2.0) && !few.tried(0, false, true, 3.0) && !few.tried(0, false, false, 4.0),
          "an edge that held somebody once, and somebody else after another got off it");
    check(few.tried(0, false, false, 5.0) && few.isOut(0, false) && !few.isOut(1, false) && few.update(66.0) && !few.isOut(0, false),
          "two running, and it is left out for a minute");
}

// Work that finds no memory left fails by itself: the rest is done, and the game goes on.
void jobs()
{
    std::vector<int> did(100, 0);
    const int failed = shareOut(100, 4, [&](int i)
    {
        if (i % 10 == 3)
            throw std::bad_alloc();
        did[i] = 1;
    }, std::function<void()>());
    check(failed == 10 && std::count(did.begin(), did.end(), 1) == 90, "what finds no memory fails by itself");
    check(shareOut(0, 4, [](int) {}, std::function<void()>()) == 0, "nothing to do is done");

    NavmeshWorker worker;
    std::vector<int> order;
    unsigned int last = 0;
    for (int i = 0; i < 20; ++i)
        last = worker.post([&order, i]
        {
            if (i == 5)
                throw std::bad_alloc();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            order.push_back(i);
        });
    worker.wait(last);
    check(order.size() == 19 && order.back() == 19 && std::is_sorted(order.begin(), order.end()),
          "who waits for a job finds it done, and those before it");
    worker.wait(1);
    const unsigned int dropped = worker.post([] { std::this_thread::sleep_for(std::chrono::milliseconds(5)); });
    worker.stop();
    worker.wait(dropped);
    worker.wait(worker.post([&order] { order.push_back(20); }));
    check(order.back() == 20, "one that was stopped waits for nothing, and starts again");
}

// Threads that make squares at once each have their memory, and it is used again. Elsewhere Recast goes on with the heap.
void arenas()
{
    NavmeshMemory memory;
    std::atomic<int> wrong(0);
    shareOut(200, 16, [&](int i)
    {
        const NavmeshMemory::Use use(memory);
        unsigned char* blocks[40];
        for (int j = 0; j < 40; ++j)
        {
            blocks[j] = static_cast<unsigned char*>(rcAlloc(1000 + j * 700, RC_ALLOC_TEMP));
            std::memset(blocks[j], i + j, 1000 + j * 700);
        }
        {
            const NavmeshMemory::Use inner(memory);
            void* const other = rcAlloc(5000, RC_ALLOC_TEMP);
            std::memset(other, 0xFF, 5000);
            rcFree(other);
        }
        for (int j = 39; j >= 0; --j)
        {
            for (int k = 0; k < 1000 + j * 700; ++k)
                wrong += blocks[j][k] != static_cast<unsigned char>(i + j);
            rcFree(blocks[j]);
        }
    }, std::function<void()>());
    check(!wrong, "no thread writes into the memory of another");
    memory.rest();
    void* const block = rcAlloc(100, RC_ALLOC_PERM);
    std::memset(block, 1, 100);
    rcFree(block);
    NavmeshArena arena;
    void *const first = arena.take(100), *const second = arena.take(8u << 20);
    check(first && second && !arena.isEmpty(), "a block larger than a slab has its own");
    arena.give(first);
    check(!arena.isEmpty(), "as long as one is out it is not empty");
    arena.give(second);
    check(arena.isEmpty() && arena.take(100) == first, "then it is, and begins again");
}

int s_left;                                     // blocks until there is no memory left, below zero for any number

void* scarce(std::size_t size, rcAllocHint)
{
    if (!s_left--)
        throw std::bad_alloc();
    void* const block = std::malloc(size);
    std::memset(block, 0xCD, size);
    return block;
}

void giveBack(void* block) { std::free(block); }

// Whatever Recast is about when the memory runs out, that square fails by itself.
void noMemory()
{
    World world;
    wall(world, 1.2f);
    world.build();
    const NavmeshGrid grid = world.builder->gridOf(LayerSoldier);
    const int x = static_cast<int>(-grid.originX / grid.size), z = static_cast<int>((3.0f - grid.originZ) / grid.size);
    NavmeshTile out[kNavmeshBodies];
    std::string error;
    rcAllocSetCustom(&scarce, &giveBack);
    s_left = -1;
    check(world.builder->build(LayerSoldier, x, z, 0, out, error), "a square with a door in it");
    const int taken = -1 - s_left;
    int failed = 0;
    for (int i = 0; i < taken; ++i)
    {
        s_left = i;
        error.clear();
        failed += !world.builder->build(LayerSoldier, x, z, 0, out, error) && error == "no memory left";
    }
    check(taken > 50 && failed == taken, "no memory left, at whatever moment: the square is not made, and nothing else happens");
    s_left = -1;
    check(world.builder->build(LayerSoldier, x, z, 0, out, error) && out[BodySoldier] == world.tiles[BodySoldier][z * grid.across + x],
          "with memory again it is what it was");
    rcAllocSetCustom(0, 0);

    // Detour does not always look whether it got any.
    bool throws = false;
    try
    {
        dtFree(dtAlloc(~static_cast<std::size_t>(0) / 2, DT_ALLOC_TEMP));
    }
    catch (const std::bad_alloc&)
    {
        throws = true;
    }
    check(throws, "its allocator says so itself");
    dtAllocSetCustom([](std::size_t size, dtAllocHint) -> void*
    {
        if (!s_left--)
            throw std::bad_alloc();
        return std::malloc(size);
    }, &giveBack);
    int opened = 0, searches = 0;
    for (int i = 0; i < 30; ++i)
    {
        NavmeshStore store;
        NavmeshWays ways;
        std::vector<WayPoint> way;
        s_left = i;
        try
        {
            opened += store.open(world.stores[BodySoldier].grid(), 0.5f);
            ways.open(world.stores[BodySoldier], BodySoldier, world.builder->radiusOf(BodySoldier), 0, 16);
            ++searches;
        }
        catch (const std::bad_alloc&) {}
        s_left = -1;
        check(store.open(world.stores[BodySoldier].grid(), 0.5f) && store.put(x, z, out[BodySoldier]), "with memory again a mesh opens");
        ways.open(world.stores[BodySoldier], BodySoldier, world.builder->radiusOf(BodySoldier), 0, 16);
        ways.ask(1, {0.0f, 0.0f, 3.0f}, {0.0f, 0.0f, -3.0f}, way);
    }
    check(opened > searches && searches > 0 && opened < 30, "less and less of it: nothing happens but that");
    dtAllocSetCustom(0, 0);
}

// Asks, frame after frame, until there is an answer.
bool goes(NavmeshWays& ways, const Vec3& from, const Vec3& to, std::vector<WayPoint>& way, int* frames = 0, unsigned int who = 7)
{
    way.clear();
    for (int i = 0; i < 100; ++i, ways.update())
    {
        const NavmeshWays::Answer answer = ways.ask(who, from, to, way);
        if (answer == NavmeshWays::Searching)
            continue;
        if (frames)
            *frames = i;
        return answer == NavmeshWays::Found;
    }
    check(false, "an answer comes");
    return false;
}

float away(const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z)); }

float length(const std::vector<WayPoint>& way)
{
    float metres = 0.0f;
    for (std::size_t i = 1; i < way.size(); ++i)
        metres += away(way[i - 1].at, way[i].at);
    return metres;
}

// Every leg he walks lies on the mesh from one end to the other.
bool isWalked(const NavmeshWays& ways, const std::vector<WayPoint>& way)
{
    for (std::size_t i = 1; i < way.size(); ++i)
    {
        NavmeshSpot from, end;
        if (way[i].crossing == CrossWalk && (!ways.under(way[i - 1].at, from) || !ways.straight(from, way[i].at, false, end)))
            return false;
    }
    return !way.empty();
}

// The numbers of the ladders on a way, one after the other.
std::string climbed(const std::vector<WayPoint>& way)
{
    std::string numbers;
    for (std::size_t i = 0; i < way.size(); ++i)
        if (way[i].crossing == CrossLadder)
            numbers += static_cast<char>('0' + way[i].by);
    return numbers;
}

// Where a step aside takes him down, he keeps away from it.
void brinks()
{
    const struct { float run, drop; bool rail; int area; const char* what; } cases[] = {
        {0.0f, 6.0f, false, AreaBrink, "the edge of a roof"},
        {5.0f, 6.0f, false, AreaBrink, "the top of a bank too steep to stand on"},
        {0.0f, 6.0f, true, AreaStand, "behind a rail it is ground like any other"},
        {10.0f, 6.0f, false, AreaStand, "and so it is above a slope he walks down"},
        {0.0f, 0.4f, false, AreaStand, "and on a low step"}};
    for (std::size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
    {
        World world;
        NavmeshShape shape;
        const float low = 6.0f - cases[i].drop;
        slab(shape, -20.0f, -20.0f, 0.0f, 20.0f, 6.0f, 6.0f, true);
        if (cases[i].run > 0.0f)
            slab(shape, 0.0f, -20.0f, cases[i].run, 20.0f, 6.0f, low, true);
        if (low > 0.0f)
            slab(shape, cases[i].run, -20.0f, 20.0f, 20.0f, low, low, true);
        if (cases[i].rail)
            box(shape, -0.05f, 6.9f, -20.0f, 0.05f, 7.0f, 20.0f);
        add(world.scene, shape);
        world.build();
        bool good = true;
        for (float z = -15.0f; z < 16.0f; z += 0.5f)
            good = good && world.area(BodySoldier, -0.5f, 6.0f, z) == cases[i].area && world.area(BodySoldier, -1.5f, 6.0f, z) == AreaStand;
        check(good, cases[i].what);
    }
    const struct { float slope, drop; int area; const char* what; } banks[] = {
        {0.85f, 8.0f, AreaBrink, "above ground that is only just too steep he would slide all the way down"},
        {0.75f, 8.0f, AreaStand, "he walks down where it holds him"},
        {0.85f, 1.0f, AreaStand, "and is soon at the foot of a low bank"}};
    for (std::size_t i = 0; i < sizeof(banks) / sizeof(banks[0]); ++i)
    {
        World world;
        for (int z = 0; z < kSide; ++z)
            for (int x = 0; x < kSide; ++x)
                world.scene.level.ground.heights[z * kSide + x] = 10.0f - std::min(banks[i].drop, std::max(0.0f, (x - 16) * 2.0f * banks[i].slope));
        world.build();
        bool good = true;
        for (float z = -15.0f; z < 16.0f; z += 0.5f)
            good = good && world.area(BodySoldier, -0.5f, 10.0f, z) == banks[i].area && world.area(BodySoldier, -1.5f, 10.0f, z) == AreaStand;
        check(good, banks[i].what);
    }
    {
        World world;
        NavmeshShape roof;                              // with a pit in it, and a board to the next one
        slab(roof, -20.0f, -20.0f, -2.0f, 20.0f, 6.0f, 6.0f, true);
        slab(roof, 2.0f, -20.0f, 10.0f, 20.0f, 6.0f, 6.0f, true);
        slab(roof, -2.0f, -20.0f, 2.0f, -2.0f, 6.0f, 6.0f, true);
        slab(roof, 10.0f, -0.5f, 14.0f, 0.5f, 6.0f, 6.0f, true);
        slab(roof, 14.0f, -8.0f, 22.0f, 8.0f, 6.0f, 6.0f, true);
        add(world.scene, roof);
        world.build();
        NavmeshWays ways;
        ways.open(world.stores[BodySoldier], BodySoldier, 0.3f, 0, 16);
        std::vector<WayPoint> way;
        check(goes(ways, {-6.0f, 6.0f, 2.0f}, {6.0f, 6.0f, 2.0f}, way) && isWalked(ways, way), "he goes round a pit");
        float least = 100.0f;
        for (std::size_t i = 1; i < way.size(); ++i)
            for (int part = 0; part <= 20; ++part)
            {
                const float share = part / 20.0f, x = way[i - 1].at.x + (way[i].at.x - way[i - 1].at.x) * share,
                            z = way[i - 1].at.z + (way[i].at.z - way[i - 1].at.z) * share;
                least = std::min(least, std::max(std::fabs(x) - 2.0f, -2.0f - z));
            }
        check(least > 0.6f, "and not along its edge");
        check(goes(ways, {6.0f, 6.0f, 0.0f}, {18.0f, 6.0f, 0.0f}, way) && isWalked(ways, way), "over a narrow board he goes all the same");
        bool careful = false;
        for (std::size_t i = 1; i < way.size(); ++i)
            careful = careful || way[i].posture == PostureEdge;
        check(careful, "and knows that he is on it");
        NavmeshSpot from, end;
        check(ways.under({-6.0f, 6.0f, 2.0f}, from) && !ways.straight(from, {-2.4f, 6.0f, 2.0f}, true, end) && end.at.x < -2.6f,
              "he takes no short cut along an edge");
        check(ways.straight(from, {-2.4f, 6.0f, 2.0f}, false, end), "though he could");
    }
}

// Steel and ice that slope hold him, and carry him aside all the same: the foot of a heap of sandbags is like that.
void slickSlopes()
{
    const struct { float slope; unsigned short material; int area; const char* what; } cases[] = {
        {0.37f, 1, AreaStand, "a plate that slopes is ground like any other"},
        {0.37f, 2, AreaBrink, "one of steel is not"},
        {0.0f, 2, AreaStand, "unless it is level"},
    };
    for (std::size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
    {
        World world;
        NavmeshShape plate;
        slab(plate, -4.0f, -4.0f, 4.0f, 4.0f, 6.0f, 6.0f + 8.0f * cases[i].slope, true, cases[i].material);
        add(world.scene, plate);
        world.build();
        check(world.area(BodySoldier, 0.0f, 6.0f + 4.0f * cases[i].slope, 0.0f) == cases[i].area, cases[i].what);
    }
    World world;
    NavmeshShape heap;
    box(heap, -40.0f, -1.0f, -2.0f, 0.0f, 1.1f, 2.0f);
    slab(heap, 0.0f, -2.0f, 0.6f, 2.0f, 0.22f, 0.0f, true, 2);
    add(world.scene, heap);
    world.build();
    check(world.joined(BodySoldier, {-6.0f, 0.0f, -4.0f}, {0.45f, 0.06f, 0.0f}), "he gets onto the foot of a heap of sandbags");
    NavmeshWays ways;
    ways.open(world.stores[BodySoldier], BodySoldier, 0.3f, 0, 16);
    std::vector<WayPoint> way;
    check(goes(ways, {-6.0f, 0.0f, -4.0f}, {-6.0f, 0.0f, 4.0f}, way) && isWalked(ways, way), "he goes round the heap");
    float least = 100.0f;
    for (std::size_t i = 1; i < way.size(); ++i)
        for (int part = 0; part <= 50; ++part)
        {
            const float share = part / 50.0f, x = way[i - 1].at.x + (way[i].at.x - way[i - 1].at.x) * share,
                        z = way[i - 1].at.z + (way[i].at.z - way[i - 1].at.z) * share;
            least = std::fabs(z) < 2.0f ? std::min(least, x) : least;
        }
    check(least > 0.7f, "and round its foot");
}

void ways()
{
    std::vector<WayPoint> way;
    {
        World world;
        world.build();
        NavmeshWays ways;
        ways.open(world.stores[BodySoldier], BodySoldier, 0.3f, 0, 16);
        int frames = 0;
        check(goes(ways, kWest, kEast, way, &frames) && way.size() == 2 && away(way[0].at, kWest) < 0.1f && away(way[1].at, kEast) < 0.1f,
              "over open ground he goes straight there");
        check(frames == 2, "and is told so two frames later");
        NavmeshSpot from, end;
        check(ways.under(kWest, from) && ways.straight(from, kEast, true, end) && away(end.at, kEast) < 0.1f, "nothing stops a straight line there");
        check(ways.stats.asked == 1 && ways.stats.found == 1, "it counts what it is asked");
    }
    {
        World world;
        NavmeshShape crate;
        box(crate, -2.03f, -1.0f, 0.03f, 2.03f, 2.0f, 6.53f);
        add(world.scene, crate);
        world.build();
        NavmeshWays ways;
        ways.open(world.stores[BodySoldier], BodySoldier, 0.3f, 0, 16);
        check(goes(ways, kWest, kEast, way) && way.size() > 2 && isWalked(ways, way), "round a crate by its corners");
        check(length(way) < 41.5f, "by the short way");
        float least = 100.0f, widest = 0.0f;
        for (std::size_t i = 0; i < way.size(); ++i)
        {
            least = std::min(least, std::max(std::max(std::fabs(way[i].at.x) - 2.03f, 0.03f - way[i].at.z), way[i].at.z - 6.53f));
            widest = std::max(widest, std::max(0.03f - way[i].at.z, way[i].at.z - 6.53f));
        }
        check(least > 0.25f && widest > 0.4f, "never nearer than he is wide, and wider where he turns");
        NavmeshSpot from, end;
        check(ways.under(kWest, from) && !ways.straight(from, kEast, true, end) && end.at.x < -2.2f && end.at.x > -2.6f,
              "a straight line ends at it");
        const Vec3 top = {0.0f, 2.0f, 3.0f};
        check(goes(ways, top, kEast, way) && way.size() > 2 && way[1].crossing == CrossFall && way[1].at.y < 0.3f, "from the top of it he steps down");
        check(!goes(ways, kWest, {0.0f, 12.0f, 3.0f}, way), "nowhere near the mesh there is no way");
    }
    {
        World world;
        wall(world, 1.0f);
        world.build();
        NavmeshWays ways;
        ways.open(world.stores[BodySoldier], BodySoldier, 0.3f, 0, 16);
        const Vec3 from = {-6.0f, 0.0f, 20.0f}, to = {6.0f, 0.0f, 20.0f};
        check(goes(ways, from, to, way) && isWalked(ways, way), "through the door");
        bool through = false;
        for (std::size_t i = 1; i < way.size(); ++i)
            through = through || (way[i - 1].at.x <= 0.0f && way[i].at.x >= 0.0f && std::fabs(way[i].at.z - 3.07f) < 1.0f);
        check(through, "and nowhere else");
    }
    {
        World world;
        NavmeshShape low;
        box(low, -2.0f, 1.5f, -40.0f, 2.0f, 4.0f, 40.0f);
        add(world.scene, low);
        world.build();
        NavmeshWays ways;
        ways.open(world.stores[BodySoldier], BodySoldier, 0.3f, 0, 16);
        bool ducks = false, rises = false;
        check(goes(ways, kWest, kEast, way) && isWalked(ways, way), "under a low roof");
        for (std::size_t i = 1; i < way.size(); ++i)
        {
            ducks = ducks || (way[i].posture == PostureCrouch && way[i].at.x > 0.0f);
            rises = rises || (way[i].posture == PostureStand && away(way[i].at, kEast) < 0.1f);
        }
        check(ducks && rises, "he ducks there and stands up behind it");
        NavmeshSpot from, end;
        check(ways.under(kWest, from) && !ways.straight(from, kEast, true, end) && end.at.x < -1.5f, "upright he gets to its edge");
        check(ways.straight(from, kEast, false, end), "ducking he gets through");
    }
    {
        World world;
        platform(world);
        world.build();
        NavmeshWays ways;
        ways.open(world.stores[BodySoldier], BodySoldier, 0.3f, 0, 16);
        for (int down = 0; down < 2; ++down)
        {
            int climbs = 0;
            check(goes(ways, down ? kUp : kGround, down ? kGround : kUp, way) && isWalked(ways, way), "up a ladder, and down");
            for (std::size_t i = 1; i < way.size(); ++i)
                if (way[i].crossing == CrossLadder)
                    climbs += way[i].by == 0 && std::fabs(way[i].at.y - (down ? 0.0f : 6.0f)) < 0.1f
                        && std::fabs(way[i - 1].at.y - (down ? 6.0f : 0.0f)) < 0.1f;
            check(climbs == 1, "its number says which, its ends where he gets on and off");
        }
        world.stores[BodySoldier].setJoins(std::vector<NavmeshJoin>());
        ways.rest();
        world.stores[BodySoldier].join();
        ways.changed();
        check(!goes(ways, kGround, kUp, way), "without it there is no way up");
    }
    {
        // To the millimetre where a ladder starts; and one that starts where another ends.
        World world;
        platform(world);
        NavmeshShape second;
        box(second, 2.0f, 6.0f, -6.0f, 12.0f, 12.0f, 6.0f);
        add(world.scene, second);
        const NavmeshJoin on = {{0.65f, 6.0f, 0.0f}, {3.0f, 12.0f, 0.0f}, CrossLadder, true, 1, 0.0f};
        world.joins.push_back(on);
        world.build();
        NavmeshWays ways;
        ways.open(world.stores[BodySoldier], BodySoldier, 0.3f, 0, 16);
        const Vec3 foot = {-0.85f, 0.0f, 0.0f}, top = {0.65f, 6.0f, 0.0f}, roof = {8.0f, 12.0f, 3.0f};
        check(goes(ways, foot, top, way) && climbed(way) == "0", "from right under a ladder he climbs it");
        check(goes(ways, top, foot, way) && climbed(way) == "0", "from right over it he climbs down, and does not step off");
        check(goes(ways, kGround, roof, way) && climbed(way) == "01", "one ladder after the other");
        check(goes(ways, roof, kGround, way) && climbed(way) == "10", "and back");
    }
    {
        World world;
        platform(world, 6.0f, -20.0f);
        world.scene.level.ground.heights.assign(world.scene.level.ground.heights.size(), -30.0f);
        world.scene.level.ground.water.assign(1, 2.0f);
        world.build();
        check(world.stores[BodySoldier].laid(0) == 2, "a ladder out of the water is climbed both ways");
        NavmeshWays ways;
        ways.open(world.stores[BodySoldier], BodySoldier, 0.3f, 0, 16);
        const Vec3 afloat = {-10.0f, 1.0f, 3.0f};
        check(goes(ways, afloat, kUp, way) && climbed(way) == "0", "who fell in gets out by it");
        check(goes(ways, kUp, afloat, way) && climbed(way) == "0" && way.back().crossing == CrossSwim, "who wants to a boat gets in by it");
    }
    {
        World world;
        world.additions.limits.push_back(NavmeshLimit());
        NavmeshLimit& limit = world.additions.limits.back();
        limit.excludes = false;
        limit.ground = true;
        const Vec2 corners[4] = {{0.0f, -40.0f}, {40.0f, -40.0f}, {40.0f, 40.0f}, {0.0f, 40.0f}};
        limit.corners.assign(corners, corners + 4);
        world.build();
        const NavmeshGrid& grid = world.stores[BodySoldier].grid();
        for (int i = 0; i < grid.count(); ++i)
        {
            const float lowX = grid.originX + i % grid.across * grid.size, lowZ = grid.originZ + i / grid.across * grid.size;
            if (!world.additions.crosses(lowX, lowZ, lowX + grid.size, lowZ + grid.size)
                && world.additions.inside(lowX + grid.size * 0.5f, lowZ + grid.size * 0.5f) == 0)
                world.stores[BodySoldier].setOutside(i % grid.across, i / grid.across, true);
        }
        world.stores[BodySoldier].join();
        NavmeshWays ways;
        ways.open(world.stores[BodySoldier], BodySoldier, 0.3f, 0, 16);
        check(goes(ways, kWest, kEast, way) && length(way) < 42.0f, "from outside the combat area he finds back");
        check(!goes(ways, kEast, kWest, way), "and nobody is led out of it");
    }
    {
        // Two score of crates, and a hundred ways between them: as many threads as you like, the same answers on the same frame.
        World world;
        for (int i = 0; i < 40; ++i)
        {
            const float x = -27.0f + (i * 37 % 52), z = -27.0f + (i * 53 % 52);
            NavmeshShape crate;
            box(crate, x, -1.0f, z, x + 1.0f + i % 3, 1.5f, z + 1.0f + i % 4);
            add(world.scene, crate);
        }
        world.build();
        {
            // Who is refused asks again at once, and gets the same answer for nothing; from somewhere else, or after a change, not.
            NavmeshWays ways;
            ways.open(world.stores[BodySoldier], BodySoldier, 0.3f, 0, 8);
            const Vec3 nowhere = {0.0f, 30.0f, 0.0f};
            int frames[2] = {-1, -2};
            ways.stats = NavmeshWaysStats();
            const bool first = goes(ways, kWest, nowhere, way, &frames[0]) || ways.stats.repeated;
            const bool second = goes(ways, kWest, nowhere, way, &frames[1]);
            check(!first && !second && frames[0] == frames[1] && ways.stats.repeated == 1, "a refusal holds for a moment");
            for (int i = 0; i < 70; ++i)
                ways.update();
            goes(ways, kWest, nowhere, way);
            check(ways.stats.repeated == 1, "and no longer");
            goes(ways, kEast, nowhere, way);
            check(ways.stats.repeated == 1, "not from elsewhere");
            ways.rest();
            ways.changed();
            goes(ways, kEast, nowhere, way);
            check(ways.stats.repeated == 1, "nor on a mesh that has changed");
        }
        std::vector<std::vector<WayPoint> > answers[3];
        std::vector<int> when[3];
        const int threads[3] = {0, 1, 4};
        for (int run = 0; run < 3; ++run)
        {
            NavmeshWays ways;
            ways.open(world.stores[BodySoldier], BodySoldier, 0.3f, threads[run], 8);
            answers[run].resize(100);
            when[run].assign(100, -1);
            int left = 100;
            for (int frame = 0; left && frame < 200; ++frame, ways.update())
                for (unsigned int i = 0; i < 100; ++i)
                {
                    if (when[run][i] >= 0)
                        continue;
                    const Vec3 from = {-30.0f, 0.0f, -30.0f + i * 0.6f}, to = {30.0f, 0.0f, 30.0f - i * 0.55f};
                    if (ways.ask(i, from, to, answers[run][i]) == NavmeshWays::Searching)
                        continue;
                    when[run][i] = frame;
                    --left;
                }
            check(!left && ways.stats.found == 100, "all of them are found");
        }
        bool same = when[0] == when[1] && when[0] == when[2];
        for (std::size_t i = 0; same && i < answers[0].size(); ++i)
            for (int run = 1; same && run < 3; ++run)
            {
                same = answers[run][i].size() == answers[0][i].size();
                for (std::size_t j = 0; same && j < answers[0][i].size(); ++j)
                    same = away(answers[run][i][j].at, answers[0][i][j].at) == 0.0f;
            }
        check(same, "the same ones, on the same frame");
    }
}

// Two banks that rise out of 5 m of water, 28 m apart where he loses his footing; or, with a quay, the west one alone.
void river(World& world, bool quay = false)
{
    NavmeshGround& ground = world.scene.level.ground;
    ground.water.assign(1, 0.0f);
    for (int z = 0; z < kSide; ++z)
        for (int x = 0; x < kSide; ++x)
        {
            const float at = ground.originX + x * ground.step;
            ground.heights[z * kSide + x] = quay && at > 0.0f ? -5.0f : std::min(1.0f, -5.0f + 0.5f * std::max(0.0f, std::fabs(at) - 6.0f));
        }
    if (!quay)
        return;
    NavmeshShape wall;
    box(wall, 10.0f, -6.0f, -40.0f, 40.0f, 1.0f, 40.0f);
    add(world.scene, wall);
}

int swum(const std::vector<WayPoint>& way)
{
    int points = 0;
    for (std::size_t i = 0; i < way.size(); ++i)
        points += way[i].crossing == CrossSwim;
    return points;
}

void swimming()
{
    const Vec3 west = {-25.0f, 1.0f, 3.0f}, east = {25.0f, 1.0f, 3.0f};
    std::vector<WayPoint> way;
    {
        World world;
        river(world);
        world.build();
        const NavmeshStore& store = world.stores[BodySoldier];
        const dtPolyRef here = world.polygon(BodySoldier, west.x, west.y, west.z), there = world.polygon(BodySoldier, east.x, east.y, east.z),
                        middle = world.polygon(BodySoldier, 0.0f, -1.0f, 3.0f);
        check(here && there && middle && store.zoneOf(here) != store.zoneOf(there), "a river parts those who walk");
        check(store.coastOf(here) >= 0 && store.coastOf(here) == store.coastOf(there) && store.coastOf(here) == store.coastOf(middle),
              "not those who swim");
        NavmeshWays ways;
        ways.open(store, BodySoldier, 0.3f, 0, 16);
        check(goes(ways, west, east, way) && swum(way) && length(way) < 55.0f && isWalked(ways, way), "without a bridge he swims across");
        bool afloat = true, ashore = way.back().crossing == CrossWalk;
        for (std::size_t i = 0; i < way.size(); ++i)
            if (way[i].crossing == CrossSwim)
                afloat = afloat && std::fabs(way[i].at.y + 1.0f) < 0.15f && std::fabs(way[i].at.x) < 14.5f;
        check(afloat && ashore, "his feet a metre under the water, and from where he finds ground he walks");
        const Vec3 middleOf = {1.0f, -1.0f, 3.0f};
        check(goes(ways, middleOf, west, way) && length(way) < 28.0f && way[1].at.x < 1.0f, "out of the middle he leaves it where he wants to go");
        check(goes(ways, middleOf, east, way) && length(way) < 28.0f && way[1].at.x > 1.0f, "on either side");
        const Vec3 boat = {0.0f, 0.2f, -10.0f}, gull = {0.0f, 4.0f, -10.0f}, beach = {-15.0f, 0.5f, 3.0f};
        check(goes(ways, west, boat, way) && away(way.back().at, boat) < 0.1f && way.back().crossing == CrossSwim, "he swims to a boat");
        check(goes(ways, middleOf, boat, way) && away(way.back().at, boat) < 0.1f, "from the water as well");
        check(!goes(ways, west, gull, way), "not to what is high above the water");
        check(goes(ways, west, beach, way) && !swum(way), "a boat on the beach he walks to");
        NavmeshSpot spot;
        check(!store.find(middleOf, 3.0f, 2.0f, 2.0f, -1, spot), "nobody is given a place in the water");
        check(!store.find(east, 1.0f, 1.0f, 1.0f, store.zoneOf(here), spot) && store.find(east, 1.0f, 1.0f, 1.0f, store.coastOf(here), spot, GroupCoast),
              "a place on the other bank is one he swims to");
        bool outside = true;
        check(ways.coastUnder(middleOf, outside) == store.coastOf(here) && !outside, "who swims is on the coast of either bank");
        check(ways.coastUnder(west, outside) == store.coastOf(here) && !outside, "as who stands on one");
        check(ways.coastUnder(gull, outside) < 0 && !outside, "high above it nobody is");
    }
    {
        World world;
        river(world);
        NavmeshShape bridge;
        box(bridge, -20.0f, 0.6f, 24.0f, 20.0f, 1.0f, 28.0f);
        add(world.scene, bridge);
        world.build();
        NavmeshWays ways;
        ways.open(world.stores[BodySoldier], BodySoldier, 0.3f, 0, 16);
        check(goes(ways, west, east, way) && !swum(way) && length(way) > 60.0f, "over a bridge he walks, be it the longer way");
    }
    {
        World world;
        river(world, true);
        world.build();
        NavmeshWays ways;
        ways.open(world.stores[BodySoldier], BodySoldier, 0.3f, 0, 16);
        check(!goes(ways, west, east, way), "nobody climbs a quay");
    }
    {
        World world;
        river(world, true);
        const NavmeshLadder ladder = {{9.9f, -2.0f, 3.0f}, {9.9f, 1.0f, 3.0f}, {1.0f, 0.0f, 0.0f}};
        world.scene.level.ladders.push_back(ladder);
        const NavmeshJoin join = {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, CrossLadder, true, 0, 0.0f};
        world.joins.push_back(join);
        world.build();
        NavmeshWays ways;
        ways.open(world.stores[BodySoldier], BodySoldier, 0.3f, 0, 16);
        check(goes(ways, west, east, way) && swum(way) && climbed(way) == "0", "where a ladder hangs on it he swims there and climbs");
        check(goes(ways, east, west, way) && swum(way) && climbed(way) == "0", "and back: down it, into the water");
    }
    {
        World world;
        river(world);
        for (int i = 0; i < 2; ++i)
        {
            const float x = i ? 3.0f : 40.0f;
            const Vec2 corners[4] = {{-x, -40.0f}, {x, -40.0f}, {x, 40.0f}, {-x, 40.0f}};
            NavmeshLimit limit;
            limit.excludes = i == 1;
            limit.ground = true;
            limit.corners.assign(corners, corners + 4);
            world.additions.limits.push_back(limit);
        }
        world.build();
        NavmeshWays ways;
        ways.open(world.stores[BodySoldier], BodySoldier, 0.3f, 0, 16);
        check(!goes(ways, west, east, way), "not through water outside the combat area");
        const Vec3 middleOf = {1.0f, -1.0f, 3.0f};
        bool outside = false;
        check(ways.coastUnder(middleOf, outside) < 0 && outside, "and who swims there is told so");
    }
}

void slopes()
{
    bool same = true;
    for (int degrees = 1; degrees < 80; ++degrees)
    {
        const float radians = 0.017453292f * degrees, cosine = std::cos(radians);
        same = same && navmeshSlope(radians) == navmeshSlope(std::acos(cosine)) && std::fabs(navmeshSlope(radians) - std::tan(radians)) < 0.0006f;
    }
    check(same, "the game and the editor come to the same slope");
    check(navmeshSlope(0.0f) == 0.0f && navmeshSlope(-1.0f) == 0.0f && navmeshSlope(1.6f) == 0.0f, "and to none when there is none");
}

void sameBytes()
{
    World one, many;
    for (int i = 0; i < 2; ++i)
    {
        World& world = i ? many : one;
        wall(world, 1.2f);
        for (int z = 0; z < kSide; ++z)
            for (int x = 0; x < kSide; ++x)
                world.scene.level.ground.heights[z * kSide + x] = std::sin(x * 0.7f) * 1.5f + std::cos(z * 0.45f);
        world.build(i ? 8 : 1);
    }
    for (int body = 0; body < kNavmeshBodies; ++body)
        check(one.tiles[body] == many.tiles[body], "one thread or eight, the same bytes");

    std::vector<NavmeshPiece> pieces(1), again;
    pieces[0].body = BodySoldier;
    pieces[0].grid = one.builder->gridOf(LayerSoldier);
    pieces[0].tiles = one.tiles[BodySoldier];
    std::vector<unsigned char> file;
    writeNavmesh(42, pieces, file);
    check(readNavmesh(42, file, again) && again.size() == 1 && again[0].tiles == pieces[0].tiles && again[0].frame.empty(),
          "a file gives back what was written");
    check(!readNavmesh(43, file, again), "not for another level");
    std::vector<unsigned char> bad = file;
    bad[bad.size() / 2] ^= 1;
    check(!readNavmesh(42, bad, again), "not with a bit changed");
    bad = file;
    bad.resize(bad.size() - 100);
    check(!readNavmesh(42, bad, again), "not cut short");
    check(!readNavmesh(42, std::vector<unsigned char>(), again), "not empty");
    pieces[0].tiles[3].swap(pieces[0].tiles[4]);
    writeNavmesh(42, pieces, file);
    check(!readNavmesh(42, file, again), "nor with its squares in each other's place");

    std::vector<unsigned char> first, second;
    one.scene.pack(first);
    many.scene.pack(second);
    check(first == second && navmeshHash(&first[0], first.size(), 0) == navmeshHash(&second[0], second.size(), 0), "one level, one key");
    many.scene.level.solids[0].place[12] += 0.01f;
    many.scene.pack(second);
    check(navmeshHash(&first[0], first.size(), 0) != navmeshHash(&second[0], second.size(), 0), "another level, another key");
}

// docs/bot-soldiers.md: the ropes and lines somebody throws during the game. A line is longer than two squares, which is as far as
// Detour joins them.
void hungWays()
{
    World world;
    NavmeshShape house;
    box(house, -30.0f, -1.0f, -6.0f, -20.0f, 9.0f, 6.0f);
    add(world.scene, house);
    world.build();
    const Vec3 roof = {-27.0f, 9.0f, 0.0f}, goal = {29.0f, 0.0f, -9.0f};
    NavmeshStore& store = world.stores[BodySoldier];
    NavmeshWays ways;
    ways.open(store, BodySoldier, 0.3f, 0, 16);
    std::vector<WayPoint> way;
    check(!goes(ways, kEast, roof, way) && !goes(ways, roof, goal, way), "nothing leads up to a roof, and nothing down");
    const auto crossings = [&](int crossing) {
        int count = 0;
        for (std::size_t i = 0; i < way.size(); ++i)
            count += way[i].crossing == crossing;
        return count;
    };
    const auto lay = [&](const std::vector<NavmeshJoin>& joins) {
        ways.rest();
        store.setJoins(joins);
        store.join();
        ways.changed();
    };
    const NavmeshJoin rope = {{-19.3f, 0.0f, 1.0f}, {-20.6f, 9.0f, 1.0f}, CrossRope, false, -1, 0.0f};
    const NavmeshJoin line = {{-20.6f, 9.0f, 0.0f}, {22.0f, 0.0f, 4.0f}, CrossZipline, false, -1, 0.0f};
    lay({rope, line});
    NavmeshSpot from, to;
    check(store.laid(0) == 1 && store.laid(1) == 1 && !store.isFar(0, from, to) && store.isFar(1, from, to), "both are ways, one way each");
    check(goes(ways, kEast, roof, way) && crossings(CrossRope) == 1 && !crossings(CrossZipline), "he goes up the rope, not up the line");
    check(goes(ways, roof, goal, way) && crossings(CrossZipline) == 1 && !crossings(CrossRope), "and down the line");
    bool starts = false, comes = false;
    for (std::size_t i = 1; i < way.size(); ++i)
        if (way[i].crossing == CrossZipline)
        {
            starts = std::fabs(way[i - 1].at.x + 20.6f) < 0.8f && way[i - 1].at.y > 8.0f;
            comes = std::fabs(way[i].at.x - 22.0f) < 0.8f && std::fabs(way[i].at.y) < 0.5f && i + 1 < way.size();
        }
    check(starts && comes && std::fabs(way.back().at.x - goal.x) < 0.5f && std::fabs(way.back().at.z - goal.z) < 0.5f,
          "to where it begins, along it, and on from where it ends");
    check(goes(ways, kWest, goal, way) && !crossings(CrossRope) && !crossings(CrossZipline), "who is down there stays there: it is no shorter");
    // Whatever changes in the squares it leaves, crosses or ends in, it goes on leading there.
    const NavmeshGrid& grid = store.grid();
    for (int square = 0; square < grid.count(); ++square)
    {
        ways.rest();
        store.put(square % grid.across, square / grid.across, world.tiles[BodySoldier][square]);
        store.join();
        ways.changed();
        check(goes(ways, roof, goal, way) && crossings(CrossZipline) == 1, "a square made again does not cut the line");
    }
    ways.rest();
    const int last = static_cast<int>((22.0f - grid.originX) / grid.size) + static_cast<int>((4.0f - grid.originZ) / grid.size) * grid.across;
    store.put(last % grid.across, last / grid.across, NavmeshTile());
    store.join();
    ways.changed();
    check(store.laid(1) == 0 && !goes(ways, roof, goal, way), "without a floor where it ends it is no way");
    ways.rest();
    store.put(last % grid.across, last / grid.across, world.tiles[BodySoldier][last]);
    store.join();
    ways.changed();
    check(goes(ways, roof, goal, way) && crossings(CrossZipline) == 1, "with the floor it is back");
    NavmeshJoin jump = line;
    jump.crossing = CrossJump;
    lay({rope, jump});
    check(store.laid(1) == 0 && !goes(ways, roof, goal, way), "nobody jumps that far");
    lay(std::vector<NavmeshJoin>());
    check(!goes(ways, kEast, roof, way) && !goes(ways, roof, goal, way), "gone, they lead nowhere");
}

// Squares that somebody has tampered with. What passes for sound is used as the game uses it: nothing may look beyond its bytes,
// and everything has to come to an end.

unsigned int dice(unsigned int& seed)
{
    seed = seed * 1664525u + 1013904223u;
    return seed >> 8;
}

void useSquares(const World& world, const NavmeshTile& bad, int square)
{
    const NavmeshGrid& grid = world.stores[BodySoldier].grid();
    NavmeshStore store;
    store.open(grid, 0.5f);
    for (int i = 0; i < grid.count(); ++i)
        store.put(i % grid.across, i / grid.across, i == square ? bad : world.tiles[BodySoldier][i]);
    NavmeshJoin join;
    join.from = kWest;
    join.to = kEast;
    join.crossing = CrossJump;
    join.ladder = -1;
    join.bothWays = true;
    store.setJoins(std::vector<NavmeshJoin>(1, join));
    store.join();
    NavmeshWays ways;
    ways.open(store, BodySoldier, 0.3f, 0, 16);
    std::vector<WayPoint> way;
    const float x = grid.originX + square % grid.across * grid.size, z = grid.originZ + square / grid.across * grid.size;
    for (int i = 0; i < 6; ++i)
    {
        const Vec3 from = {x + grid.size * (i % 3 + 0.5f) / 3.0f, 0.0f, z + grid.size * (i / 3 + 0.5f) / 2.0f};
        const Vec3 to = {x + grid.size * (2.4f - i % 3) / 3.0f, 0.0f, z + grid.size * (1.4f - i / 3) / 2.0f};
        NavmeshSpot spot, end;
        if (store.find(from, 3.0f, 3.0f, 3.0f, -1, spot))
            ways.straight(spot, to, true, end);
        goes(ways, from, i % 2 ? to : kEast, way);
    }
}

void tampered()
{
    World world;
    wall(world, 1.2f);
    NavmeshShape crates;
    for (int i = 0; i < 12; ++i)
        box(crates, -24.0f + i * 1.7f, -1.0f, -22.0f + i % 4 * 4.0f, -23.0f + i * 1.7f, 1.5f, -21.0f + i % 4 * 4.0f);
    add(world.scene, crates);
    for (int z = 0; z < kSide; ++z)
        for (int x = 0; x < kSide; ++x)
            world.scene.level.ground.heights[z * kSide + x] = std::sin(x * 0.7f) * 0.5f;
    world.build();
    int chosen = -1;
    for (int body = 0; body < kNavmeshBodies; ++body)
    {
        const NavmeshGrid& grid = world.stores[body].grid();
        for (int i = 0; i < grid.count(); ++i)
        {
            const NavmeshTile& tile = world.tiles[body][i];
            check(tile.empty() || isSound(tile, grid, i % grid.across, i / grid.across), "what we make is sound");
            if (body == BodySoldier && !tile.empty() && reinterpret_cast<const dtMeshHeader*>(&tile[0])->polyCount > 8
                && (chosen < 0 || tile.size() < world.tiles[body][chosen].size()))
                chosen = i;
        }
    }
    const NavmeshGrid& grid = world.stores[BodySoldier].grid();
    const NavmeshTile good = chosen < 0 ? NavmeshTile() : world.tiles[BodySoldier][chosen];
    const auto passes = [&](const NavmeshTile& tile) { return isSound(tile, grid, chosen % grid.across, chosen / grid.across); };
    check(!good.empty() && passes(good), "a square with something in it");
    if (good.empty())
        return;
    check(!isSound(good, grid, (chosen + 1) % grid.across, chosen / grid.across), "it is sound in its own place alone");
    check(!passes(NavmeshTile(good.begin(), good.end() - 4)) && !passes(NavmeshTile(good.begin(), good.begin() + 50)), "and whole");
    NavmeshTile longer = good;
    longer.insert(longer.end(), 4, 0);
    check(!passes(longer), "with nothing behind it");

    const dtMeshHeader* const header = reinterpret_cast<const dtMeshHeader*>(&good[0]);
    const std::size_t points = sizeof(dtMeshHeader), polygons = points + header->vertCount * 12, links = polygons + header->polyCount * sizeof(dtPoly);
    const std::size_t details = links + header->maxLinkCount * sizeof(dtLink), detailPoints = details + header->detailMeshCount * sizeof(dtPolyDetail);
    const std::size_t triangles = detailPoints + header->detailVertCount * 12, nodes = triangles + header->detailTriCount * 4;
    const unsigned int big = 0x7FFFFFFF, below = 0x80000000u, none = 0x7FC00000u, far = 0x7F000000u;
    const unsigned short wide = 0xFFFF, odd = 0x8001;
    const unsigned char full = 0xFF;
    const struct { std::size_t at; const void* value; std::size_t size; const char* what; } wrong[] = {
        {offsetof(dtMeshHeader, polyCount), &big, 4, "more polygons than there are"},
        {offsetof(dtMeshHeader, vertCount), &below, 4, "fewer points than none"},
        {offsetof(dtMeshHeader, maxLinkCount), &big, 4, "links without end"},
        {offsetof(dtMeshHeader, detailTriCount), &big, 4, "triangles without end"},
        {offsetof(dtMeshHeader, bvNodeCount), &below, 4, "fewer boxes than none"},
        {offsetof(dtMeshHeader, offMeshConCount), &big, 4, "ways nobody can walk"},
        {offsetof(dtMeshHeader, offMeshBase), &below, 4, "ways that begin before the first polygon"},
        {offsetof(dtMeshHeader, bvQuantFactor), &far, 4, "boxes beyond counting"},
        {offsetof(dtMeshHeader, bmin), &none, 4, "a corner that is no number"},
        {points + 4, &none, 4, "a point that is no number"},
        {points, &far, 4, "a point at the end of the world"},
        {polygons + offsetof(dtPoly, verts), &wide, 2, "a corner that is no point"},
        {polygons + offsetof(dtPoly, neis), &wide, 2, "a neighbour on no side"},
        {polygons + offsetof(dtPoly, neis), &odd, 2, "or between two of them"},
        {polygons + offsetof(dtPoly, vertCount), &full, 1, "a polygon with too many corners"},
        {polygons + offsetof(dtPoly, areaAndtype), &full, 1, "one that is no floor"},
        {details + offsetof(dtPolyDetail, triBase), &big, 4, "triangles of another square"},
        {details + offsetof(dtPolyDetail, vertBase), &below, 4, "points of another square"},
        {details + offsetof(dtPolyDetail, triCount), &full, 1, "more triangles than are left"},
        {detailPoints, &none, 4, "a detail that is no number"},
        {triangles, &full, 1, "a triangle without a corner"},
        {nodes + offsetof(dtBVNode, i), &big, 4, "a box around nothing"},
        {nodes + offsetof(dtBVNode, i), &below, 4, "a leap out of the square"}};
    for (std::size_t i = 0; i < sizeof(wrong) / sizeof(wrong[0]); ++i)
    {
        NavmeshTile bad = good;
        if (wrong[i].at + wrong[i].size <= bad.size())
            std::memcpy(&bad[wrong[i].at], wrong[i].value, wrong[i].size);
        check(!passes(bad), wrong[i].what);
    }

    // Whatever else somebody may think of.
    unsigned int seed = 5, taken = 0, refused = 0;
    const int rounds = std::getenv("TAMPERS") ? std::atoi(std::getenv("TAMPERS")) : 3000;
    for (int round = 0; round < rounds; ++round)
    {
        NavmeshTile bad = good;
        for (int left = 1 + dice(seed) % 4; left > 0; --left)
        {
            const std::size_t size = std::size_t(1) << dice(seed) % 3, at = dice(seed) % (bad.size() / size) * size;
            const unsigned int other = dice(seed) % (bad.size() / size) * static_cast<unsigned int>(size);
            static const unsigned int kValues[] = {0, 1, 2, 5, 0x7F, 0xFF, 0x8000, 0x8002, 0x8004, 0xFFFF, 0x7FFFFFFF, 0x80000000u, 0xFFFFFFFFu, 0x3F800000};
            unsigned int value = kValues[dice(seed) % (sizeof(kValues) / sizeof(kValues[0]))];
            if (dice(seed) % 2)
                std::memcpy(&value, &good[other], size);            // one that belongs elsewhere looks right more often
            std::memcpy(&bad[at], &value, size);
        }
        const bool sound = passes(bad);
        ++(sound ? taken : refused);
        if (sound)
            useSquares(world, bad, chosen);
    }
    check(taken > 100u && refused > 100u, "some of it passes, some does not, and all of it comes to an end");
    if (std::getenv("TAMPERS"))
        std::printf("tampered: %u taken, %u refused\n", taken, refused);
}

// A square that is nothing but the same floor many times over, with all its edges on the sides of the square.
NavmeshTile crowd(int polygons, const NavmeshGrid& grid, int x, int z)
{
    dtMeshHeader header;
    std::memset(&header, 0, sizeof(header));
    header.magic = DT_NAVMESH_MAGIC;
    header.version = DT_NAVMESH_VERSION;
    header.x = x;
    header.y = z;
    header.polyCount = header.detailMeshCount = header.offMeshBase = header.maxLinkCount = polygons;
    header.vertCount = 4;
    header.detailTriCount = 2;
    header.walkableHeight = header.walkableRadius = header.walkableClimb = header.bvQuantFactor = 1.0f;
    header.bmin[0] = grid.originX + x * grid.size;
    header.bmin[2] = grid.originZ + z * grid.size;
    header.bmax[0] = header.bmin[0] + grid.size;
    header.bmax[1] = 1.0f;
    header.bmax[2] = header.bmin[2] + grid.size;
    const float points[4][3] = {{header.bmin[0], 0.0f, header.bmin[2]}, {header.bmin[0], 0.0f, header.bmax[2]},
                                {header.bmax[0], 0.0f, header.bmax[2]}, {header.bmax[0], 0.0f, header.bmin[2]}};
    const unsigned char triangles[2][4] = {{0, 1, 2, 0x15}, {0, 2, 3, 0x15}};
    dtPoly polygon;
    std::memset(&polygon, 0, sizeof(polygon));
    polygon.vertCount = 4;
    polygon.flags = FlagOpen;
    polygon.setArea(AreaStand);
    static const unsigned short kSides[4] = {4, 2, 0, 6};
    for (unsigned short i = 0; i < 4; ++i)
    {
        polygon.verts[i] = i;
        polygon.neis[i] = static_cast<unsigned short>(DT_EXT_LINK | kSides[i]);
    }
    dtPolyDetail detail;
    std::memset(&detail, 0, sizeof(detail));
    detail.triCount = 2;
    const dtLink link = dtLink();
    NavmeshTile tile;
    const auto put = [&tile](const void* from, std::size_t size)
    {
        tile.insert(tile.end(), static_cast<const unsigned char*>(from), static_cast<const unsigned char*>(from) + size);
    };
    put(&header, sizeof(header));
    put(points, sizeof(points));
    for (int i = 0; i < polygons; ++i)
        put(&polygon, sizeof(polygon));
    for (int i = 0; i < polygons; ++i)
        put(&link, sizeof(link));
    for (int i = 0; i < polygons; ++i)
        put(&detail, sizeof(detail));
    put(triangles, sizeof(triangles));
    return tile;
}

void crowded()
{
    const struct { int polygons; bool sound, taken; const char* what; } cases[] = {
        {100, true, true, "the same floor a hundred times over is odd, and goes in"},
        {8000, true, false, "eight thousand times in each of many squares: joining them would take for ever"},
        {20000, false, false, "nor is one square taken that has more than any level needs"}};
    for (std::size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
    {
        std::vector<NavmeshPiece> pieces(1), back;
        NavmeshPiece& piece = pieces[0];
        piece.body = BodySoldier;
        const NavmeshGrid grid = {0.0f, 0.0f, 20.0f, 2, 2};
        piece.grid = grid;
        for (int j = 0; j < grid.count(); ++j)
            piece.tiles.push_back(crowd(cases[i].polygons, grid, j % 2, j / 2));
        check(isSound(piece.tiles[3], grid, 1, 1) == cases[i].sound, cases[i].what);
        std::vector<unsigned char> bytes;
        writeNavmesh(5, pieces, bytes);
        check(readNavmesh(5, bytes, back) == cases[i].taken, cases[i].what);
        if (!cases[i].taken)
            continue;
        NavmeshStore store;
        check(store.open(grid, 0.5f), "a store opens");
        for (int j = 0; j < grid.count(); ++j)
            check(store.put(j % 2, j / 2, back[0].tiles[j]), "an odd square is taken");
        store.join();
        check(store.zones() > 0, "and looked through");
    }
}

// Two polygons without any area, side by side on one line. Recast leaves a few such pairs in most levels, and a ray across them
// leaves each into the other.
void folded()
{
    const unsigned short cells[] = {20, 0, 20, 60, 0, 20, 40, 0, 20};
    const unsigned short none = 0xFFFF;
    const unsigned short polygons[] = {
        0, 1, 2, none, none, none, 1, 1, none, none, none, none,
        1, 0, 2, none, none, none, 0, none, 0, none, none, none};
    const unsigned char areas[2] = {AreaStand, AreaStand};
    const unsigned short flags[2] = {FlagOpen, FlagOpen};
    dtNavMeshCreateParams params;
    std::memset(&params, 0, sizeof(params));
    params.verts = cells;
    params.vertCount = 3;
    params.polys = polygons;
    params.polyAreas = areas;
    params.polyFlags = flags;
    params.polyCount = 2;
    params.nvp = 6;
    params.walkableHeight = 1.0f;
    params.walkableRadius = 0.3f;
    params.walkableClimb = 0.5f;
    params.bmax[0] = params.bmax[2] = 24.0f;
    params.bmax[1] = 1.0f;
    params.cs = 0.15f;
    params.ch = 0.1f;
    params.buildBvTree = true;
    unsigned char* data = 0;
    int size = 0;
    if (!dtCreateNavMeshData(&params, &data, &size))
    {
        check(false, "a square is made");
        return;
    }
    const NavmeshTile tile(data, data + size);
    dtFree(data);
    const NavmeshGrid grid = {0.0f, 0.0f, 24.0f, 1, 1};
    check(isSound(tile, grid, 0, 0), "it is sound all the same");
    NavmeshStore store;
    check(store.open(grid, 0.5f) && store.put(0, 0, tile), "and goes in");
    store.join();
    dtNavMeshQuery query;
    query.init(store.mesh(), 64);
    const dtQueryFilter filter;
    int round = 0;
    for (unsigned int i = 0; i < 2; ++i)
        for (int aside = -20; aside <= 20; ++aside)
            for (int way = -1; way < 2; way += 2)
            {
                const float from[3] = {5.25f, 0.0f, 3.0f - way * 1.5f}, to[3] = {5.25f + aside * 0.1f, 0.0f, 3.0f + way * 6.0f};
                dtPolyRef passed[100];
                dtRaycastHit hit;
                hit.path = passed;
                hit.maxPath = 100;
                const dtStatus status = query.raycast(store.mesh()->getPolyRefBase(store.mesh()->getTileAt(0, 0, 0)) | i, from, to, &filter, 0, &hit);
                round += (status & DT_BUFFER_TOO_SMALL) != 0;
            }
    check(round > 0, "it goes round there until its list is full, and no longer");
}

// ---- what is changed by hand

void editLines()
{
    NavmeshEdits edits;
    std::string wrong;
    const char* const good[][2] = {
        {"closeNavmesh", "-10/0.5/20 3"}, {"closeNavmesh", "1/2/3 4.5 tank"}, {"openNavmesh", "1/2/3 2 vehicles"},
        {"avoidNavmesh", "1/2/3 40 4 jeep+armour"}, {"avoidNavmesh", "1/2/3 40"}, {"layNavmesh", "0/0/0 4/1/0"},
        {"layNavmesh", "0/0/0 4/1/0 6 vehicles"}, {"joinNavmesh", "0/0/0 4/2/0"}, {"joinNavmesh", "0/0/0 4/2/0 fall 0"},
        {"joinNavmesh", "0/0/0 4/2/0 walk 1 all"}, {"ignoreNavmesh", "Some_Gate"}, {"ignoreNavmesh", "fence_01 soldier"}};
    for (std::size_t i = 0; i < sizeof(good) / sizeof(good[0]); ++i)
        check(edits.add(good[i][0], words(good[i][1]), wrong), (std::string(good[i][0]) + " " + good[i][1] + ": " + wrong).c_str());
    check(edits.dabs.size() == 5 && edits.planks.size() == 2 && edits.ways.size() == 3 && edits.ignored.size() == 2, "every line is one change");
    check(edits.dabs[0].bodies == kAllBodies && edits.dabs[1].bodies == 1 << BodyTank && edits.dabs[2].bodies == kAllVehicles
              && edits.dabs[3].bodies == (1 << BodyJeep | 1 << BodyArmour) && edits.dabs[3].times == 4.0f && edits.dabs[4].times > 1.0f,
          "for whom, and how much");
    check(edits.ways[0].bodies == 1 << BodySoldier && edits.ways[2].bothWays && !edits.ways[1].bothWays, "a way is the soldier's unless it says so");
    check(edits.ignores("some_gate", 1 << BodyTank) && edits.ignores("fence_01", 1 << BodySoldier) && !edits.ignores("fence_01", 1 << BodyTank),
          "objects that stop nobody");

    const std::size_t before = edits.size();
    const char* const bad[][2] = {
        {"closeNavmesh", ""}, {"closeNavmesh", "1/2/3"}, {"closeNavmesh", "1/2 3"}, {"closeNavmesh", "1/2/3 0"}, {"closeNavmesh", "1/2/3 -4"},
        {"closeNavmesh", "1/2/3 1e9"}, {"closeNavmesh", "1/2/3 nan"}, {"closeNavmesh", "nan/2/3 4"}, {"closeNavmesh", "1/2/3 4 plane"},
        {"closeNavmesh", "1/2/3 4 tank more"}, {"openNavmesh", "a/b/c 4"}, {"avoidNavmesh", "1/2/3 4 3"}, {"avoidNavmesh", "1/2/3 4 0"},
        {"layNavmesh", "0/0/0"}, {"layNavmesh", "0/0/0 0/0/0"}, {"layNavmesh", "0/0/0 1/9/0"}, {"layNavmesh", "0/0/0 5000/0/0"},
        {"layNavmesh", "0/0/0 4/0/0 0"}, {"layNavmesh", "0/0/0 4/0/0 0.4"}, {"layNavmesh", "0/0/0 4/5/0"}, {"layNavmesh", "0/0/0 4/0/0 2 boat"},
        {"joinNavmesh", "0/0/0"}, {"joinNavmesh", "0/0/0 4/2/0 jump tank"}, {"joinNavmesh", "0/0/0 1/1/1 fly"}, {"joinNavmesh", "0/0/0 1e30/0/0"},
        {"ignoreNavmesh", ""}, {"flyNavmesh", "1/2/3 4"}};
    for (std::size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
    {
        wrong.clear();
        check(!edits.add(bad[i][0], words(bad[i][1]), wrong) && !wrong.empty(), (std::string("refused: ") + bad[i][0] + " " + bad[i][1]).c_str());
    }
    check(edits.size() == before, "a wrong line changes nothing");

    NavmeshEdits again;
    std::vector<std::string> left;
    again.read(edits.text(), left);
    check(left.empty() && again.text() == edits.text() && again.size() == edits.size(), "their text gives them back");
    NavmeshEdits fine, coarse;
    check(fine.add("layNavmesh", words("-1.2349/0.0051/7 4.4449/1/7 2.0049"), wrong) && coarse.add("layNavmesh", words("-1.23/0.01/7 4.44/1/7 2"), wrong),
          "more figures than count");
    {
        std::vector<NavmeshBox> boxes;
        std::vector<std::string> names;
        fine.changes(coarse, boxes, names);
        check(boxes.empty() && fine.text() == coarse.text(), "less than a centimetre is no change");
    }

    const std::string file = "rem mine\r\naiSettings.setNavmesh VehicleSlope 0.5\r\naiSettings.closeNavmesh 1/2/3 4\r\n"
                             "  AISETTINGS.CLOSENAVMESH 5/6/7 8 rem not this one\r\naiSettings.closeNavmesh 1/2 4\r\nbeginrem\r\n"
                             "aiSettings.closeNavmesh 9/9/9 9\r\nendrem\r\n";
    NavmeshEdits read;
    left.clear();
    read.read(file, left);
    check(read.dabs.size() == 1 && left.size() == 2 && left[0].find("line 4:") == 0 && left[1].find("line 5:") == 0,
          "a whole file: the line that counts, and the wrong ones by their number");
    const std::string written = edits.rewrite(file);
    check(written.find("rem mine") != std::string::npos && written.find("setNavmesh VehicleSlope 0.5") != std::string::npos,
          "what is not a change by hand stays in the file");
    NavmeshEdits back;
    left.clear();
    back.read(written, left);
    check(left.empty() && back.text() == edits.text(), "and the changes take the place of the old ones");
    check(edits.rewrite(written) == written, "writing it once more changes nothing");
    check(NavmeshEdits().rewrite(written).find("closeNavmesh 1/2/3") == std::string::npos, "none any more");
    check(written.find("rem aiSettings.closeNavmesh 1/2 4") != std::string::npos && written.find("\naiSettings.closeNavmesh 1/2 4") == std::string::npos,
          "a line somebody has mistyped is still there for him to see");

    std::vector<NavmeshBox> boxes;
    std::vector<std::string> names;
    edits.changes(again, boxes, names);
    check(boxes.empty() && names.empty(), "the same changes change nothing");
    again.dabs.erase(again.dabs.begin() + 1);
    again.ignored.pop_back();
    edits.changes(again, boxes, names);
    check(boxes.size() == 1 && boxes[0].low.x == 1.0f - 4.5f && names.size() == 1 && names[0] == "fence_01", "the one that is new");
}

void byHand()
{
    World world;
    wall(world, 0.0f);                              // from side to side at x 0, without a door
    NavmeshShape crate;
    box(crate, 10.0f, -1.0f, 10.0f, 11.0f, 2.0f, 11.0f);     // one that is wide enough has a floor of its own inside
    add(world.scene, crate);
    world.scene.level.solids.back().name = "Big_Crate";
    world.build();
    const std::vector<NavmeshTile> before[2] = {world.tiles[BodySoldier], world.tiles[BodyTank]};
    check(!world.joined(BodySoldier, kWest, kEast) && !world.walks(BodySoldier, 10.5f, 0.0f, 10.5f), "a wall and a crate");

    // Each one for whom it is meant alone.
    world.edit("closeNavmesh", "-20/0/-20 4 tank");
    world.build();
    check(before[0] == world.tiles[BodySoldier] && world.walks(BodyArmour, -20.0f, 0.0f, -20.0f) && !world.walks(BodyTank, -20.0f, 0.0f, -20.0f)
              && world.walks(BodyTank, -25.0f, 0.0f, -20.0f), "closed to tanks alone");
    world.additions = NavmeshAdditions();

    world.edit("ignoreNavmesh", "big_crate vehicles");
    world.build();
    check(world.walks(BodyTank, 10.5f, 0.0f, 10.5f) && !world.walks(BodySoldier, 10.5f, 0.0f, 10.5f) && before[0] == world.tiles[BodySoldier],
          "a crate that stops no vehicle");
    world.additions = NavmeshAdditions();

    world.edit("layNavmesh", "-6/0/3 0/3/3 2 soldier");
    world.edit("layNavmesh", "0/3/3 6/0/3 2 soldier");
    world.build();
    check(world.joined(BodySoldier, kWest, kEast) && before[1] == world.tiles[BodyTank], "a ramp over the wall, for soldiers");
    world.edit("layNavmesh", "-8/0/-9 0/3/-9 7 tank");
    world.edit("layNavmesh", "0/3/-9 8/0/-9 7 tank");
    world.build();
    check(world.joined(BodyTank, {-20.0f, 0.0f, -9.0f}, {20.0f, 0.0f, -9.0f}), "one for tanks");
    world.additions = NavmeshAdditions();

    // Avoided: it costs more, and nothing else.
    world.edit("avoidNavmesh", "-20/0/-20 4 8 soldier");
    world.edit("avoidNavmesh", "-20/0/-20 1.5 2 soldier");
    world.build();
    unsigned short flags = 0;
    world.stores[BodySoldier].mesh()->getPolyFlags(world.polygon(BodySoldier, -20.0f, 0.0f, -17.5f), &flags);
    check(navmeshPrice(flags) == 8.0f && world.area(BodySoldier, -20.0f, 0.0f, -17.5f) == AreaStand, "eight times as dear");
    world.stores[BodySoldier].mesh()->getPolyFlags(world.polygon(BodySoldier, -20.0f, 0.0f, -20.0f), &flags);
    check(navmeshPrice(flags) == 2.0f, "the later one counts");
    world.stores[BodySoldier].mesh()->getPolyFlags(world.polygon(BodySoldier, -10.0f, 0.0f, -20.0f), &flags);
    check(navmeshPrice(flags) == 1.0f && before[1] == world.tiles[BodyTank], "nobody else pays");
    {
        NavmeshWays ways;
        ways.open(world.stores[BodySoldier], BodySoldier, 0.3f, 0, 16);
        NavmeshSpot here, end;
        bool dear = false;
        const Vec3 west = {-28.0f, 0.0f, -20.0f}, east = {-10.0f, 0.0f, -20.0f}, aside = {-28.0f, 0.0f, -10.0f};
        check(ways.under(west, here) && ways.straight(here, east, true, end, &dear) && dear, "a straight line through it is dear");
        check(ways.straight(here, aside, true, end, &dear) && !dear, "one beside it is not");
        std::vector<WayPoint> way;
        check(goes(ways, west, east, way), "a way round it");
        float off = 100.0f;
        for (std::size_t i = 1; i < way.size(); ++i)
            for (int j = 0; j <= 20; ++j)
            {
                const float x = way[i - 1].at.x + (way[i].at.x - way[i - 1].at.x) * j / 20.0f;
                const float z = way[i - 1].at.z + (way[i].at.z - way[i - 1].at.z) * j / 20.0f;
                off = std::min(off, std::sqrt((x + 20.0f) * (x + 20.0f) + (z + 20.0f) * (z + 20.0f)));
            }
        check(off > 3.0f, "keeps out of it");
    }
    world.additions = NavmeshAdditions();
    world.build();
    check(before[0] == world.tiles[BodySoldier] && before[1] == world.tiles[BodyTank], "and all is as before without them");

    // What is opened or laid for one of them leaves the others what they have: a sill in a gate, and its width.
    World gate;
    wall(gate, 8.0f);
    NavmeshShape sill;
    slab(sill, -0.3f, -40.0f, -0.05f, 40.0f, 0.0f, 0.4f, true);
    slab(sill, -0.05f, -40.0f, 0.05f, 40.0f, 0.4f, 0.4f, true);
    slab(sill, 0.05f, -40.0f, 0.3f, 40.0f, 0.4f, 0.0f, true);
    add(gate.scene, sill);
    gate.build();
    const std::vector<NavmeshTile> others[3] = {gate.tiles[BodyArmour], gate.tiles[BodyTank], gate.tiles[BodyJeep]};
    check(gate.joined(BodyTank, kWest, kEast) && gate.joined(BodyJeep, kWest, kEast), "a steep sill lower than a step stops no vehicle");
    gate.edit("openNavmesh", "0/0.4/3 6 jeep");
    gate.build();
    check(gate.tiles[BodyTank] == others[1] && gate.tiles[BodyArmour] == others[0] && gate.joined(BodyJeep, kWest, kEast),
          "opened for jeeps, it is to the others what it was");
    gate.additions = NavmeshAdditions();
    gate.edit("layNavmesh", "-4/0/3 4/1.5/3 2 jeep");
    gate.build();
    check(gate.tiles[BodyTank] == others[1] && gate.tiles[BodyArmour] == others[0] && gate.tiles[BodyJeep] != others[2],
          "a ramp for jeeps in the middle of it stands in nobody else's way");
    gate.additions = NavmeshAdditions();
    gate.edit("openNavmesh", "0/0.4/3 6 vehicles");
    gate.edit("closeNavmesh", "0/0.4/3 7 tank");
    gate.build();
    check(!gate.joined(BodyTank, kWest, kEast) && gate.joined(BodyArmour, kWest, kEast), "opened for all, and closed to tanks by a later line");

    // Opened: what the engine would close, for being steep or too near to something.
    World hill;
    for (int z = 0; z < kSide; ++z)
        for (int x = 0; x < kSide; ++x)
            hill.scene.level.ground.heights[z * kSide + x] = x < 16 ? 0.0f : std::min(x - 15, 2) * 3.0f;      // 56 degrees for 4 m
    hill.build();
    const Vec3 foot = {-10.0f, 0.0f, 3.0f}, top = {10.0f, 6.0f, 3.0f};
    check(!hill.joined(BodySoldier, foot, top), "a slope nobody climbs");
    hill.edit("openNavmesh", "0/3/3 6 soldier");
    hill.build();
    check(hill.joined(BodySoldier, foot, top) && !hill.joined(BodyJeep, foot, top), "opened for soldiers");
    hill.edit("closeNavmesh", "0/3/3 8 soldier");
    hill.build();
    check(!hill.joined(BodySoldier, foot, top), "and closed again by a later line");
    hill.additions = NavmeshAdditions();
    hill.edit("openNavmesh", "0/3/3 8 vehicles");
    hill.edit("closeNavmesh", "0/3/3 9 tank");
    hill.build();
    check(hill.joined(BodyJeep, foot, top) && hill.joined(BodyArmour, foot, top) && !hill.joined(BodyTank, foot, top),
          "opened for all vehicles but one");

    // Over a ravine so wide that a square of the mesh has nothing else near it.
    World ravine;
    for (int z = 0; z < kSide; ++z)
        for (int x = 0; x < kSide; ++x)
            ravine.scene.level.ground.heights[z * kSide + x] = x < 3 || x > kSide - 4 ? 0.0f : -40.0f;
    const Vec3 near = {-30.0f, 0.0f, 3.0f}, far = {30.0f, 0.0f, 3.0f};
    ravine.build();
    check(!ravine.joined(BodySoldier, near, far), "a ravine");
    ravine.edit("layNavmesh", "-29.5/0/3 29.5/0/3 8");
    ravine.build();
    check(ravine.walks(BodySoldier, 0.0f, 0.0f, 3.0f) && ravine.joined(BodySoldier, near, far), "a floor laid over it, from end to end");
    check(ravine.joined(BodyTank, {-27.0f, 0.0f, 3.0f}, {27.0f, 0.0f, 3.0f}), "wide enough for a tank");

    // The narrowest and the steepest one that is taken.
    World step;
    for (int z = 0; z < kSide; ++z)
        for (int x = 0; x < kSide; ++x)
            step.scene.level.ground.heights[z * kSide + x] = x < 17 ? 0.0f : 3.0f;
    step.build();
    const Vec3 above = {10.0f, 3.0f, 3.0f};
    check(!step.joined(BodySoldier, foot, above), "a step as high as a house");
    for (int i = 0; i < 12; ++i)
    {
        char line[64];
        const float at = 3.0f + i * 0.04f, wide = i % 3 == 0 ? 0.6f : i % 3 == 1 ? 1.5f : 4.0f, run = i % 2 ? 3.0f : 4.5f;
        std::sprintf(line, "%.2f/0/%.2f 2.2/3/%.2f %.2f", 2.2f - run, at, at, wide);
        step.additions = NavmeshAdditions();
        step.edit("layNavmesh", line);
        step.build();
        check(step.joined(BodySoldier, foot, above) && step.joined(BodyJeep, foot, above) && step.joined(BodyTank, foot, above), line);
    }
    step.additions = NavmeshAdditions();
    step.edit("layNavmesh", "-0.8/0/3 2.2/3/3 1.5 jeep");
    step.build();
    check(step.joined(BodyJeep, foot, above) && !step.joined(BodyTank, foot, above) && !step.joined(BodySoldier, foot, above),
          "one laid for jeeps is too narrow for tanks, and no soldier knows of it");
}

// ---- the whole of it, as the game and the editor have it

class Level : public INavmeshWorld
{
public:
    Level() : files(0) {}
    NavmeshLevel own;
    std::vector<NavmeshShape> things;
    std::vector<NavmeshSolid> there;
    std::vector<NavmeshVehicle> about;
    std::vector<NavmeshMark> places;
    int files;

    virtual void level(NavmeshLevel& out) { out = own; }
    virtual const std::vector<NavmeshVehicle>& vehicles() { return about; }
    virtual void posed(std::vector<NavmeshShape>& shapes, std::vector<NavmeshSolid>& out)
    {
        shapes = things;
        out = there;
    }
    virtual void marks(std::vector<NavmeshMark>& out) { out = places; }
    virtual void limits(std::vector<NavmeshLimit>&) {}
    virtual bool readFile(const std::string&, const std::string&, std::vector<unsigned char>&) { return false; }
    virtual bool writeFile(const std::string&, const std::string&, const void*, unsigned int) { return false; }
    virtual bool runLevelFile() { return false; }
    virtual bool readLevelMesh(std::vector<unsigned char>&) { return false; }
    virtual void breathe() {}
    virtual int prepareRotation(const std::vector<std::string>&) { return 0; }
    virtual bool isPreparing() const { return false; }
    virtual bool goOn() { return false; }

    void put(unsigned int object, NavmeshKind kind, float x, float z, bool driven = false)
    {
        NavmeshSolid solid = at(0, x, 0.0f, z);
        solid.object = object;
        solid.kind = static_cast<unsigned char>(kind);
        solid.driven = driven;
        there.push_back(solid);
    }
    void mark(NavmeshMark::Kind kind, int group, float x, float y, float z)
    {
        const Vec3 at = {x, y, z};
        const NavmeshMark mark = {kind, "", at, group, kind == NavmeshMark::Flag ? 10.0f : 0.0f, false, false, false, false};
        places.push_back(mark);
    }
};

class Model : public NavmeshModel
{
public:
    std::vector<std::string> log;

    virtual void write(const std::string& line) { log.push_back(line); }
    virtual bool keepsPieces() const { return true; }

    bool load(Level& level, std::vector<NavmeshPiece>& pieces)
    {
        bool whole = false;
        if (!readLevel(level))
            return false;
        prepare(0.0f);
        return make(pieces, 4, [](int, int) { return true; }, whole) && whole && place(pieces);
    }
    // One look, and the squares it changes. How many.
    int step(double time)
    {
        std::vector<NavmeshBox> changes;
        if (!look(time, changes))
            return 0;
        return again(changes);
    }
    int again(const std::vector<NavmeshBox>& changes)
    {
        Squares squares;
        touch(changes, squares);
        for (std::size_t i = 0; i < squares.size(); ++i)
        {
            squares[i]->additions = m_additions;
            build(*squares[i]);
        }
        take(squares);
        return static_cast<int>(squares.size());
    }
    int edit(const NavmeshEdits& edits)
    {
        std::vector<NavmeshBox> changes;
        setEdits(edits, changes);
        return again(changes);
    }
    // How many ways the report says lead nowhere.
    int idle(const NavmeshEdits& edits)
    {
        edit(edits);
        setWays([](int, bool) { return false; });
        join();
        log.clear();
        report(false);
        int lines = 0;
        for (std::size_t i = 0; i < log.size(); ++i)
            lines += log[i].find("leads nowhere") != std::string::npos;
        return lines;
    }
    bool walks(int body, float x, float z) const
    {
        NavmeshSpot spot;
        const Vec3 at = {x, 0.0f, z};
        return store(body).find(at, 0.05f, 0.5f, 0.5f, -1, spot);
    }
    unsigned long long mark() const { return key(); }
    bool shuts(float x, float y, float z) const
    {
        for (std::size_t i = 0; i < m_apart.size(); ++i)
            if (m_apart[i].x == x && m_apart[i].y == y && m_apart[i].z == z)
                return true;
        return false;
    }
    bool isHome(float x, float y, float z) const
    {
        for (std::size_t i = 0; i < m_homes.size(); ++i)
            if (m_homes[i].at.x == x && m_homes[i].at.y == y && m_homes[i].at.z == z)
                return true;
        return false;
    }
    using NavmeshModel::readLevel;
    using NavmeshModel::prepare;
    using NavmeshModel::setEdits;
    using NavmeshModel::layEdits;
    using NavmeshModel::pack;
    using NavmeshModel::place;
    using NavmeshModel::fits;
    using NavmeshModel::hasThings;
    using NavmeshModel::make;
    using NavmeshModel::servedBy;
    using NavmeshModel::report;
    using NavmeshModel::setWays;
    using NavmeshModel::join;
    using NavmeshModel::m_counts;
    using NavmeshModel::m_homes;
    using NavmeshModel::m_apart;
    using NavmeshModel::m_leaps;
    using NavmeshModel::m_scene;
    using NavmeshModel::m_additions;

    // As the game does it once a level is made.
    void open()
    {
        setWays([](int, bool) { return false; });
        join();
        report(false);
        leapOff(2, [] {});
    }
    int zoneAt(float x, float y, float z) const
    {
        NavmeshSpot spot;
        const Vec3 at = {x, y, z};
        return store(BodySoldier).find(at, 0.5f, 0.5f, 0.5f, -1, spot) ? store(BodySoldier).zoneOf(spot.polygon) : -1;
    }
    // How many edges he jumps off on his way, -1 for no way.
    int leapsTo(const Vec3& from, const Vec3& to, std::vector<WayPoint>& way) const
    {
        NavmeshWays ways;
        ways.open(store(BodySoldier), BodySoldier, 0.3f, 0, 16);
        if (!goes(ways, from, to, way))
            return -1;
        int leaps = 0;
        for (std::size_t i = 0; i < way.size(); ++i)
            leaps += way[i].crossing == CrossLeap;
        return leaps;
    }
};

// Spawn points on a roof nothing leads down from.
void whereTheyComeUp()
{
    Level level;
    {
        NavmeshScene scene;
        NavmeshShape block;
        flat(scene);
        box(block, 8.0f, 0.0f, -4.0f, 16.0f, 8.0f, 4.0f);
        add(scene, block);
        level.own = scene.level;
    }
    level.mark(NavmeshMark::Flag, 1, -20.0f, 0.0f, 0.0f);
    level.mark(NavmeshMark::Spawn, 1, -20.0f, 0.0f, 6.0f);
    level.mark(NavmeshMark::Spawn, 1, 12.0f, 8.0f, 0.0f);
    level.mark(NavmeshMark::Vehicle, 1, -20.0f, 0.0f, -6.0f);
    Model model;
    std::vector<NavmeshPiece> pieces;
    check(model.load(level, pieces), "a level is made");
    model.setWays([](int, bool) { return false; });
    model.join();
    model.report(false);
    check(model.m_apart.size() == 1 && model.shuts(12.0f, 8.0f, 0.0f), "a roof is left to humans");
    check(model.m_homes.size() == 2 && model.isHome(-20.0f, 0.0f, 0.0f) && model.isHome(-20.0f, 0.0f, 6.0f),
          "it is nobody's home, nor is the place of a car");
    level.mark(NavmeshMark::Spawn, 2, 14.0f, 8.0f, 0.0f);
    model.report(false);
    check(model.m_apart.size() == 1 && model.isHome(14.0f, 8.0f, 0.0f), "a flag that has no other place keeps it");
    level.places.back().kind = NavmeshMark::Craft;
    model.report(false);
    check(model.m_apart.size() == 1 && model.isHome(14.0f, 8.0f, 0.0f), "who finds a helicopter there gets away");
    level.places.pop_back();
    NavmeshMark &below = level.places[1], &roof = level.places[2];
    roof.forBots = true;
    model.report(false);
    check(model.m_apart.empty() && model.isHome(12.0f, 8.0f, 0.0f), "the level keeps it for bots: it knows why");
    roof.forBots = false;
    roof.boards = true;
    model.report(false);
    check(model.m_apart.empty(), "who comes up at a gun or in a vehicle need not walk");
    roof.boards = false;
    below.boards = true;
    model.report(false);
    check(model.m_apart.empty(), "and is no other way in for the rest: that place is open only while the vehicle is there");
    below.boards = false;
    level.mark(NavmeshMark::Spawn, 1, 12.0f, 20.0f, 0.0f);
    model.report(false);
    check(model.m_apart.size() == 1 && model.isHome(12.0f, 20.0f, 0.0f), "nor is anything said against one with no floor");
    level.places.pop_back();
    const char* const ways[] = {"6/0/0 12/8/0 jump 0", "12/8/0 6/0/0 fall 0"};
    for (int down = 0; down < 2; ++down)
    {
        NavmeshEdits edits;
        std::string wrong;
        check(edits.add("joinNavmesh", words(ways[down]), wrong), "a way laid by hand");
        model.edit(edits);
        model.setWays([](int, bool) { return false; });
        model.join();
        int back = 0;
        check(model.servedBy(0, back) == 1 << BodySoldier && !back, "it lies, one way round");
        model.report(false);
        check(model.m_apart.size() == (down ? 0u : 1u) && model.m_homes.size() == (down ? 3u : 2u),
              down ? "one down from the roof makes it a place like the others" : "one up to it does not");
    }
}

// A wall around the top of a block, `thick` metres of it within.
void parapet(NavmeshScene& scene, float side, float top, float high, float thick)
{
    const float in = side - thick;
    const float walls[4][4] = {{-side, -side, side, -in}, {-side, in, side, side}, {-side, -in, -in, in}, {in, -in, side, in}};
    for (int i = 0; i < 4; ++i)
    {
        NavmeshShape wall;
        box(wall, walls[i][0], top - 0.5f, walls[i][1], walls[i][2], top + high, walls[i][3]);
        add(scene, wall);
    }
}

// Down from a place nothing leads away from.
void offTheRoof()
{
    struct Roof
    {
        const char* what;
        float side, high, wall;         // half its width; metres; and of the wall around it
        bool yard;                      // walls as high as houses three metres away
        bool leaps;
    };
    static const Roof kRoofs[] = {
        {"off a high roof", 5.0f, 20.0f, 0.0f, false, true},
        {"over a low wall around it", 5.0f, 20.0f, 0.8f, false, true},
        {"over a kerb that may hold his feet", 5.0f, 20.0f, 0.21f, false, true},
        {"not over one as high as he is", 5.0f, 20.0f, 1.5f, false, false},
        {"not where the parachute has no room", 5.0f, 20.0f, 0.0f, true, false},
        {"a roof of two storeys", 5.0f, 8.0f, 0.0f, false, true},
        {"a wide one, too low for the parachute", 7.0f, 5.0f, 0.0f, false, true},
        {"he steps off a small one where he likes", 2.0f, 5.0f, 0.0f, false, false},
        {"the same, higher", 2.0f, 12.0f, 0.0f, false, true}};
    for (std::size_t i = 0; i < sizeof(kRoofs) / sizeof(kRoofs[0]); ++i)
        for (int allowed = 1; allowed >= 0; --allowed)
        {
            const Roof& roof = kRoofs[i];
            Level level;
            {
                NavmeshScene scene;
                NavmeshShape block;
                flat(scene);
                box(block, -roof.side, 0.0f, -roof.side, roof.side, roof.high, roof.side);
                add(scene, block);
                if (roof.wall > 0.0f)
                    parapet(scene, roof.side, roof.high, roof.wall, 0.2f);
                for (int j = 0; roof.yard && j < 4; ++j)
                {
                    NavmeshShape house;
                    const float near = j & 1 ? 8.0f : -9.0f;
                    if (j & 2)
                        box(house, near, 0.0f, -6.0f, near + 1.0f, 30.0f, 6.0f);
                    else
                        box(house, -6.0f, 0.0f, near, 6.0f, 30.0f, near + 1.0f);
                    add(scene, house);
                }
                level.own = scene.level;
            }
            level.mark(NavmeshMark::Flag, 1, -25.0f, 0.0f, 0.0f);
            level.mark(NavmeshMark::Spawn, 1, -25.0f, 0.0f, 6.0f);
            level.mark(NavmeshMark::Spawn, 1, 0.0f, roof.high, 0.0f);
            Model model;
            std::vector<NavmeshPiece> pieces;
            check(model.settings.set("Leaps", static_cast<float>(allowed)) && model.load(level, pieces), "a level is made");
            model.open();
            const Vec3 top = {0.0f, roof.high, 0.0f}, flag = {-25.0f, 0.0f, 0.0f};
            const int above = model.zoneAt(0.0f, roof.high, 0.0f), below = model.zoneAt(-25.0f, 0.0f, 0.0f);
            const bool leaps = roof.leaps && allowed;
            check(above >= 0 && below >= 0 && above != below, "two places");
            check(model.store(BodySoldier).leads(above, below) == leaps && !model.store(BodySoldier).leads(below, above),
                  "it leads down, and nobody comes back");
            std::vector<WayPoint> way;
            const int count = model.leapsTo(top, flag, way);
            check(leaps ? count == 1 : roof.side < 3.0f && roof.high < 6.0f ? count == 0 : count == -1, "the way takes it, or there is none");
            check(model.leapsTo(flag, top, way) == -1, "and none leads up");
            int own = 0;
            for (std::size_t j = 0; j < model.m_leaps.size(); ++j)
            {
                const NavmeshJoin& leap = model.m_leaps[j];
                if (model.zoneAt(leap.from.x, leap.from.y, leap.from.z) != above)
                    continue;                                       // from the top of a wall next to it
                ++own;
                const float far = away(leap.from, leap.to);
                const Vec3 along = {(leap.to.x - leap.from.x) / far, 0.0f, (leap.to.z - leap.from.z) / far};
                const float reach = leap.from.x * along.x + leap.from.z * along.z, lands = leap.to.x * along.x + leap.to.z * along.z;
                check(leap.crossing == CrossLeap && !leap.bothWays && reach < roof.side && std::fabs(leap.from.y - roof.high) < 0.3f, "from the roof");
                check(lands > roof.side + 1.0f && std::fabs(leap.to.y) < 0.3f, "to the ground, clear of the wall");
                float metres = -1.0f;
                // As somebody sees it who has run up to a metre from the edge.
                const float on = roof.side - reach - (roof.wall > 0.0f ? 1.2f : 0.3f);
                const Vec3 at = {leap.from.x + along.x * on, leap.from.y, leap.from.z + along.z * on};
                const float over = leapsOver(*model.m_scene, *model.m_additions, at, along, metres);
                check(roof.wall > 0.0f ? over >= roof.wall && metres > 0.3f && metres < 1.2f : over == 0.0f, "what he has to jump over");
            }
            check((own > 0) == leaps, roof.what);
        }

    // With a ledge a metre further down around it: he flies over a narrow one, and has to go on from a wide one.
    for (int wide = 0; wide < 2; ++wide)
    {
        Level level;
        {
            NavmeshScene scene;
            NavmeshShape block, ledge;
            const float side = wide ? 6.6f : 5.4f;
            flat(scene);
            box(block, -5.0f, 0.0f, -5.0f, 5.0f, 20.0f, 5.0f);
            box(ledge, -side, 0.0f, -side, side, 19.0f, side);
            add(scene, block);
            add(scene, ledge);
            level.own = scene.level;
        }
        level.mark(NavmeshMark::Flag, 1, -25.0f, 0.0f, 0.0f);
        Model model;
        std::vector<NavmeshPiece> pieces;
        check(model.load(level, pieces), "a level is made");
        model.open();
        const int roof = model.zoneAt(0.0f, 20.0f, 0.0f), ground = model.zoneAt(-25.0f, 0.0f, 0.0f);
        int own = 0;
        for (std::size_t j = 0; j < model.m_leaps.size(); ++j)
            own += model.zoneAt(model.m_leaps[j].from.x, model.m_leaps[j].from.y, model.m_leaps[j].from.z) == roof;
        check(roof >= 0 && (own > 0) == !wide, wide ? "nobody leaps onto the ledge" : "nor does a narrow one stop him");
        const Vec3 top = {0.0f, 20.0f, 0.0f}, flag = {-25.0f, 0.0f, 0.0f}, near = {4.0f, 20.0f, 0.0f};
        std::vector<WayPoint> way;
        check(wide || model.leapsTo(top, flag, way) == 1, "off the roof");
        check(model.leapsTo(near, flag, way) == 1 && (!wide || std::fabs(way[1].at.y - 19.0f) < 0.3f), "and off the ledge once he is on it");
        // What nobody gets off is laid no more.
        model.setWays([](int, bool) { return false; }, [](int) { return true; });
        model.join();
        check(ground >= 0 && !model.store(BodySoldier).leads(roof, model.zoneAt(-25.0f, 0.0f, 0.0f)), "edges left out");
        model.setWays([](int, bool) { return false; }, [](int edge) { return edge != 0; });
        model.join();
        int laid = 0;
        for (std::size_t j = 0; j < model.store(BodySoldier).joins().size(); ++j)
            laid += model.store(BodySoldier).laid(j) != 0;
        check(laid == 1 && model.leapsTo(near, flag, way) == 1, "one of them back, and the way goes by it");
        model.setWays([](int, bool) { return false; });
        model.join();
        Model fresh;
        check(fresh.load(level, pieces), "a level is made");
        fresh.open();
        bool same = fresh.m_leaps.size() == model.m_leaps.size() && fresh.store(BodySoldier).zones() == model.store(BodySoldier).zones();
        for (std::size_t j = 0; same && j < model.m_leaps.size(); ++j)
            same = fresh.store(BodySoldier).laid(j) == model.store(BodySoldier).laid(j);
        check(same, "all of them back: as if none had ever been out");
    }

    // From what stands on a roof: down onto the roof first, wherever he likes.
    {
        Level level;
        NavmeshScene scene;
        NavmeshShape block, hut;
        flat(scene);
        box(block, -6.0f, 0.0f, -6.0f, 6.0f, 15.0f, 6.0f);
        box(hut, -1.5f, 15.0f, -1.5f, 1.5f, 17.5f, 1.5f);
        add(scene, block);
        add(scene, hut);
        level.own = scene.level;
        level.mark(NavmeshMark::Flag, 1, -25.0f, 0.0f, 0.0f);
        Model model;
        std::vector<NavmeshPiece> pieces;
        check(model.load(level, pieces), "a level is made");
        model.open();
        const Vec3 top = {0.0f, 17.5f, 0.0f}, flag = {-25.0f, 0.0f, 0.0f};
        const int hutAt = model.zoneAt(0.0f, 17.5f, 0.0f), roof = model.zoneAt(4.0f, 15.0f, 0.0f), ground = model.zoneAt(-25.0f, 0.0f, 0.0f);
        const NavmeshStore& store = model.store(BodySoldier);
        check(hutAt >= 0 && roof >= 0 && hutAt != roof && store.leads(roof, ground) && !store.leads(hutAt, ground), "a hut on a roof");
        std::vector<WayPoint> way;
        check(model.leapsTo(top, flag, way) == 1 && way.size() > 2 && way[1].crossing == CrossFall && std::fabs(way[1].at.y - 15.0f) < 0.3f,
              "off the hut, then off the roof");
        NavmeshWays ways;
        ways.open(store, BodySoldier, 0.3f, 0, 16);
        check(ways.steps(top, ground), "it is no trap");
        NavmeshSpot spot;
        check(!store.findLeading(flag, 6.0f, 1.0f, 6.5f, ground, ground, spot), "on the ground there is nothing to step off to");
        const std::vector<int> off = ways.stepsTo(top);
        check(off.size() == 2 && off[0] == roof && off[1] == ground && ways.stepsTo(flag).empty(), "the roof first, then where it leads to");
        model.settings.set("Leaps", 0.0f);
        ways.rest();
        model.open();
        ways.changed();
        check(model.leapsTo(top, flag, way) == -1 && !ways.steps(top, ground), "without the edges it is one");
    }

    // From one roof to the next one below, which leads nowhere else itself.
    Level level;
    {
        NavmeshScene scene;
        NavmeshShape low, high;
        flat(scene);
        box(low, -14.0f, 0.0f, -14.0f, 14.0f, 9.0f, 14.0f);
        box(high, -3.0f, 9.0f, -3.0f, 3.0f, 21.0f, 3.0f);
        add(scene, low);
        add(scene, high);
        level.own = scene.level;
    }
    level.mark(NavmeshMark::Flag, 1, -25.0f, 0.0f, 0.0f);
    Model model;
    std::vector<NavmeshPiece> pieces;
    check(model.load(level, pieces), "a level is made");
    model.open();
    const Vec3 top = {0.0f, 21.0f, 0.0f}, flag = {-25.0f, 0.0f, 0.0f};
    std::vector<WayPoint> way;
    check(model.leapsTo(top, flag, way) == 2, "two, one after the other");
    const std::size_t found = model.m_leaps.size();
    model.open();
    check(found > 0 && model.m_leaps.size() == found && model.leapsTo(top, flag, way) == 2, "looked for once more, as the editor does, they are the same");
    check(!model.load(level, pieces) || model.m_leaps.empty(), "the next level begins without them");

    // Ways laid by hand: the parachute is for those as deep as that.
    NavmeshEdits edits;
    std::string wrong;
    check(edits.add("joinNavmesh", words("13/9/0 18/0/0 fall 0"), wrong) && edits.add("joinNavmesh", words("2/21/0 6/9/0 jump 0"), wrong)
          && edits.add("joinNavmesh", words("-13/9/5 -13/9/9 jump 0"), wrong), "ways laid by hand");
    model.settings.set("Leaps", 0.0f);
    model.edit(edits);
    model.open();
    const std::vector<NavmeshJoin>& joins = model.store(BodySoldier).joins();
    check(joins.size() == 3 && joins[0].crossing == CrossLeap && joins[1].crossing == CrossLeap && joins[2].crossing == CrossJump,
          "a leap where it is deep, and what they say where it is not");
    check(model.leapsTo(top, flag, way) == 2, "they serve who leaves a roof by them");
}

void whatStandsThere()
{
    Level level;
    {
        NavmeshScene scene;
        flat(scene);
        level.own = scene.level;
    }
    level.things.resize(1);
    box(level.things[0], -0.3f, -1.0f, -0.3f, 0.3f, 3.0f, 0.3f);
    const float places[kNavmeshKinds] = {0.0f, -20.0f, -12.0f, -4.0f, 4.0f, 12.0f, 20.0f};
    for (int mode = 0; mode < 3; ++mode)
    {
        Model model;
        std::vector<NavmeshPiece> pieces;
        const char* const names[kNavmeshKinds] = {"", "Flags", "Guns", "Destructibles", "Things", "Parked", "Wrecks"};
        for (int kind = KindFlag; kind < kNavmeshKinds; ++kind)
            check(model.settings.set(names[kind], static_cast<float>(mode)), "a setting for each kind");
        level.there.clear();
        for (int kind = KindFlag; kind < kNavmeshKinds; ++kind)
            level.put(kind, static_cast<NavmeshKind>(kind), places[kind], 0.0f);
        check(model.load(level, pieces), "a level is made");
        model.step(0.0);
        for (int kind = KindFlag; kind < kNavmeshKinds; ++kind)
        {
            check(model.walks(BodySoldier, places[kind], 0.0f) == (mode == 0), "0: nothing of it. 1 and 2: it is gone round");
            check(model.m_counts[kind].there == (mode ? 1 : 0), "and counted");
        }
        // All of them go: what is followed leaves the mesh.
        level.there.clear();
        model.step(20.0);
        for (int kind = KindFlag; kind < kNavmeshKinds; ++kind)
            check(model.walks(BodySoldier, places[kind], 0.0f) == (mode != 1 || kind == KindVehicle || kind == KindWreck),
                  "1: it stays what it was when the game began, but for vehicles and wrecks");
        // Something new of each, away from the old places.
        for (int kind = KindFlag; kind < kNavmeshKinds; ++kind)
            level.put(100 + kind, static_cast<NavmeshKind>(kind), places[kind], 20.0f);
        model.step(21.0);
        for (int kind = KindFlag; kind < kNavmeshKinds; ++kind)
            check(model.walks(BodySoldier, places[kind], 20.0f) == (mode != 2 || kind == KindVehicle || kind == KindWreck),
                  "2: what comes is gone round, vehicles and wrecks not yet");
        model.step(28.0);
        check(model.walks(BodySoldier, places[KindVehicle], 20.0f) == (mode == 0) && model.walks(BodySoldier, places[KindWreck], 20.0f) == (mode == 0),
              "they are once they have stood still for long");
    }

    // Some of it only comes in the first seconds of the game.
    {
        Model model;
        std::vector<NavmeshPiece> pieces;
        model.settings.set("Guns", 1.0f);
        level.there.clear();
        check(model.load(level, pieces), "a level is made");
        model.step(0.0);
        level.put(1, KindGun, 0.0f, 0.0f);
        check(model.step(3.0) > 0 && !model.walks(BodySoldier, 0.0f, 0.0f), "what comes as the game begins is there for good");
        level.there.clear();
        check(model.step(30.0) == 0 && !model.walks(BodySoldier, 0.0f, 0.0f), "even once it is gone");
        check(model.hasThings() && model.settings.set("Follow", 0.0f) && model.step(31.0) > 0 && model.walks(BodySoldier, 0.0f, 0.0f)
                  && !model.hasThings(), "nothing of it is left once nothing is followed any more");
    }

    // A vehicle that goes about leaves no hole behind, and one that somebody drives makes none.
    Model model;
    std::vector<NavmeshPiece> pieces;
    level.there.clear();
    level.put(1, KindVehicle, 0.0f, 0.0f);
    check(model.load(level, pieces), "a level is made");
    model.step(0.0);
    check(!model.walks(BodyTank, 2.0f, 0.0f) && !model.walks(BodySoldier, 0.0f, 0.0f), "a parked vehicle is in the way");
    level.there.clear();
    level.put(1, KindVehicle, 0.0f, 0.0f, true);
    check(model.step(1.0) > 0 && model.walks(BodyTank, 2.0f, 0.0f), "not with somebody at the wheel");
    level.there.clear();
    level.put(1, KindVehicle, 10.0f, 0.0f);
    check(model.step(2.0) == 0 && model.step(7.0) == 0 && model.step(8.5) > 0 && !model.walks(BodyTank, 10.0f, 0.0f), "nor before it stands still");
    level.there[0].place[12] += 0.01f;
    check(model.step(9.0) == 0, "a centimetre is no move");
    const unsigned int version = model.version();
    check(model.step(10.0) == 0 && model.version() == version, "nothing new, nothing made");
}

// What a level asks for in its AI files, and whose mesh each then goes by.
void levelSettings()
{
    NavmeshSettings settings;
    const NavmeshSettings engine;
    check(settings.Generate == 0.0f && settings.Keep == 0.0f && settings.layers == kAllBodies, "nothing is made or kept unless asked for");
    check(settings.unlike(engine, true).empty(), "as the engine has it");
    const std::string plain = settings.shape();
    std::vector<unsigned char> before, after;
    settings.pack(before);
    check(plain.find("Layers") == std::string::npos, "all the bodies: the files made before stay good");
    check(settings.set("Layers", "jeep+tank") && settings.layers == (1 << BodySoldier | 1 << BodyJeep | 1 << BodyTank), "soldiers always have theirs");
    settings.pack(after);
    check(after.size() == before.size() + 1, "another choice is another file");
    check(!settings.set("layers", "bicycle") && settings.layers == (1 << BodySoldier | 1 << BodyJeep | 1 << BodyTank), "no such body: nothing changed");
    settings.set("TankRadius", "2.5");
    settings.set("Generate", "1");
    const std::string all = settings.unlike(engine, true), shapes = settings.unlike(engine, false);
    check(all.find("TankRadius 2.5") != std::string::npos && all.find("Generate 1") != std::string::npos && all.find("Layers ") != std::string::npos,
          "what is not as the engine has it");
    check(shapes.find("Generate") == std::string::npos && shapes.find("TankRadius 2.5") != std::string::npos, "and what of it shapes a mesh");
    NavmeshSettings back;
    back.read(settings.shape());
    check(back.layers == settings.layers && back.TankRadius == settings.TankRadius, "a file brings its bodies with it");
    back.read(plain);
    check(back.layers == kAllBodies, "and an older one has all of them");
    check(navmeshBodyFor(BodyArmour, settings.layers) == BodyTank && navmeshBodyFor(BodyJeep, settings.layers) == BodyJeep, "the next wider one");
    check(navmeshBodyFor(BodyBoat, settings.layers) == -1 && navmeshBodyFor(BodyTank, 1 << BodySoldier | 1 << BodyJeep) == -1
              && navmeshBodyFor(-1, kAllBodies) == -1, "none for a boat, nor one narrower");
}

// Some bodies left out: the others have the very squares they have with all of them.
void someBodies()
{
    Level level;
    NavmeshScene scene;
    flat(scene);
    NavmeshShape crate;
    box(crate, 10.0f, -1.0f, 10.0f, 11.0f, 2.0f, 11.0f);
    add(scene, crate);
    level.own = scene.level;
    Model all, some;
    std::vector<NavmeshPiece> whole, part;
    some.settings.set("Layers", "soldier+tank");
    check(all.load(level, whole) && some.load(level, part), "both are made");
    check(all.mark() != some.mark(), "and kept apart");
    check(part[BodySoldier].tiles == whole[BodySoldier].tiles && part[BodyTank].tiles == whole[BodyTank].tiles, "the same squares");
    std::size_t bytes = 0;
    for (int body = 0; body < kNavmeshBodies; ++body)
        for (std::size_t i = 0; i < part[body].tiles.size() && body != BodySoldier && body != BodyTank; ++i)
            bytes += part[body].tiles[i].size();
    check(bytes == 0, "nothing for the others");
    check(some.walks(BodyTank, -10.0f, -10.0f) && !some.walks(BodyJeep, -10.0f, -10.0f), "a jeep has no mesh");
    some.open();
    std::vector<std::string> flags, vehicles;
    some.unreached(flags, vehicles);
    check(flags.empty() && vehicles.empty(), "no flag, no vehicle, nothing to complain about");
    NavmeshEdits edits;
    std::string wrong;
    edits.add("closeNavmesh", words("-10/0/-10 3"), wrong);
    check(some.edit(edits) > 0 && !some.walks(BodyTank, -10.0f, -10.0f) && !some.walks(BodyJeep, 0.0f, 0.0f), "nor gets one when something changes");

    // The level's own file, as the server writes it.
    Model writer;
    writer.settings.set("Layers", "soldier+tank");
    std::vector<NavmeshPiece> pieces;
    std::vector<NavmeshBox> changes;
    bool made = false;
    writer.readLevel(level);
    writer.prepare(0.0f);
    check(writer.make(pieces, 4, [](int, int) { return true; }, made) && made, "made for the file");
    writer.setEdits(edits, changes);
    check(!changes.empty() && writer.layEdits(pieces, changes, 2, [] {}), "with the changes by hand in it");
    std::vector<unsigned char> file;
    check(writer.pack(pieces, edits, false, file, wrong) && pieces[BodySoldier].tiles.size() == whole[BodySoldier].tiles.size(), "written, and still there");
    NavmeshOwn own;
    check(readOwn(file, own) && own.edits == edits.text(), "it reads back");
    Model game;
    check(game.readLevel(level) && game.prepare(0.0f, own) && game.place(own.pieces), "a game takes it");
    check(!game.walks(BodySoldier, -10.0f, -10.0f) && game.walks(BodySoldier, 0.0f, 0.0f) && !game.walks(BodyJeep, 0.0f, 0.0f), "closed where the hand closed it");
    // The level asks for fewer bodies than the file has, then for more.
    readOwn(file, own);
    Model fewer;
    fewer.settings.set("Layers", "soldier");
    check(fewer.readLevel(level) && fewer.prepare(0.0f, own) && fewer.place(own.pieces) && fewer.walks(BodySoldier, 0.0f, 0.0f)
              && !fewer.walks(BodyTank, 0.0f, 0.0f), "one the level does not want is left out");
}

// Which levels of a mod are to be made, and what is told about it.
void preparation()
{
    using namespace dice::hfe::navmesh;
    const char* const names[] = {"Alpha", "Bravo", "Charlie", "Delta", "Echo"};
    std::vector<LevelFound> found(5);
    for (int i = 0; i < 5; ++i)
    {
        found[i].name = names[i];
        found[i].size = 64;
    }
    found[1].hasMesh = true;
    found[2].size = 0;
    found[3].hasAi = false;
    found[4].isMods = false;
    std::vector<LevelOrder> orders;
    std::vector<LevelProgress> rest;
    choose("all", found, orders, rest);
    check(orders.size() == 1 && orders[0].rank == 0 && !orders[0].named, "all: those without");
    check(rest.size() == 3 && rest[0].state == LevelProgress::Kept && rest[1].state == LevelProgress::Skipped
              && rest[2].state == LevelProgress::Skipped, "one has its own, two have no bots, the other mod's is not spoken of");
    orders.clear();
    rest.clear();
    choose(" bravo, ALPHA,,nowhere,echo", found, orders, rest);
    check(orders.size() == 2 && orders[1].rank == 1 && orders[1].named, "by its name: once more");
    check(rest.size() == 2 && rest[0].state == LevelProgress::Failed && rest[1].state == LevelProgress::Failed && rest[1].name == "nowhere",
          "a name there is not, and one of another mod");
    orders.clear();
    rest.clear();
    choose("all,Bravo", found, orders, rest);
    check(orders.size() == 2 && !orders[0].named && orders[1].named, "all, and that one again");

    Progress progress, back;
    progress.levels.resize(2);
    progress.levels[0].name = "Alpha";
    progress.levels[0].state = LevelProgress::Written;
    progress.levels[0].seconds = 12.5;
    progress.levels[0].bytes = 3u << 20;
    progress.levels[0].flags.push_back("flag\tA:\nno way");
    progress.levels[0].vehicles.push_back("vehicle b");
    progress.levels[0].note = "a note";
    progress.levels[1].name = "Bravo";
    progress.levels[1].state = LevelProgress::Making;
    progress.levels[1].percent = 40;
    const std::string text = progress.text();
    check(back.read(text) && back.levels.size() == 2 && !back.over && back.current() == 1 && back.levels[1].percent == 40, "it reads back");
    check(back.levels[0].flags.size() == 1 && back.levels[0].flags[0] == "flag A: no way" && back.levels[0].vehicles.size() == 1
              && back.levels[0].note == "a note" && back.levels[0].bytes == 3u << 20 && back.levels[0].seconds == 12.5, "all of it");
    std::string dos;
    for (std::size_t i = 0; i < text.size(); ++i)
        dos += text[i] == '\n' ? std::string("\r\n") : std::string(1, text[i]);
    check(Progress().read(dos), "with the line ends of Windows");
    for (std::size_t i = 0; i < text.size(); ++i)
        if (back.read(text.substr(0, i)))
            check(false, "half a file is none");
    check(back.levels.size() == 2 && !back.read("anything\n"), "and changes nothing");
    check(describe(back.levels[0]).find("3.0 MB in 1") != std::string::npos, "one line for people");
    back.giveUp();
    check(back.levels[0].state == LevelProgress::Written && back.levels[1].state == LevelProgress::Skipped && back.current() < 0
              && !back.levels[1].note.empty(), "stopped: what is done stays done");
    Progress told;
    check(back.over && back.stopped && told.read(back.text()) && told.over && told.stopped, "and whoever reads it knows");
    told.stopped = false;
    check(back.read(told.text()) && back.over && !back.stopped, "unlike one that came to its end");

    check(selectsMeshes("rem x\r\n  aiSettings.navigationSystem\tADVANCED\r\n"), "a mod that goes by the mesh");
    check(!selectsMeshes("") && !selectsMeshes("rem aiSettings.navigationSystem Advanced\n") && !selectsMeshes("aiSettings.navigationSystem\n"),
          "and one that does not");
    check(!selectsMeshes("aiSettings.navigationSystem Advanced\naiSettings.navigationSystem Legacy"), "the last line counts");
}

void editedModel()
{
    Level level;
    {
        NavmeshScene scene;
        flat(scene);
        NavmeshShape crate;
        box(crate, 10.0f, -1.0f, 10.0f, 11.0f, 2.0f, 11.0f);
        add(scene, crate);
        scene.level.solids.back().name = "Big_Crate";
        level.own = scene.level;
    }
    Model model;
    std::vector<NavmeshPiece> pieces;
    check(model.load(level, pieces) && model.walks(BodySoldier, -10.0f, -10.0f) && !model.walks(BodySoldier, 10.5f, 10.5f), "a level is made");
    const unsigned long long key = model.mark();
    NavmeshEdits edits;
    std::string wrong;
    edits.add("closeNavmesh", words("-10/0/-10 3"), wrong);
    check(model.edit(edits) > 0 && !model.walks(BodySoldier, -10.0f, -10.0f), "a change by hand while it is there");
    check(model.mark() == key, "does not make the kept file another one");
    edits.add("ignoreNavmesh", words("big_crate"), wrong);
    check(model.edit(edits) > 0 && model.walks(BodySoldier, 10.5f, 10.5f), "an object left out");
    check(model.edit(NavmeshEdits()) > 0 && model.walks(BodySoldier, -10.0f, -10.0f) && !model.walks(BodySoldier, 10.5f, 10.5f), "and all of it undone");
    // Whom an added way serves: there is no water here, and no tank stands that close to the crate.
    {
        NavmeshEdits ways;
        check(ways.add("joinNavmesh", words("-6/0/-10 -6/0/-4 walk 1 all"), wrong) && ways.add("joinNavmesh", words("-2/0/-10 -2/30/-4 jump 0 all"), wrong)
                  && ways.add("joinNavmesh", words("9.2/0/10.5 4/0/10.5 walk 1 tank+soldier"), wrong)
                  && ways.add("joinNavmesh", words("2/0/-10 2/0/-4 jump 0 tank"), wrong), "four ways are added");
        const int nowhere = model.idle(ways);
        const int land = kAllBodies & ~(1 << BodyBoat), expected[4][2] = {{land, land}, {0, 0}, {1 << BodySoldier, 1 << BodySoldier}, {1 << BodyTank, 0}};
        for (std::size_t i = 0; i < 4; ++i)
        {
            int back = 0;
            const int there = model.servedBy(i, back);
            check(there == expected[i][0] && back == expected[i][1], "each serves those who find a floor at both its ends");
        }
        check(nowhere == 1, "and the log names the one that serves nobody");
        check(model.idle(NavmeshEdits()) == 0, "they are gone");
    }
    std::vector<NavmeshPiece> fresh;
    check(model.edit(edits) > 0, "once more");

    // The level's own file.
    NavmeshOwn own, back;
    own.shape = model.settings.shape();
    own.edits = edits.text();
    own.traces.take(model.scene());
    own.pieces = pieces;
    std::vector<unsigned char> file;
    writeOwn(own, file);
    check(readOwn(file, back) && back.shape == own.shape && back.edits == own.edits && back.pieces.size() == pieces.size()
              && back.pieces[BodyTank].tiles == pieces[BodyTank].tiles, "the level's own file gives back what was written");
    std::vector<NavmeshBox> changes;
    check(back.traces.compare(model.scene(), changes) == 0 && changes.empty(), "nothing has changed since");
    for (std::size_t i = 0; i < file.size(); i += 97)
    {
        std::vector<unsigned char> bad = file;
        bad[i] ^= 4;
        if (readOwn(bad, back))
            check(false, "a damaged file is refused");
    }
    check(!readOwn(std::vector<unsigned char>(file.begin(), file.begin() + 40), back) && !readOwn(std::vector<unsigned char>(), back), "or one cut short");
    NavmeshSettings other;
    other.set("VehicleCell", 0.4f);
    other.read(own.shape);
    check(other.VehicleCell == model.settings.VehicleCell, "its settings come with it");
    other.read(own.shape + "Generate 0\nFollow 0\nSearchThreads 0\nnothing\n");
    check(other.Generate == 0.0f && other.Follow == 1.0f && other.SearchThreads == model.settings.SearchThreads, "and none that shapes no mesh");
    {
        // Bodies in each other's place, or one missing; one made for another ground.
        NavmeshOwn bad = own;
        std::swap(bad.pieces[BodyJeep], bad.pieces[BodyTank]);
        writeOwn(bad, file);
        check(!readOwn(file, back), "one body's mesh in place of another's is refused");
        bad = own;
        bad.pieces.pop_back();
        writeOwn(bad, file);
        check(!readOwn(file, back), "and so is one without a boat's");
        Level wider = level;
        wider.own.ground.width -= 8;
        std::vector<float> heights;
        for (int z = 0; z < kSide; ++z)
            heights.insert(heights.end(), level.own.ground.heights.begin() + z * kSide, level.own.ground.heights.begin() + z * kSide + kSide - 8);
        wider.own.ground.heights = heights;
        wider.own.ground.materials.resize((kSide - 9) * (kSide - 1));
        wider.own.ground.water.resize(1);
        Model elsewhere;
        elsewhere.settings.set("VehicleCell", 0.4f);
        check(elsewhere.readLevel(wider) && !elsewhere.prepare(0.0f, own) && elsewhere.settings.VehicleCell == 0.4f, "another ground, and its own settings back");
        elsewhere.prepare(0.0f);
        check(!elsewhere.fits(own.pieces) && model.fits(own.pieces), "the squares lie elsewhere");
        writeOwn(own, file);
    }

    // The level has been changed since: one object moved, one new, a piece of ground raised.
    level.own.solids[0].place[12] += 0.5f;
    level.own.solids.push_back(at(0, -20.0f, 0.0f, -20.0f));
    level.own.ground.heights[5 * kSide + 30] += 3.0f;
    Model since;
    check(since.readLevel(level), "the same level, later");
    since.prepare(0.0f);
    changes.clear();
    check(readOwn(file, back) && back.traces.compare(since.scene(), changes) == 4, "two places of the one, the new one, the ground");
    bool covers[3] = {false, false, false};
    const float where[3][2] = {{10.5f, 10.5f}, {-9.5f, -9.5f}, {28.0f, -22.0f}};
    for (std::size_t i = 0; i < changes.size(); ++i)
        for (int j = 0; j < 3; ++j)
            covers[j] = covers[j] || (changes[i].low.x <= where[j][0] && changes[i].high.x >= where[j][0] && changes[i].low.z <= where[j][1]
                                      && changes[i].high.z >= where[j][1]);
    check(covers[0] && covers[1] && covers[2], "and where that is");
    {
        // What lies in the same place and no longer is the same: the water, how well the ground holds, what an object is made of.
        Level other = level;
        Model before, after;
        NavmeshTraces was;
        before.readLevel(other);
        was.take(before.scene());
        const auto changed = [&]() { after.readLevel(other); changes.clear(); return was.compare(after.scene(), changes); };
        check(changed() == 0, "as it was");
        other.own.ground.heights[7 * kSide + 7] += 0.02f;
        check(changed() == 0, "two centimetres are no change");
        other.own.ground.heights[7 * kSide + 7] += 0.1f;
        check(changed() == 1, "a decimetre is one");
        other = level;
        other.own.ground.materials[10 * (kSide - 1) + 10] = 2;
        check(changed() == 1, "a patch of ice");
        other = level;
        other.own.ground.water.assign(1, 4.0f);
        check(changed() == ((kSide - 1 + 7) / 8) * ((kSide - 1 + 7) / 8), "the water over all of it");
        other = level;
        other.own.shapes[0].points[0].y += 1.0f;
        check(changed() == 4, "two objects of another shape, before and after");
    }

    // It can be stopped.
    Model stopped;
    std::vector<NavmeshPiece> none;
    bool whole = true;
    stopped.readLevel(level);
    stopped.prepare(0.0f);
    check(!stopped.make(none, 2, [](int, int) { return false; }, whole) && !whole, "making it can be given up");
}

// ---- at the wheel

struct Block { float lowX, lowZ, highX, highZ; };

// As they answer to their controls in the game, measured there: radius of the bend with the wheels hard over, seconds until most of
// it is there, what the whole throttle gives, and what they lose with their speed and in any case, in metres per square second.
struct Machine
{
    const char* name;
    int body;
    DriveHull hull;
    float radius, steers, pulls, drags, holds;
    float lags;                         // seconds before it pulls the other way
};
const Machine kMachines[] = {
    {"jeep", BodyJeep, {4.1f, 0.9f, 0.97f, 6.0f, false}, 5.5f, 0.65f, 7.5f, 0.3f, 0.3f, 0.0f},
    {"light armour", BodyArmour, {5.2f, 1.2f, 1.26f, 7.4f, false}, 7.2f, 0.65f, 5.2f, 0.36f, 0.3f, 0.0f},
    {"armour", BodyArmour, {5.4f, 1.3f, 1.43f, 12.4f, false}, 11.5f, 0.7f, 6.5f, 0.38f, 0.3f, 0.0f},
    {"tank", BodyTank, {3.8f, 4.1f, 1.75f, 5.0f, true}, 0.0f, 0.6f, 7.0f, 0.04f, 4.5f, 0.5f},
};

struct Driven
{
    const Machine* machine;
    DriveState state;
    float steer, pulls, lags;           // which way it pulls, and the seconds until it does
    NavmeshPilot pilot;
    Vec3 goal;
    unsigned int number;
    bool arrived;
    int touches, backs;
    float seconds, least;               // until it was there; the nearest it came to a block
    float east;                         // the farthest its middle has been that way
    int anew;                           // how often it has looked for a way round a place it did not get through
    float lost;                         // when it gave up, 0 before
    float follows;                      // seconds between two ways to a goal on the move, 0 for one that stands
};

void corners(const DriveHull& hull, const DrivePose& pose, float (&x)[4], float (&z)[4])
{
    const float along[4] = {hull.front, hull.front, -hull.rear, -hull.rear}, side[4] = {-hull.half, hull.half, hull.half, -hull.half};
    for (int i = 0; i < 4; ++i)
    {
        x[i] = pose.at.x + pose.x * along[i] + pose.z * side[i];
        z[i] = pose.at.z + pose.z * along[i] - pose.x * side[i];
    }
}

// How far apart two four-sided shapes are along the best of their sides, below zero when they overlap.
float gap(const float (&ax)[4], const float (&az)[4], const float (&bx)[4], const float (&bz)[4])
{
    float best = -1e9f;
    for (int side = 0; side < 4; ++side)
    {
        const float* const x = side < 2 ? ax : bx; const float* const z = side < 2 ? az : bz;
        const int i = side % 2;
        const float dx = x[i + 1] - x[i], dz = z[i + 1] - z[i], length = std::sqrt(dx * dx + dz * dz), nx = dz / length, nz = -dx / length;
        float lowA = 1e9f, highA = -1e9f, lowB = 1e9f, highB = -1e9f;
        for (int j = 0; j < 4; ++j)
        {
            const float a = ax[j] * nx + az[j] * nz, b = bx[j] * nx + bz[j] * nz;
            lowA = std::min(lowA, a); highA = std::max(highA, a); lowB = std::min(lowB, b); highB = std::max(highB, b);
        }
        best = std::max(best, std::max(lowA - highB, lowB - highA));
    }
    return best;
}

float clear(const DriveHull& hull, const DrivePose& pose, const std::vector<Block>& blocks)
{
    float ax[4], az[4], least = 1e9f;
    corners(hull, pose, ax, az);
    for (std::size_t i = 0; i < blocks.size(); ++i)
    {
        const Block& b = blocks[i];
        const float bx[4] = {b.lowX, b.highX, b.highX, b.lowX}, bz[4] = {b.lowZ, b.lowZ, b.highZ, b.highZ};
        least = std::min(least, gap(ax, az, bx, bz));
    }
    return least;
}

float toward(float from, float to, float most) { return from + std::max(-most, std::min(most, to - from)); }

// A thirtieth of a second further.
void roll(Driven& one, float throttle, float turn, const std::vector<Block>& blocks)
{
    const float frame = 1.0f / 30.0f;
    const Machine& machine = *one.machine;
    DriveState& state = one.state;
    const float pulls = throttle > 0.05f ? 1.0f : throttle < -0.05f ? -1.0f : 0.0f;
    if (pulls != 0.0f && pulls != one.pulls)
    {
        one.pulls = pulls;
        one.lags = machine.lags;
    }
    one.lags -= frame;
    if (one.lags > 0.0f)
        throttle = turn = 0.0f;
    const bool creeps = std::fabs(state.speed) < 1.0f, brakes = creeps && std::fabs(throttle) < 0.05f;
    if (std::fabs(throttle) < 0.5f && std::fabs(state.speed) < 0.1f)
        throttle = 0.0f;                                        // that little does not get it off the place
    if (!machine.hull.tracked && creeps && throttle < 0.0f && throttle >= -0.5f && state.speed > -0.1f)
        throttle = 0.0f;                                        // nor into its reverse gear, and it rolls on
    const float turns = machine.hull.tracked ? 1.0f - 0.4f * std::min(1.0f, std::fabs(state.yaw)) : 1.0f;
    state.speed += (throttle * machine.pulls * turns - machine.drags * state.speed) * frame;
    state.speed = toward(state.speed, 0.0f, (brakes ? 5.0f : machine.holds) * frame);
    if (machine.hull.tracked)
    {
        const float way = throttle > 0.15f ? 1.0f : throttle < -0.15f ? -1.0f : 0.0f;
        state.yaw += (turn * way - state.yaw) * frame / machine.steers;
    }
    else
    {
        one.steer += (turn - one.steer) * frame / machine.steers;
        state.yaw = state.speed * one.steer / machine.radius;
        const float most = 7.0f / std::max(1.0f, std::fabs(state.speed));
        state.yaw = std::max(-most, std::min(most, state.yaw));
    }
    DrivePose next = state.pose;
    const float angle = std::atan2(next.x, next.z) + state.yaw * frame;
    next.x = std::sin(angle);
    next.z = std::cos(angle);
    next.at.x += next.x * state.speed * frame;
    next.at.z += next.z * state.speed * frame;
    const float room = clear(machine.hull, next, blocks);
    one.least = std::min(one.least, room);
    if (room < 0.0f && room < clear(machine.hull, state.pose, blocks))
    {
        ++one.touches;
        state.speed = one.touches % 2 ? 0.5f : -0.4f;           // who presses against a wall shakes
        state.yaw = one.touches % 2 ? 0.3f : -0.3f;
        return;
    }
    state.pose = next;
}

struct Road
{
    World world;
    std::vector<Block> blocks;          // on the mesh, and where they stop him
    NavmeshWays ways[kNavmeshBodies];
    std::vector<Driven> all;
    std::vector<DriveOther> parked;
    double time;

    Road() : time(0.0) {}

    void wall(float lowX, float lowZ, float highX, float highZ)
    {
        const Block block = {lowX, lowZ, highX, highZ};
        blocks.push_back(block);
        NavmeshShape shape;
        box(shape, lowX, -1.0f, lowZ, highX, 3.0f, highZ);
        add(world.scene, shape);
    }
    void build(int threads = 0)
    {
        world.build();
        for (int body = BodyJeep; body <= BodyTank; ++body)
            ways[body].open(world.stores[body], body, world.builder->radiusOf(body), threads, 16);
    }
    // `angle`: 0 along z, to the right from there.
    bool put(int machine, float x, float z, float angle, float toX, float toZ, float speed = 0.0f)
    {
        Driven one;
        one.machine = &kMachines[machine];
        const DrivePose pose = {{x, 0.0f, z}, std::sin(angle), std::cos(angle)};
        one.state.pose = pose;
        one.state.speed = speed;
        one.state.yaw = one.steer = one.seconds = one.pulls = one.lags = 0.0f;
        one.goal = {toX, 0.0f, toZ};
        one.number = static_cast<unsigned int>(all.size()) + 1;
        one.arrived = false;
        one.touches = one.backs = 0;
        one.least = 1e9f;
        one.east = x;
        one.anew = 0;
        one.lost = one.follows = 0.0f;
        std::vector<WayPoint> way;
        const bool found = goes(ways[one.machine->body], pose.at, one.goal, way);
        one.pilot.take(way);
        all.push_back(one);
        return found;
    }
    // Until all are there, or that many seconds.
    void run(float seconds)
    {
        for (int frame = 0; frame < seconds * 30.0f; ++frame, time += 1.0 / 30.0)
        {
            bool done = true;
            for (int body = BodyJeep; body <= BodyTank; ++body)
                ways[body].update(time);
            for (std::size_t i = 0; i < all.size(); ++i)
            {
                Driven& one = all[i];
                PilotView view;
                view.who = one.number;
                view.hull = one.machine->hull;
                view.state = one.state;
                view.fastest = 10.0f;
                view.near = 3.0f;
                view.time = time;
                view.others = parked;
                std::vector<Block> solid = blocks;
                for (std::size_t j = 0; j < all.size(); ++j)
                {
                    if (j == i)
                        continue;
                    const DriveState& state = all[j].state;
                    const DriveHull& hull = all[j].machine->hull;
                    const DriveOther other = {{state.pose, hull.front, hull.rear, hull.half}, state.pose.x * state.speed, state.pose.z * state.speed, all[j].number};
                    view.others.push_back(other);
                }
                float throttle, turn;
                const int gear = one.pilot.follower().gear();
                if (one.lost > 0.0f)
                    continue;
                const NavmeshPilot::Answer answer = one.pilot.drive(ways[one.machine->body], one.number, view, throttle, turn);
                one.arrived = answer == NavmeshPilot::Arrived;
                one.anew += answer == NavmeshPilot::Elsewhere;
                one.lost = answer == NavmeshPilot::Lost ? one.seconds : 0.0f;
                std::vector<WayPoint> other;
                if ((answer == NavmeshPilot::Elsewhere || (one.follows > 0.0f && std::fmod(one.seconds, one.follows) < 1.0f / 30.0f))
                    && goes(ways[one.machine->body], one.state.pose.at, one.goal, other, 0, one.number))
                    one.pilot.take(other);
                one.backs += gear > 0 && one.pilot.follower().gear() < 0;
                one.seconds += one.arrived ? 0.0f : 1.0f / 30.0f;
                done = done && one.arrived && std::fabs(one.state.speed) < 0.5f;
                roll(one, throttle, turn, solid);
                one.east = std::max(one.east, one.state.pose.at.x);
                if (std::getenv("DRIVE"))
                {
                    const std::vector<DriveStep>& steps = one.pilot.follower().plan().steps;
                    static float shown = 0.0f;
                    if (!steps.empty() && shown != steps[0].pose.at.x + steps.back().pose.at.z + steps.size())
                    {
                        shown = steps[0].pose.at.x + steps.back().pose.at.z + steps.size();
                        std::printf("PLAN;%d;%.2f;%d", one.number, view.time, one.pilot.follower().plan().whole ? 1 : 0);
                        for (std::size_t j = 0; j < steps.size(); ++j)
                            std::printf(";%.1f,%.1f,%d,%.2f", steps[j].pose.at.x, steps[j].pose.at.z, steps[j].gear, steps[j].bend);
                        std::printf("\n");
                    }
                    std::printf("%d;%.2f;%.2f;%.2f;%.3f;%.2f;%.2f;%.2f;%.2f;%d\n", one.number, view.time, one.state.pose.at.x, one.state.pose.at.z, std::atan2(one.state.pose.x, one.state.pose.z), one.state.speed, one.state.yaw, throttle, turn, one.pilot.follower().gear());
                }
            }
            if (done)
                break;
        }
        for (int body = BodyJeep; std::getenv("TELL") && seconds > 1.0f && body <= BodyTank; ++body)
            if (const int count = ways[body].stats.drives)
                std::printf("    %d searches, %d in vain, %d poses each, %.0f us each, %.0f at worst\n", count, ways[body].stats.stuck,
                            ways[body].stats.polygons / count, ways[body].stats.microseconds / count, ways[body].stats.worst);
    }
};

void told(const char* where, const Driven& one, float seconds, bool touches = false)
{
    if (std::getenv("TELL"))
        std::printf("  (%d bumps) ", one.pilot.bumps());
    char text[200];
    if (std::getenv("DRIVE"))
        std::printf("END;%s;%s\n", where, one.machine->name);
    std::snprintf(text, sizeof(text), "%s, the %s: %s after %.1f s at %.1f/%.1f, %d touches, backed up %d times, nearest %.2f", where, one.machine->name,
                  one.arrived ? "there" : "not there", one.seconds, one.state.pose.at.x, one.state.pose.at.z, one.touches, one.backs, one.least);
    if (std::getenv("TELL"))
        std::printf("%s\n", text);
    check(one.arrived && one.seconds < seconds && (touches || !one.touches), text);
}

// The combat area ends at x = 5.
void limitOf(World& world)
{
    NavmeshLimit limit;
    const Vec2 corners[] = {{-40.0f, -40.0f}, {5.0f, -40.0f}, {5.0f, 40.0f}, {-40.0f, 40.0f}};
    limit.corners.assign(corners, corners + 4);
    limit.excludes = false;
    limit.ground = true;
    world.additions.limits.push_back(limit);
}

// One drive, told by where it was in each frame.
std::vector<float> courseOf(int machine, int threads)
{
    Road road;
    limitOf(road.world);
    road.wall(-12.0f, -2.0f, -8.0f, 2.0f);
    road.build(threads);
    road.put(machine, 16.0f, 1.0f, 1.57f, -24.0f, 1.0f);
    std::vector<float> course;
    for (int i = 0; i < 40 * 30 && !road.all[0].arrived; ++i)
    {
        road.run(1.0f / 30.0f);
        course.push_back(road.all[0].state.pose.at.x);
        course.push_back(road.all[0].state.pose.at.z);
    }
    return course;
}

void drivesOutside()
{
    for (int machine = 0; machine < 4; ++machine)
    {
        {
            Road road;
            limitOf(road.world);
            road.build();
            check(road.put(machine, 18.0f, 0.0f, 1.57f, -20.0f, 0.0f), "there is a way back into the combat area");
            road.run(40.0f);
            told("back into the combat area", road.all[0], 16.0f);
            road.all.clear();
            road.put(machine, -2.0f, -20.0f, 1.57f, -2.0f, 20.0f, 3.0f);
            road.run(40.0f);
            told("along its limit", road.all[0], 16.0f);
            char text[100];
            std::snprintf(text, sizeof(text), "the %s stays within: %.2f at most", road.all[0].machine->name, road.all[0].east);
            check(road.all[0].east < 5.0f, text);
        }
        {
            // What the game's own thread is asked does not depend on which searches it has helped with before.
            const std::vector<float> first = courseOf(machine, 0);
            for (int i = 0; i < 3; ++i)
                check(courseOf(machine, i) == first, "the same drive, whoever looks for the way");
        }
        {
            // Pushed off the mesh, with another one in its way.
            Road road;
            road.world.edit("closeNavmesh", "0/0/-24 3");
            road.build();
            const DriveOther wreck = {{{{0.0f, 0.0f, -6.0f}, 1.0f, 0.0f}, 2.5f, 2.5f, 1.2f}, 0.0f, 0.0f, 0};
            const Block solid = {-2.5f, -7.2f, 2.5f, -4.8f};
            road.parked.push_back(wreck);
            check(road.put(machine, 0.0f, -23.0f, 0.0f, 0.0f, 20.0f), "there is a way back onto the mesh");
            road.blocks.push_back(solid);
            road.run(40.0f);
            told("from beside the mesh round one that stands there", road.all[0], 20.0f);
        }
    }

    // Told to wait, it waits: a tank as well, whose tracks turn it only when they run.
    Road road;
    road.build();
    NavmeshWays& ways = road.ways[BodyTank];
    for (int behind = 0; behind < 2; ++behind)
    {
        DriveAsk ask;
        ask.hull = kMachines[3].hull;
        const DrivePose from = {{0.0f, 0.0f, 0.0f}, 0.0f, 1.0f};
        ask.from = from;
        ask.speed = 0.0f;
        ask.gear = 0;
        ask.way.push_back(from.at);
        ask.way.push_back(behind ? Vec3{0.0f, 0.0f, -20.0f} : Vec3{8.0f, 0.0f, 20.0f});
        ask.ends = true;
        ask.near = 2.0f;
        DrivePlan plan;
        ways.drive(1, ask);
        ways.update(road.time += 1.0);
        check(ways.driven(1, plan) == NavmeshWays::Found && plan.whole && plan.ends && !plan.outside, "a tank's way");
        DriveFollower follower;
        follower.take(plan);
        const DriveState state = {{{0.0f, 0.0f, 0.0f}, behind ? 0.0f : -0.6f, behind ? 1.0f : 0.8f}, 0.0f, 0.0f};
        float throttle, turn;
        check(follower.follow(ask.hull, state, 0.0f, 0.033f, throttle, turn) && std::fabs(throttle) < 0.01f, "a tank that is to wait stands still");
        check(follower.follow(ask.hull, state, 8.0f, 0.033f, throttle, turn) && std::fabs(throttle) > 0.5f, "and goes when it may");
    }

    // Who takes the wheel asks for himself: what the one before him was looking for does not count.
    DriveAsk ask;
    ask.hull = kMachines[0].hull;
    ask.speed = 0.0f;
    ask.gear = 0;
    ask.ends = true;
    ask.near = 2.0f;
    DrivePlan plan;
    NavmeshWays& jeeps = road.ways[BodyJeep];
    for (int i = 0; i < 2; ++i)
    {
        const DrivePose from = {{i ? -20.0f : 20.0f, 0.0f, 0.0f}, 0.0f, 1.0f};
        ask.from = from;
        ask.way.assign(1, from.at);
        ask.way.push_back(Vec3{from.at.x, 0.0f, 20.0f});
        jeeps.drive(5, ask);
    }
    check(jeeps.driven(5, plan) == NavmeshWays::Searching, "no answer before its time");
    jeeps.update(road.time += 1.0);
    check(jeeps.driven(5, plan) == NavmeshWays::Found && plan.steps[0].pose.at.x < 0.0f, "the last question is the one that is answered");
    check(jeeps.driven(5, plan) == NavmeshWays::None, "once");
    jeeps.drive(5, ask);
    jeeps.forgetDrive(5);
    jeeps.update(road.time += 1.0);
    check(jeeps.driven(5, plan) == NavmeshWays::None, "and not when it has been forgotten");

    // He has pressed for a second without getting anywhere, then somebody else has the wheel for a while.
    NavmeshPilot pilot;
    std::vector<WayPoint> way;
    const DriveState stands = {{{-10.0f, 0.0f, -10.0f}, 0.0f, 1.0f}, 0.0f, 0.0f};
    check(goes(jeeps, stands.pose.at, {-10.0f, 0.0f, 20.0f}, way), "a way");
    pilot.take(way);
    PilotView view;
    view.who = 1;
    view.hull = kMachines[0].hull;
    view.state = stands;
    view.fastest = 10.0f;
    view.near = 3.0f;
    float throttle = 0.0f, turn;
    for (int i = 0; i < 300; ++i)
    {
        view.time = road.time += 1.0 / 30.0;
        jeeps.update(view.time);
        if (i < 45 || i > 285)
            pilot.drive(jeeps, 9, view, throttle, turn);
    }
    check(throttle > 0.3f && pilot.bumps() == 0, "he has run into nothing while another one had the wheel");
    for (int i = 0; i < 90; ++i)
    {
        view.time = road.time += 1.0 / 30.0;
        jeeps.update(view.time);
        pilot.drive(jeeps, 9, view, throttle, turn);
    }
    check(pilot.bumps() > 0, "pressing on in vain he has");
}

// Where he does not get through, whatever the mesh says.
void drivesInVain()
{
    char text[200];
    {
        NavmeshWays ways;
        World world;
        world.build();
        ways.open(world.stores[BodyJeep], BodyJeep, world.builder->radiusOf(BodyJeep), 0, 16);
        ways.update(100.0);
        check(ways.shun(1, {0.0f, 0.0f, 0.0f}, 120.0) && !ways.shun(1, {1.0f, 0.0f, 1.0f}, 120.0) && ways.shun(1, {4.0f, 0.0f, 0.0f}, 120.0)
              && ways.shun(2, {0.0f, 0.0f, 0.0f}, 120.0), "the same place twice is no news, for the same one");
        ways.update(221.0);
        check(ways.shun(1, {0.0f, 0.0f, 0.0f}, 120.0), "after two minutes it is");
        ways.update(1.0);
        check(ways.shun(1, {0.0f, 0.0f, 0.0f}, 120.0), "and in another round");
    }
    for (int machine = 0; machine < 4; ++machine)
    {
        for (int back = 0; back < 2; ++back)
        {
            // In front of something the mesh does not know he is sent back, or on to another place behind it.
            Road road;
            road.wall(-5.5f, -30.0f, -4.5f, 30.0f);
            road.wall(4.5f, -30.0f, 5.5f, 30.0f);
            road.build();
            road.put(machine, 0.0f, -12.0f, 0.0f, 0.0f, 24.0f);
            const Block solid = {-4.5f, 4.0f, 4.5f, 5.0f};
            road.blocks.push_back(solid);
            road.run(25.0f);
            Driven& one = road.all[0];
            const float until = one.seconds;
            check(one.lost == 0.0f && until > 24.0f, "he has not given up yet");
            one.goal.z = back ? -26.0f : 12.0f;
            std::vector<WayPoint> way;
            check(goes(road.ways[one.machine->body], one.state.pose.at, one.goal, way, 0, one.number), "there is a way to the other place");
            one.pilot.take(way, true);
            road.run(60.0f);
            std::snprintf(text, sizeof(text), "in front of something, sent %s, the %s: %s %.1f s later", back ? "back" : "on", one.machine->name,
                          one.arrived ? "there" : one.lost > 0.0f ? "gives up" : "neither there nor given up",
                          (one.lost > 0.0f ? one.lost : one.seconds) - until);
            if (std::getenv("TELL"))
                std::printf("%s\n", text);
            check(back ? one.arrived && one.seconds - until < 45.0f : one.lost > 0.0f && one.lost - until < 15.0f, text);
        }
        {
            // Shut in before and behind by what the mesh does not know, and sent to and fro all the time.
            Road road;
            road.wall(-5.5f, -30.0f, -4.5f, 30.0f);
            road.wall(4.5f, -30.0f, 5.5f, 30.0f);
            road.build();
            road.put(machine, 0.0f, 0.0f, 0.0f, 0.0f, 24.0f);
            const Block front = {-4.5f, 5.0f, 4.5f, 6.0f}, behind = {-4.5f, -6.0f, 4.5f, -5.0f};
            road.blocks.push_back(front);
            road.blocks.push_back(behind);
            Driven& one = road.all[0];
            for (int i = 0; i < 40 && one.lost == 0.0f; ++i)
            {
                road.run(5.0f);
                one.goal.z = i % 2 ? 24.0f : -24.0f;
                std::vector<WayPoint> way;
                if (one.lost == 0.0f && goes(road.ways[one.machine->body], one.state.pose.at, one.goal, way, 0, one.number))
                    one.pilot.take(way, true);
            }
            std::snprintf(text, sizeof(text), "shut in and sent to and fro, the %s: gives up after %.1f s, %d other ways, %d bumps", one.machine->name,
                          one.lost, one.anew, one.pilot.bumps());
            if (std::getenv("TELL"))
                std::printf("%s\n", text);
            check(one.lost > 20.0f && one.lost < 100.0f, text);
        }
        {
            // Behind somebody at the wheel who does not move on.
            Road road;
            road.wall(-31.0f, -2.0f, -3.0f, 12.0f);
            road.wall(3.0f, -2.0f, 31.0f, 12.0f);
            road.build();
            const DriveOther other = {{{{0.0f, 0.0f, 4.0f}, 0.0f, 1.0f}, 3.0f, 3.0f, 1.5f}, 0.0f, 0.0f, 99};
            road.parked.push_back(other);
            const Block solid = {-1.5f, 1.0f, 1.5f, 7.0f};
            road.blocks.push_back(solid);
            check(road.put(machine, 0.0f, -20.0f, 0.0f, 0.0f, 24.0f), "there is a way through the gate");
            road.run(100.0f);
            const Driven& one = road.all[0];
            std::snprintf(text, sizeof(text), "behind somebody at the wheel, the %s: gives up after %.1f s, %d other ways", one.machine->name, one.lost, one.anew);
            if (std::getenv("TELL"))
                std::printf("%s\n", text);
            check(one.lost > 55.0f && one.lost < 80.0f && one.anew < 4, text);
        }
        for (int follows = 0; follows < 2; ++follows)
        {
            // A street with something across it that the mesh does not know, and no other way. Then the same after somebody who moves.
            Road road;
            road.wall(-5.5f, -30.0f, -4.5f, 30.0f);
            road.wall(4.5f, -30.0f, 5.5f, 30.0f);
            road.build();
            road.put(machine, 0.0f, -20.0f, 0.0f, 0.0f, 24.0f);
            road.all[0].follows = follows * 1.0f;
            const Block solid = {-4.5f, 4.0f, 4.5f, 5.0f};
            road.blocks.push_back(solid);
            road.run(90.0f);
            const Driven& one = road.all[0];
            const int searches = road.ways[one.machine->body].stats.drives;
            std::snprintf(text, sizeof(text), "a street that is closed%s, the %s: gives up after %.1f s, %d searches, %d other ways, %d bumps",
                          follows ? " (2)" : "", one.machine->name, one.lost, searches, one.anew, one.pilot.bumps());
            if (std::getenv("TELL"))
                std::printf("%s\n", text);
            // After somebody who moves he looks anew with each of that one's steps, and gets about more.
            check(one.lost > 20.0f && one.lost < (follows ? 100.0f : 45.0f) && searches < (follows ? 100 : 25) && one.state.pose.at.z < 4.0f, text);
        }
        {
            // Two gates in a wall, both closed in the same manner.
            Road road;
            road.wall(-31.0f, 0.0f, -15.0f, 1.0f);
            road.wall(-7.0f, 0.0f, 7.0f, 1.0f);
            road.wall(15.0f, 0.0f, 31.0f, 1.0f);
            road.build();
            road.put(machine, -3.0f, -20.0f, 0.0f, -3.0f, 24.0f);
            const Block left = {-15.0f, 0.0f, -7.0f, 1.0f}, right = {7.0f, 0.0f, 15.0f, 1.0f};
            road.blocks.push_back(left);
            road.blocks.push_back(right);
            road.run(240.0f);
            const Driven& one = road.all[0];
            std::snprintf(text, sizeof(text), "two gates that are closed, the %s: gives up after %.1f s, %d other ways, %d bumps, as far as %.1f",
                          one.machine->name, one.lost, one.anew, one.pilot.bumps(), one.east);
            if (std::getenv("TELL"))
                std::printf("%s\n", text);
            check(one.lost > 20.0f && one.lost < 200.0f && one.anew > 1 && one.east > 5.0f, text);
        }
        {
            // One of them closed: through the other one.
            Road road;
            road.wall(-31.0f, 0.0f, -15.0f, 1.0f);
            road.wall(-7.0f, 0.0f, 7.0f, 1.0f);
            road.wall(15.0f, 0.0f, 31.0f, 1.0f);
            road.build();
            road.put(machine, 4.0f, -20.0f, 0.0f, 4.0f, 24.0f);
            const Block right = {7.0f, 0.0f, 15.0f, 1.0f};
            road.blocks.push_back(right);
            road.run(90.0f);
            told("through the other gate", road.all[0], 60.0f, true);
        }
    }
    {
        // A lane wide enough for a tank, with a corner too narrow for one so long. The way round it is dear.
        Road road;
        road.wall(-31.0f, -12.0f, -22.6f, 30.0f);
        road.wall(-17.4f, -12.0f, 18.0f, 5.4f);
        road.wall(-22.6f, 10.6f, 18.0f, 30.0f);
        road.world.edit("avoidNavmesh", "2/0/-22 9 8 vehicles");
        road.build();
        check(road.put(3, -20.0f, -22.0f, 0.0f, 24.0f, 8.0f), "there is a way through the lane");
        float north = -100.0f;
        for (int i = 0; i < 120 * 30 && !road.all[0].arrived && road.all[0].lost == 0.0f; ++i)
        {
            road.run(1.0f / 30.0f);
            north = std::max(north, road.all[0].state.pose.at.z);
        }
        told("out of a lane too narrow to turn in, and round it", road.all[0], 70.0f);
        std::snprintf(text, sizeof(text), "it has been in there: as far as %.1f, %d other ways, %d searches", north, road.all[0].anew,
                      road.ways[BodyTank].stats.drives);
        if (std::getenv("TELL"))
            std::printf("%s\n", text);
        check(north > -5.0f && road.all[0].anew > 0, text);
    }
    for (int machine = 0; machine < 4; ++machine)
        for (int other = 0; other < 2; ++other)
        {
            // Two that meet in a lane with no room for both, with another lane beside it and without.
            Road road;
            const float wide = machine == 3 ? 2.6f : 2.2f;
            road.wall(-31.0f, -10.0f, -wide, 10.0f);
            road.wall(wide, -10.0f, 14.0f, 10.0f);
            road.wall(other ? 21.0f : 14.0f, -10.0f, 31.0f, 10.0f);
            road.build();
            check(road.put(machine, 0.0f, -26.0f, 0.0f, 0.0f, 26.0f) && road.put(machine, 0.0f, 26.0f, 3.14f, 0.0f, -26.0f), "there is a way through");
            road.run(150.0f);
            const Driven &one = road.all[0], &two = road.all[1];
            std::snprintf(text, sizeof(text), "two %ss meet in a lane, %s: there after %.1f and %.1f s, gave up after %.1f and %.1f, %d and %d other ways",
                          one.machine->name, other ? "with another one beside it" : "the only one", one.seconds, two.seconds, one.lost, two.lost, one.anew, two.anew);
            if (std::getenv("TELL"))
                std::printf("%s\n", text);
            check(other ? one.arrived && two.arrived && one.seconds < 90.0f && two.seconds < 90.0f
                        : (one.arrived || one.lost > 0.0f) && (two.arrived || two.lost > 0.0f), text);
        }
}

void drives()
{
    for (int machine = 0; machine < 4; ++machine)
    {
        {
            Road road;
            road.build();
            road.put(machine, -20.0f, -20.0f, 0.0f, 20.0f, 20.0f);
            road.run(40.0f);
            told("over open ground", road.all[0], 12.0f);
            road.all.clear();
            road.put(machine, 0.0f, 10.0f, 0.0f, 0.0f, -20.0f);
            road.run(40.0f);
            told("to a place behind it", road.all[0], 16.0f);
            road.all.clear();
            road.put(machine, 0.0f, 0.0f, 0.0f, 6.0f, 0.0f);
            road.run(40.0f);
            told("to a place beside it", road.all[0], 14.0f);
            road.all.clear();
            road.put(machine, -24.0f, 0.0f, 1.57f, 24.0f, 4.0f, 8.0f);
            road.run(40.0f);
            told("already under way", road.all[0], 9.0f);
        }
        {
            // A street of seven metres with a corner to the left.
            Road road;
            road.wall(-30.0f, -3.5f, 3.5f, -2.5f + 0.0f);
            road.wall(-30.0f, 4.5f, -3.5f, 5.5f);
            road.wall(3.5f, -3.5f, 4.5f, 30.0f);
            road.wall(-4.5f, 5.5f, -3.5f, 30.0f);
            road.build();
            check(road.put(machine, -24.0f, 1.0f, 1.57f, 0.0f, 24.0f), "there is a way round the corner");
            road.run(40.0f);
            // The long one has no more than a hand's breadth there, and has to back up for it.
            told("round the corner of a street", road.all[0], machine == 2 ? 30.0f : 12.0f, machine == 2);
        }
        {
            // On a road with a wall to its left, when it is told to turn back.
            Road road;
            road.wall(-31.0f, 3.2f, 31.0f, 4.2f);
            road.wall(-31.0f, -14.0f, 31.0f, -13.0f);
            road.build();
            road.put(machine, 24.0f, 0.5f, -1.57f, -24.0f, 0.5f, 9.0f);
            road.run(2.2f);
            std::vector<WayPoint> way;
            Driven& one = road.all[0];
            one.goal = {24.0f, 0.0f, 0.5f};
            check(goes(road.ways[one.machine->body], one.state.pose.at, one.goal, way), "there is a way back");
            one.pilot.take(way);
            road.run(40.0f);
            told("told to turn back at full speed", one, 24.0f);
        }
        {
            // A dead end, its nose to the wall.
            Road road;
            road.wall(-5.0f, -10.0f, -4.0f, 12.0f);
            road.wall(4.0f, -10.0f, 5.0f, 12.0f);
            road.wall(-5.0f, 12.0f, 5.0f, 13.0f);
            road.build();
            check(road.put(machine, 0.0f, 4.0f, 0.0f, 0.0f, -24.0f), "there is a way out of the dead end");
            road.run(60.0f);
            told("out of a dead end", road.all[0], 30.0f);
        }
        {
            // Another one stands in the street.
            Road road;
            road.wall(-5.5f, -30.0f, -4.5f, 30.0f);
            road.wall(4.5f, -30.0f, 5.5f, 30.0f);
            road.build();
            const DriveOther wreck = {{{{-2.4f, 0.0f, 0.0f}, 0.0f, 1.0f}, 2.5f, 2.5f, 1.2f}, 0.0f, 0.0f, 0};
            road.parked.push_back(wreck);
            const Block solid = {-3.6f, -2.5f, -1.2f, 2.5f};
            road.put(machine, -1.0f, -24.0f, 0.0f, -1.0f, 24.0f);
            road.blocks.push_back(solid);
            road.run(40.0f);
            told("round one that stands in the street", road.all[0], 16.0f);
        }
        {
            // Something nobody has told it of.
            Road road;
            road.build();
            const Block solid = {-1.0f, -1.0f, 1.0f, 1.0f};
            road.put(machine, 0.0f, -20.0f, 0.0f, 0.0f, 20.0f);
            road.blocks.push_back(solid);
            road.run(60.0f);
            told("round something the mesh does not know", road.all[0], 30.0f, true);
            check(road.all[0].touches > 0 && road.all[0].state.pose.at.z > 15.0f, "it has run into it first");
        }
        {
            // Two that meet.
            Road road;
            road.build();
            road.put(machine, 0.0f, -24.0f, 0.0f, 0.0f, 24.0f);
            road.put(machine, 0.5f, 24.0f, 3.14f, 0.5f, -24.0f);
            float least = 1e9f;
            for (int i = 0; i < 40 * 30 && !(road.all[0].arrived && road.all[1].arrived); ++i)
            {
                road.run(1.0f / 30.0f);
                float ax[4], az[4], bx[4], bz[4];
                corners(road.all[0].machine->hull, road.all[0].state.pose, ax, az);
                corners(road.all[1].machine->hull, road.all[1].state.pose, bx, bz);
                least = std::min(least, gap(ax, az, bx, bz));
            }
            told("past one that comes the other way", road.all[0], 25.0f);
            told("past one that comes the other way (2)", road.all[1], 25.0f);
            char text[80];
            std::snprintf(text, sizeof(text), "two %ss keep clear of each other: %.2f", road.all[0].machine->name, least);
            check(least > 0.0f, text);
        }
    }
}

} // namespace

int main()
{
    if (std::getenv("ONLY_DRIVE"))
    {
        drivesOutside();
        drivesInVain();
        drives();
        std::printf("%d of %d checks passed\n", g_checks - g_failures, g_checks);
        return g_failures ? 1 : 0;
    }
    openGround();
    thingsInTheWay();
    corners();
    doors();
    headroom();
    floorsAndSlopes();
    buried();
    kerbs();
    slickKerbs();
    sills();
    banks();
    banksOnSlopes();
    brinks();
    slickSlopes();
    water();
    swimming();
    combatArea();
    whatTheLayerAdds();
    addedWays();
    ladders();
    tries();
    jobs();
    arenas();
    ways();
    slopes();
    sameBytes();
    hungWays();
    tampered();
    folded();
    crowded();
    editLines();
    byHand();
    whereTheyComeUp();
    offTheRoof();
    whatStandsThere();
    levelSettings();
    someBodies();
    preparation();
    editedModel();
    drivesOutside();
    drivesInVain();
    drives();
    noMemory();                                 // last: Detour has another allocator after it than in the game
    std::printf("%d of %d checks passed\n", g_checks - g_failures, g_checks);
    return g_failures ? 1 : 0;
}
