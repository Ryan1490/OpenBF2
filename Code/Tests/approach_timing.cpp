// [CHOSEN, not recovered] Retail fix: Sounds timed on an approach.
#undef NDEBUG
#include "../BF2/Sound/ApproachTiming.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace dice::hfe::approach;
struct V { float x, y, z; };
static bool near(float a, float b, float e) { return std::fabs(a - b) <= e; }
int main()
{
    const float g = -14.73f * 5.0f;             // the artillery shell of AIX
    auto flat = [](const V& a, const V& b, V& w) {
        if (b.y > 0.0f) return false;
        const float f = a.y > b.y ? a.y / (a.y - b.y) : 0.0f;
        w = V{a.x + (b.x - a.x) * f, 0.0f, a.z + (b.z - a.z) * f};
        return true;
    };
    for (float degrees : {10.0f, 20.0f, 30.0f, 45.0f, 70.0f}) {
        const float r = degrees * 0.01745329f, vy = 450.0f * std::sin(r), vx = 450.0f * std::cos(r);
        float t = 0.0f; V where{};
        assert(impact(V{0, 1, 0}, V{vx, vy, 0}, g, 20.0f, flat, t, where));
        const float exact = (vy + std::sqrt(vy * vy + 2.0f * -g)) / -g;
        assert(near(t, exact, 0.03f) && near(where.x, vx * exact, 15.0f));
        // Seen again from halfway the same impact is found.
        const float h = exact * 0.5f; float t2 = 0.0f; V again{};
        assert(impact(V{vx * h, 1 + vy * h + 0.5f * g * h * h, 0}, V{vx, vy + g * h, 0}, g, 20.0f, flat, t2, again));
        assert(near(t2 + h, exact, 0.05f));
    }
    float t = 0.0f; V where{};
    assert(!impact(V{0, 1000, 0}, V{0, 450, 0}, g, 1.0f, flat, t, where));

    // The whistle: 2.9 s before the blast; a shorter flight starts it inside the file.
    assert(near(startsIn(8.6f, 2.9f, 0, 0), 5.7f, 1e-4f));
    assert(near(startsIn(2.1f, 2.9f, 0, 0), -0.8f, 1e-4f));
    // At 140 m the blast arrives 100 m of sound late; the whistle from 5 m on.
    const float blast = travelDelay(140, 40, 1), whistle = travelDelay(140, 5, 1);
    assert(near(blast, 0.2915f, 1e-3f) && travelDelay(30, 40, 1) == 0.0f);
    const float begin = startsIn(5, 2.9f, blast, whistle);
    assert(near(begin + whistle + 2.9f, 5 + blast, 1e-4f));

    float seconds = 0, miss = 0;
    assert(closest(V{300, 40, 0}, V{-150, 0, 0}, seconds, miss) && near(seconds, 2, 1e-4f) && near(miss, 40, 1e-3f));
    assert(!closest(V{300, 40, 0}, V{150, 0, 0}, seconds, miss));
    assert(!closest(V{300, 40, 0}, V{0, 0, 0}, seconds, miss));

    // A jeep announced to pass at 8 m in one second, radius 10.
    assert(!strays(V{20, 0, 8}, V{-20, 0, 0}, 1.0f, 10));              // holds its line
    assert(strays(V{20, 0, 8}, V{-14, 0, 14}, 1.0f, 10));              // turns off
    assert(strays(V{20, 0, 8}, V{0, 0, 0}, 1.0f, 10));                 // stops
    assert(strays(V{20, 0, 8}, V{-5, 0, 0}, 1.0f, 10));                // brakes
    assert(strays(V{20, 0, 8}, V{20, 0, 0}, 1.0f, 10));                // turns back
    assert(!strays(V{8, 0, 8}, V{8, 0, 20}, 0.2f, 10));                // is here already

    assert(travelsAlong(V{0, 30, 17}, V{1, 31, 15}, 120, 0.25f));       // the projectile camera
    assert(!travelsAlong(V{0, 0, -35}, V{0, 0, -5}, 120, 0.25f));       // the shooter, left behind
    assert(!travelsAlong(V{0, 0, 300}, V{0, 0, 300}, 120, 0.25f) && !travelsAlong(V{0, 1, 0}, V{0, 1, 0}, 2, 0.25f));
    assert(!startsNow(0.1f, 2.9f) && startsNow(0, 2.9f) && startsNow(-2, 2.9f) && !startsNow(-2.8f, 2.9f));

    float gain = 0;
    for (int i = 0; i < 15; ++i) gain = fade(gain, true, 0.5f, 1 / 30.0f);
    assert(near(gain, 1, 1e-4f) && fade(gain, false, 0, 1 / 30.0f) == 0.0f && fade(0, true, 0, 0.03f) == 1.0f);
    std::puts("Approach timing OK: 5 angles, horizon, lead, short flight, speed of sound, closest pass, strays, riding, late starts, fades");
}
