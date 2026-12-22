// Where the pictures of a level are taken from (Game/MapViews.h), in a small world of boxes on a plain.
// cl /std:c++14 /EHsc map_views.cpp ..\BF2\Game\MapViews.cpp && map_views
#include "../BF2/Game/MapViews.h"

#include <cmath>
#include <cstdio>
#include <utility>

using namespace dice::hfe::mapviews;

static int s_failed = 0;
static void check(bool good, const char* what)
{
    if (!good)
    {
        ++s_failed;
        std::printf("FAILED: %s\n", what);
    }
}

struct Box { float x0, y0, z0, x1, y1, z1; };

struct World
{
    std::vector<Box> boxes;
    float half;                             // the ground ends there
    int   asked;

    Met look(const Point& from, const Point& d, float reach)
    {
        ++asked;
        Met met = { Sky, reach };
        if (d.y < 0.0f && from.y > 0.0f)
        {
            const float t = -from.y / d.y, x = from.x + d.x * t, z = from.z + d.z * t;
            if (t < met.distance && std::fabs(x) <= half && std::fabs(z) <= half)
            {
                met.what = Ground;
                met.distance = t;
            }
        }
        for (const Box& b : boxes)
        {
            float in = 0.0f, out = met.distance;
            const float o[3] = { from.x, from.y, from.z }, v[3] = { d.x, d.y, d.z }, low[3] = { b.x0, b.y0, b.z0 }, high[3] = { b.x1, b.y1, b.z1 };
            bool hit = true;
            for (int i = 0; i < 3 && hit; ++i)
            {
                if (std::fabs(v[i]) < 1e-6f)
                {
                    hit = o[i] >= low[i] && o[i] <= high[i];
                    continue;
                }
                float a = (low[i] - o[i]) / v[i], c = (high[i] - o[i]) / v[i];
                if (a > c)
                    std::swap(a, c);
                in = a > in ? a : in;
                out = c < out ? c : out;
                hit = in <= out;
            }
            if (hit && in < met.distance)
            {
                met.what = Object;
                met.distance = in;
            }
        }
        return met;
    }
    Eye eye() { return [this](const Point& from, const Point& direction, float reach) { return look(from, direction, reach); }; }
    bool inside(const Point& p) const
    {
        for (const Box& b : boxes)
            if (p.x > b.x0 && p.x < b.x1 && p.y > b.y0 && p.y < b.y1 && p.z > b.z0 && p.z < b.z1)
                return true;
        return false;
    }
};

static Box house(float x, float z, float wide, float tall)
{
    const Box box = { x - wide, 0.0f, z - wide, x + wide, tall, z + wide };
    return box;
}

int main()
{
    const Point north = directionOf(0.0f, 0.0f), east = directionOf(90.0f, 0.0f), up = directionOf(0.0f, 90.0f);
    check(std::fabs(north.z - 1.0f) < 1e-5f && std::fabs(east.x - 1.0f) < 1e-5f && std::fabs(up.y - 1.0f) < 1e-5f, "directions");

    World world;
    world.half = 512.0f;
    world.asked = 0;
    const Point town = { -200.0f, 0.0f, 100.0f }, farm = { 250.0f, 0.0f, -250.0f }, field = { 0.0f, 0.0f, 420.0f };
    for (int i = -2; i <= 2; ++i)
        for (int k = -2; k <= 2; ++k)
            if (i || k)
                world.boxes.push_back(house(town.x + i * 26.0f, town.z + k * 26.0f, 8.0f, 9.0f + 3.0f * ((i + k) & 1)));
    world.boxes.push_back(house(farm.x + 18.0f, farm.z, 9.0f, 8.0f));
    world.boxes.push_back(house(farm.x - 20.0f, farm.z + 12.0f, 7.0f, 7.0f));
    const Point light = { 0.0f, -0.7f, 0.7f };                      // the sun in the south
    const std::vector<Point> spots = { town, farm, field };

    const std::vector<View> views = best(spots, std::vector<View>(), world.eye(), light, 4);
    check(views.size() == 4, "four views");
    for (const View& view : views)
    {
        check(!world.inside(view.at), "not in a house");
        check(view.at.y >= 3.9f, "above the ground");
        check(worth(view, world.eye(), light, 13) > 0.0f, "nothing in the way");
    }
    const float x = views[0].at.x - town.x, z = views[0].at.z - town.z;
    check(std::sqrt(x * x + z * z) < 180.0f, "the town first");
    bool farms = false;
    for (const View& view : views)
        farms = farms || std::fabs(view.at.x - farm.x) + std::fabs(view.at.z - farm.z) < 260.0f;
    check(farms, "and another place");
    check(world.asked < 20000, "not too many lines");

    // Its author's view is the first when it is as good, and left out when it looks at a wall.
    std::vector<View> own(1, views[0]);
    own[0].yaw += 2.0f;
    check(std::fabs(best(spots, own, world.eye(), light, 4)[0].yaw - own[0].yaw) < 0.01f, "the author's view");
    const View wall = { { town.x + 26.0f, 3.0f, town.z - 9.0f }, 0.0f, 0.0f };
    check(worth(wall, world.eye(), light, 13) < 0.0f, "a wall in front");
    own[0] = wall;
    for (const View& view : best(spots, own, world.eye(), light, 4))
        check(std::fabs(view.at.y - 3.0f) > 0.01f, "the wall is not taken");

    // The sun behind the camera, when everything else is equal.
    const View south = { { field.x, 12.0f, 330.0f }, 0.0f, -3.0f }, turned = { { field.x, 12.0f, 330.0f }, 180.0f, -3.0f };
    World plain;
    plain.half = 100000.0f;
    plain.asked = 0;
    check(worth(south, plain.eye(), light, 13) > worth(turned, plain.eye(), light, 13), "the sun behind");

    // Nothing to stand on, no flags: no pictures, no crash.
    check(best(std::vector<Point>(), std::vector<View>(), world.eye(), light, 4).empty(), "no flags");
    const Point off = { 5000.0f, 0.0f, 5000.0f };
    check(best(std::vector<Point>(1, off), std::vector<View>(), world.eye(), light, 4).empty(), "off the terrain");
    // Many flags take no longer.
    world.asked = 0;
    std::vector<Point> many;
    for (int i = 0; i < 60; ++i)
    {
        const Point one = { -450.0f + 15.0f * i, 0.0f, i % 7 * 100.0f - 300.0f };
        many.push_back(one);
    }
    best(many, std::vector<View>(), world.eye(), light, 4);
    check(world.asked < 20000, "sixty flags");
    std::printf(s_failed ? "" : "map views: all checks passed (%d lines for sixty flags)\n", world.asked);
    return s_failed != 0;
}
