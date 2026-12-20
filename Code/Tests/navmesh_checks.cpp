// Checks of the bots' navigation mesh (docs/navmesh.md) on small scenes made here: what stops, what holds, what joins.
// Needs no game data: Code\Tests\navmesh_checks.cmd.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <thread>
#include <vector>

#include "../BF2/AI/AIDLL/AI/Navmesh/NavmeshBuilder.h"
#include "../BF2/AI/AIDLL/AI/Navmesh/NavmeshFile.h"
#include "../BF2/AI/AIDLL/AI/Navmesh/NavmeshJobs.h"
#include "../BF2/AI/AIDLL/AI/Navmesh/NavmeshMemory.h"
#include "../BF2/AI/AIDLL/AI/Navmesh/NavmeshScene.h"
#include "../BF2/AI/AIDLL/AI/Navmesh/NavmeshStore.h"
#include "../BF2/AI/AIDLL/AI/Navmesh/NavmeshWays.h"
#include "../BF2/External/recastnavigation/Detour/Include/DetourNavMeshQuery.h"
#include "../BF2/External/recastnavigation/Recast/Include/RecastAlloc.h"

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
    const NavmeshClosure closure = {{-10.0f, 0.0f, -10.0f}, 3.0f};
    world.additions.closures.push_back(closure);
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
    NavmeshLadderTries tries;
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
}

// Asks, frame after frame, until there is an answer.
bool goes(NavmeshWays& ways, const Vec3& from, const Vec3& to, std::vector<WayPoint>& way, int* frames = 0)
{
    way.clear();
    for (int i = 0; i < 100; ++i, ways.update())
    {
        const NavmeshWays::Answer answer = ways.ask(7, from, to, way);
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
        ways.open(world.stores[BodySoldier], 0, 16);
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
    ways.open(world.stores[BodySoldier], 0, 16);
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
        ways.open(world.stores[BodySoldier], 0, 16);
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
        ways.open(world.stores[BodySoldier], 0, 16);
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
        ways.open(world.stores[BodySoldier], 0, 16);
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
        ways.open(world.stores[BodySoldier], 0, 16);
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
        ways.open(world.stores[BodySoldier], 0, 16);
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
        ways.open(world.stores[BodySoldier], 0, 16);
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
        ways.open(world.stores[BodySoldier], 0, 16);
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
        ways.open(world.stores[BodySoldier], 0, 16);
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
            ways.open(world.stores[BodySoldier], 0, 8);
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
            ways.open(world.stores[BodySoldier], threads[run], 8);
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
        ways.open(store, 0, 16);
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
        ways.open(world.stores[BodySoldier], 0, 16);
        check(goes(ways, west, east, way) && !swum(way) && length(way) > 60.0f, "over a bridge he walks, be it the longer way");
    }
    {
        World world;
        river(world, true);
        world.build();
        NavmeshWays ways;
        ways.open(world.stores[BodySoldier], 0, 16);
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
        ways.open(world.stores[BodySoldier], 0, 16);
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
        ways.open(world.stores[BodySoldier], 0, 16);
        check(!goes(ways, west, east, way), "not through water outside the combat area");
        const Vec3 middleOf = {1.0f, -1.0f, 3.0f};
        bool outside = false;
        check(ways.coastUnder(middleOf, outside) < 0 && outside, "and who swims there is told so");
    }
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

    std::vector<unsigned char> first, second;
    one.scene.pack(first);
    many.scene.pack(second);
    check(first == second && navmeshHash(&first[0], first.size(), 0) == navmeshHash(&second[0], second.size(), 0), "one level, one key");
    many.scene.level.solids[0].place[12] += 0.01f;
    many.scene.pack(second);
    check(navmeshHash(&first[0], first.size(), 0) != navmeshHash(&second[0], second.size(), 0), "another level, another key");
}

} // namespace

int main()
{
    openGround();
    thingsInTheWay();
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
    noMemory();
    ways();
    sameBytes();
    std::printf("%d of %d checks passed\n", g_checks - g_failures, g_checks);
    return g_failures ? 1 : 0;
}
