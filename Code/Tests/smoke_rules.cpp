// [CHOSEN, not recovered] Retail fixes: Smoke hides from bots.
#undef NDEBUG
#include "../BF2/Game/Objects/Projectiles/SmokeRules.h"
#include <cassert>
#include <cmath>
#include <cstdio>

using namespace dice::hfe::world::smoke;

// Metres of smoke on a way along x at `off` metres beside the middle of a cloud of 8 m at 0.
static float along(float from, float to, float off) { return smokeBetween(from, off, 0, to, off, 0, 0, 0, 0, 8); }

int main()
{
    assert(!Settings().used());
    Settings s;
    s.radius = 8;
    assert(s.used() && s.lifetime() == 32.5f);
    assert(radiusAt(s, 0) == 0 && radiusAt(s, 1.5f) == 0 && radiusAt(s, 2) > 3 && radiusAt(s, 4.5f) == 8);
    assert(radiusAt(s, 32) == 8 && radiusAt(s, 33) == 0);
    assert(densityAt(s, 20) == 1 && std::fabs(densityAt(s, 29.5f) - 0.5f) < 0.01f && densityAt(s, 40) == 0);

    // Sampled against the closed form.
    for (float off = 0; off < 10; off += 1.3f)
    {
        float sum = 0;
        for (float x = -12; x < 5; x += 0.01f)
        {
            const float thick = 1 - (x * x + off * off) / 64;
            sum += thick > 0 ? thick * 0.01f : 0;
        }
        assert(std::fabs(along(-12, 5, off) - sum) < 0.03f);
    }
    assert(std::fabs(along(-50, 50, 2) - along(50, -50, 2)) < 1e-3f);
    assert(along(-50, 50, 0) > kClearMetres && along(-50, 50, 4) > kClearMetres);       // through the cloud
    assert(along(-50, 50, 6.5f) < kClearMetres && along(-50, 50, 8) == 0);              // through its edge
    assert(along(-50, -10, 0) == 0 && along(10, 50, 0) == 0);                           // beside it
    assert(along(0, 50, 0) > kClearMetres && along(-1.5f, 1.5f, 0) < kClearMetres);     // inside: only close by
    assert(2 * along(-50, 50, 6) > kClearMetres && along(-50, 50, 6) < kClearMetres);   // two edges add up
    assert(along(3, 3, 0) == 0 && smokeBetween(0, 0, 0, 9, 0, 0, 0, 0, 0, 0) == 0);
    std::puts("smoke_rules OK");
}
