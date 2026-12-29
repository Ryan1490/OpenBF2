// [CHOSEN, not recovered] docs/retail-fixes.md, "An emitter of particles comes to an end": the loop of the emitters over the time that has passed. No engine.
#include "../BF2/Geom/ParticleSystem/EmissionInterval.h"

#include <cstdio>
#include <initializer_list>
#include <limits>

namespace {

int s_failed = 0;

void check(bool holds, const char* what)
{
    if (holds)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what);
}

const int kNever = 5000000;

// As psmType0Emit, psmType1Emit and psmType4Emit go on, without the particles. How many times.
int turns(float interval, float last, float now)
{
    int count = 0;
    while (static_cast<double>(interval) + last <= now && count < kNever)
    {
        last = interval + last;
        ++count;
    }
    return count;
}

float asInRetail(double frequency) { return static_cast<float>(1.0 / frequency); }

} // anonymous namespace

int main()
{
    using dice::hfe::geom::psmEmissionInterval;
    const float ten = 10.0f * 3600.0f, step = 1.0f / 30.0f;          // seconds: ten hours, and a picture
    check(turns(asInRetail(1.0e30), 5.0f, 5.0f + step) == kNever && turns(asInRetail(1000.0), ten, ten + step) == kNever, "the two cases have no end in retail");

    for (const double usual : { 0.5, 12.0, 100.0, 1000.0, 20000.0 })
        for (const float now : { 0.0f, 0.4f, 5.0f, 60.0f })
            check(psmEmissionInterval(usual, now) == asInRetail(usual), "what works stays as it is, to the last bit");
    check(psmEmissionInterval(0.0, 5.0f) == asInRetail(0.0), "none at all is none at all");

    const double most = std::numeric_limits<double>::infinity();
    for (const double wild : { 1.0e7, 1.0e30, most, std::numeric_limits<double>::quiet_NaN() })
        for (const float now : { 0.0f, 5.0f, 600.0f, ten, 100.0f * ten })
            check(turns(psmEmissionInterval(wild, now + step), now, now + step) <= 4000, "a wild one ends");
    for (const float now : { 5.0f, 600.0f, ten, 100.0f * ten })
        check(turns(psmEmissionInterval(1000.0, now + step), now, now + step) <= 40, "one that has run for days ends");

    // With a shot: the first one at once, the others as far apart, and as many of them.
    using dice::hfe::geom::psmLastParticle;
    using dice::hfe::geom::kWithShot;
    for (const float every : { 0.0227f, 0.05f, 0.0008f })
        for (const float picture : { 0.0f, 0.01f, 0.03f })
        {
            const float last = psmLastParticle(kWithShot, 0.0f, every);
            check(turns(every, last, picture) == 1 + turns(every, 0.0f, picture), "the first one goes with the shot");
            check(psmLastParticle(last < 0.0f ? every + last : last, picture, every) == (last < 0.0f ? every + last : last), "and only the first one");
        }
    check(psmLastParticle(0.0f, 0.0f, 0.05f) == 0.0f && psmLastParticle(0.7f, 0.8f, 0.05f) == 0.7f, "whatever else begins does so as it did");
    check(turns(1.0f, psmLastParticle(kWithShot, 0.0f, 1.0f), 0.5f) == 0 && turns(1.0f, psmLastParticle(kWithShot, 0.0f, 1.0f), 0.91f) == 1, "a slow one is a tenth of a second earlier");

    std::printf(s_failed ? "particle emission interval: %d check(s) failed\n" : "particle emission interval: all checks passed\n", s_failed);
    return s_failed ? 1 : 0;
}
