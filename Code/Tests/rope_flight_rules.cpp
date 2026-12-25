// docs/bot-soldiers.md: how a grappling hook flies, and how a soldier chooses his throw and his line.
// Build: see the head of bot_brain_rules.cpp.

#include <cstdio>

#include "../BF2/AI/AIDLL/AI/Brain/RopeRules.h"

using namespace dice::hfe;
using namespace dice::hfe::ai::brain;

static int checks = 0, failures = 0;
#define CHECK(what) do { ++checks; if (!(what)) { ++failures; std::printf("FAILED %d: %s\n", __LINE__, #what); } } while (0)

static world::RopeThrow strong()
{
    world::RopeThrow how;
    how.length = 30.0f;
    how.links = 52;
    how.strength = how.strength2 = 0.0022f;
    return how;
}

static void flies()
{
    std::vector<world::RopePoint> low, high, steep;
    world::ropeFlight(strong(), 45.0f, 2.0f, low);
    world::ropeFlight(strong(), 70.0f, 2.0f, high);
    world::ropeFlight(strong(), 80.0f, 2.0f, steep);
    CHECK(low.size() > 30 && low.size() < 120);
    // Further off the flatter it is thrown, higher the steeper.
    CHECK(comesDownAt(low, 5.0f) > comesDownAt(high, 5.0f) && comesDownAt(high, 5.0f) > comesDownAt(steep, 5.0f));
    float top[3] = {0.0f, 0.0f, 0.0f};
    const std::vector<world::RopePoint>* const all[3] = {&low, &high, &steep};
    for (int i = 0; i < 3; ++i)
        for (std::size_t p = 0; p < all[i]->size(); ++p)
            top[i] = std::max(top[i], (*all[i])[p].height);
    CHECK(top[0] < top[1] && top[1] < top[2]);
    CHECK(top[2] > 25.0f && top[2] < 45.0f);
    CHECK(heightAt(low, 0.0f) == 0.0f && heightAt(low, 500.0f) < -100.0f);
    CHECK(comesDownAt(low, 100.0f) < 0.0f);
    // The rope of the original is weaker and shorter.
    std::vector<world::RopePoint> shipped;
    world::ropeFlight(world::RopeThrow(), 80.0f, 2.0f, shipped);
    float shippedTop = 0.0f;
    for (std::size_t p = 0; p < shipped.size(); ++p)
        shippedTop = std::max(shippedTop, shipped[p].height);
    CHECK(shippedTop > 4.0f && shippedTop < top[2]);
    // Nonsense in a mod's file is no way to hang the server.
    world::RopeThrow none;
    none.links = 0;
    std::vector<world::RopePoint> nothing;
    world::ropeFlight(none, 60.0f, 2.0f, nothing);
    CHECK(nothing.empty() && comesDownAt(nothing, 3.0f) < 0.0f);
}

static void throws()
{
    // Every wall up to twelve metres has a place before it and an angle that put the hook on its roof.
    for (float height = 3.0f; height <= 12.0f; height += 1.0f)
    {
        float best = 0.0f, bestEdge = 0.0f;
        for (float edge = 3.0f; edge < 17.0f; edge += 1.5f)
            for (float angle = 48.0f; angle < 84.0f; angle += 1.5f)
            {
                std::vector<world::RopePoint> path;
                world::ropeFlight(strong(), angle, 2.0f, path);
                RopeWall wall;
                wall.edge = edge;
                wall.height = height;
                wall.deep = 5.0f;
                const float score = throwScore(path, wall, 30.0f);
                CHECK(score >= 0.0f && score <= 1.0f);
                if (score > best)
                {
                    best = score;
                    bestEdge = edge;
                }
            }
        CHECK(best > 0.6f && bestEdge > 0.0f);
    }
    std::vector<world::RopePoint> path;
    world::ropeFlight(strong(), 75.0f, 2.0f, path);
    RopeWall wall;
    wall.height = 6.0f;
    wall.deep = 5.0f;
    wall.edge = comesDownAt(path, 6.0f) - 2.0f;
    CHECK(throwScore(path, wall, 30.0f) > 0.9f);
    CHECK(throwScore(path, wall, 9.0f) == 0.0f);            // the rope would hang in the air
    wall.deep = 1.0f;
    CHECK(throwScore(path, wall, 30.0f) == 0.0f);           // a ledge: he would miss it
    wall.deep = 5.0f;
    wall.edge += 3.0f;
    CHECK(throwScore(path, wall, 30.0f) == 0.0f);           // before the edge
}

static void slides()
{
    LineWay way;
    way.metres = 30.0f;
    way.down = 8.0f;
    way.onFoot = -1.0f;
    way.left = 10.0f;
    const float good = lineScore(way, 50.0f);
    CHECK(good > 0.8f);
    way.onFoot = 32.0f;
    CHECK(lineScore(way, 50.0f) == 0.0f);                   // he walks
    way.onFoot = 90.0f;
    CHECK(lineScore(way, 50.0f) > 0.5f);
    way.onFoot = -1.0f;
    way.down = 1.0f;
    CHECK(lineScore(way, 50.0f) == 0.0f);                   // he would hang there
    way.down = 40.0f;
    CHECK(lineScore(way, 50.0f) == 0.0f);                   // he would fall
    way.down = 8.0f;
    way.metres = 49.0f;
    CHECK(lineScore(way, 50.0f) == 0.0f);                   // too far
    way.metres = 30.0f;
    way.left = 100.0f;
    CHECK(lineScore(way, 50.0f) < good);
}

int main()
{
    flies();
    throws();
    slides();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
