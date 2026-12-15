// [CHOSEN, not recovered] Retail fixes: Soldiers wade; Bots keep out of the water.
#undef NDEBUG
#include "../BF2/Game/Objects/Game/WadingRules.h"
#include "../BF2/AI/AIDLL/AI/AIBotBehaviour/WaterRules.h"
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
    std::puts("water_rules OK");
}
