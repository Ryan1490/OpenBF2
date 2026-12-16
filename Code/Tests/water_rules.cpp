// [CHOSEN, not recovered] Retail fixes: Soldiers wade; Bots keep out of the water.
#undef NDEBUG
#include "../BF2/Game/Objects/Game/WadingRules.h"
#include "../BF2/AI/AIDLL/AI/AIBotBehaviour/WaterRules.h"
#include "../BF2/AI/AIDLL/AI/AIPathFinding/NavMesh/WalkAreas.h"
#include <cassert>
#include <cmath>
#include <cstdio>
int main()
{
    namespace w = dice::hfe::world::wading;
    assert(!w::stepsInWater(0.0f, false) && !w::stepsInWater(0.04f, false));
    assert(w::stepsInWater(0.1f, false) && w::stepsInWater(0.9f, false) && !w::stepsInWater(1.2f, true));
    assert(w::speedFactor(0.0f, 0.4f) == 1.0f && w::speedFactor(0.2f, 0.4f) == 1.0f);
    assert(std::fabs(w::speedFactor(0.95f, 0.4f) - 0.6f) < 1e-5f && std::fabs(w::speedFactor(3.0f, 0.4f) - 0.6f) < 1e-5f);
    assert(w::speedFactor(0.5f, 0.0f) == 1.0f && w::speedFactor(0.5f, -1.0f) == 1.0f && w::speedFactor(9.0f, 5.0f) > 0.05f);
    for (float d = 0.0f; d < 1.5f; d += 0.05f)
        assert(w::speedFactor(d + 0.05f, 0.4f) <= w::speedFactor(d, 0.4f));

    namespace a = dice::hfe::ai::water;
    assert(a::stayAboard(45, 30, 45, 1.0f, 0.2f));          // floating over 15 m of water
    assert(!a::stayAboard(45, 44.2f, 45, 1.0f, 0.2f));      // shallow enough to walk
    assert(!a::stayAboard(45, 50, 50, 1.0f, 0.2f));         // on land
    assert(!a::stayAboard(45, 30, 45, 0.15f, 0.2f));        // about to explode
    assert(!a::stayAboard(45, 30, 42, 1.0f, 0.2f));         // sunk
    assert(a::swimmerFactor(50 * 50.f, 200 * 200.f, 0) > 1 && a::swimmerFactor(50 * 50.f, -1, 0) > 1);
    assert(a::swimmerFactor(100 * 100.f, 20 * 20.f, 0) == 1);   // the goal is closer
    assert(a::swimmerFactor(60 * 60.f, 200 * 200.f, 10) == 1);  // drives off

    // An island at x 0..100, the shore at x 600, two metres of water between.
    auto sea = [](float x, float) { return x > 100 && x < 600 ? 2.0f : -1.0f; };
    const a::Crossing over = a::measureCrossing(50, 0, 900, 0, sea);
    assert(over.needed() && std::fabs(over.deep - 500) < 25 && std::fabs(over.whole - 850) < 1);
    assert(!a::measureCrossing(50, 0, 90, 0, sea).needed());        // the goal is on the island
    assert(!a::measureCrossing(590, 0, 900, 0, sea).needed());      // landed
    assert(!a::measureCrossing(50, 0, 900, 0, [](float, float) { return 0.8f; }).needed());     // a ford
    assert(!a::measureCrossing(500, 0, 2000, 0, sea).needed());     // a pond on a long way
    a::BoatMemory m;
    assert(m.sit(7, 100, 0, 0) == 0 && m.sit(7, 115, 5, 0) == 15 && m.sit(8, 116, 10, 0) == 0);
    m.leave(8, 200, 40, 0);
    assert(m.justLeft(8, 250) && !m.justLeft(7, 250) && !m.justLeft(8, 321));
    assert(!m.justLeft(8, 5) && m.sit(8, 5, 0, 0) == 0);            // the next map
    // Two boats side by side on a beach: it does not go back and forth between them.
    a::BoatMemory beach;
    beach.sit(1, 10, 0, 0);
    beach.leave(1, 12, 1, 0);
    beach.sit(2, 13, 4, 0);
    beach.leave(2, 15, 4, 0);
    assert(beach.justLeft(1, 16) && beach.justLeft(2, 16) && !beach.justLanded(16));
    // Across the water: no boat at all for a while, also when it is asked again while it gets out.
    a::BoatMemory ashore;
    ashore.sit(1, 10, 0, 0);
    ashore.leave(1, 60, 400, 0);
    ashore.sit(1, 60.5, 400, 0);
    ashore.leave(1, 60.5, 400, 0);
    assert(ashore.justLanded(100) && !ashore.justLanded(181) && !ashore.justLanded(5));

    // An islet: 60 m of water nobody walks through. The bot stays aboard while the boat gets anywhere.
    auto strait = [](float x, float) { return x > 100 && x < 160 ? 2.0f : -1.0f; };
    a::Crossing islet = a::measureCrossing(50, 0, 900, 0, strait);
    assert(!islet.needed() && !a::staysForCrossing(islet, 10, 10));
    islet.cut = true;
    assert(islet.needed() && a::staysForCrossing(islet, 500, 10) && !a::staysForCrossing(islet, 500, 61));
    a::Crossing open = over;
    assert(a::staysForCrossing(open, 44, 44) && !a::staysForCrossing(open, 46, 1));
    a::Crossing dry = a::measureCrossing(50, 0, 900, 0, [](float, float) { return -1.0f; });
    dry.cut = true;                                                 // a fence, not water
    assert(!dry.needed() && !a::staysForCrossing(dry, 1, 1));
    a::BoatMemory slow;
    slow.sit(1, 10, 0, 0);
    slow.sit(1, 50, 20, 0);
    assert(slow.idle(60) == 10);
    slow.sit(1, 100, 25, 0);
    assert(slow.idle(120) == 70);
    slow.leave(1, 120, 400, 0);
    assert(slow.justLeft(1, 130, true) && !slow.justLeft(1, 136, true) && slow.justLeft(1, 136, false));

    // A row of polygons, deep water at 3: two areas, and one when it is a ford.
    std::vector<unsigned int> areas;
    unsigned int wet = 3;
    auto walkable = [&](unsigned int p) { return p != wet; };
    auto sides = [](unsigned int) { return 2u; };
    auto next = [](unsigned int p, unsigned int side) { return side ? p + 1 : p - 1; };
    dice::hfe::ai::walk::number(areas, 6, walkable, sides, next);
    assert(areas[0] == areas[2] && areas[4] == areas[5] && areas[0] != areas[4]);
    assert(areas[3] == dice::hfe::ai::walk::kNoArea);
    wet = 99;
    dice::hfe::ai::walk::number(areas, 6, walkable, sides, next);
    assert(areas[0] == areas[5]);
    std::puts("water_rules OK");
}
