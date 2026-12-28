// [CHOSEN, not recovered] docs/bot-brain.md, "What they hear": the rules, without the engine.
#undef NDEBUG
#include "../BF2/AI/AIDLL/AI/Brain/HearingRules.h"
#include <cassert>
#include <cstdio>
#include <vector>

int main()
{
    using namespace dice::hfe::ai::brain;
    typedef dice::hfe::Vec3 Vec3;
    int checks = 0;
#define CHECK(x) do { assert(x); ++checks; } while (0)

    // How far: the quiet of a clear day, then all that comes over it.
    Ears ears;
    CHECK(std::fabs(earshot(ears) - 1.0f) < 1e-5f);
    ears.cover = 1.0f;
    const float inRain = earshot(ears);
    CHECK(inRain > 0.2f && inRain < 0.5f);
    ears = Ears();
    ears.fires = true;
    CHECK(earshot(ears) < 0.5f);
    ears = Ears();
    ears.pace = 1.0f;
    const float runs = earshot(ears);
    CHECK(runs < 0.8f && runs > 0.4f);
    ears = Ears();
    ears.aboard = true;
    CHECK(earshot(ears) < 0.7f);
    ears = Ears();
    ears.rings = true;
    CHECK(earshot(ears) < 0.25f);
    ears = Ears();
    ears.perception = 0.4f;
    CHECK(earshot(ears) < 0.8f && earshot(ears) > 0.4f);
    for (int i = 0; i <= 10; ++i)
    {
        Ears all;
        all.cover = i * 0.2f - 0.5f;                                // whatever the weather answers
        all.fires = i & 1;
        all.aboard = i & 2;
        all.pace = i * 0.3f;
        all.perception = i * 0.15f;
        CHECK(earshot(all) >= 0.0f && earshot(all) <= 1.0f);
    }

    // Where: a noise at hand well, one at the end of what he hears by its direction only.
    CHECK(offBy(3.0f, 25.0f) <= 1.5f);
    CHECK(offBy(60.0f, 90.0f) > 8.0f && offBy(60.0f, 90.0f) < 20.0f);
    CHECK(offBy(60.0f, 65.0f) > offBy(60.0f, 300.0f));              // the faint one worse than the loud one
    for (float away = 5.0f; away < 300.0f; away += 10.0f)
        CHECK(offBy(away + 10.0f, 320.0f) > offBy(away, 320.0f) || offBy(away, 320.0f) <= 1.0f);
    const Vec3 at = {10.0f, 20.0f, -30.0f};
    float mean = 0.0f;
    int differ = 0;
    for (unsigned int turn = 0; turn < 200; ++turn)
    {
        const Vec3 to = {70.0f, 24.0f, 20.0f};
        const float off = 9.0f;
        const Vec3 guess = believed(at, to, off, 7, 1234, turn), again = believed(at, to, off, 7, 1234, turn);
        CHECK(flat(guess, again) == 0.0f && guess.y == to.y);
        CHECK(flat(guess, to) <= off * 1.5f);
        mean += flat(guess, to) / 200.0f;
        differ += flat(guess, believed(at, to, off, 8, 1234, turn)) > 0.5f ? 1 : 0;
    }
    CHECK(mean > 3.0f && mean < 9.0f);                              // nobody is told the place
    CHECK(differ > 180);                                            // and each has his own idea of it
    CHECK(flat(believed(at, at, 1.0f, 1, 2, 3), at) <= 1.5f);       // on top of him

    // Rounds without a shot to be heard: the way they came, not from how far.
    float nearest = 1e9f, furthest = 0.0f;
    for (unsigned int turn = 0; turn < 300; ++turn)
    {
        const Vec3 from = {at.x + 80.0f, at.y, at.z + 60.0f};      // 100 m
        const Vec3 guess = whence(at, from, 5, 77, turn);
        const float to = std::atan2(guess.z - at.z, guess.x - at.x), is = std::atan2(60.0f, 80.0f);
        CHECK(std::fabs(wrapped(to - is)) < 0.27f);
        nearest = std::min(nearest, flat(guess, at));
        furthest = std::max(furthest, flat(guess, at));
    }
    CHECK(nearest > 25.0f && nearest < 60.0f && furthest > 120.0f && furthest < 170.0f);

    // The shot of a gun that is fired at him: far further than what a mod gives a rifle to wake those about, and a silenced one no further.
    CHECK(reportCarries(90.0f) > 200.0f && reportCarries(150.0f) > 500.0f);
    CHECK(reportCarries(30.0f) <= 30.0f && reportCarries(20.0f) < 20.0f && reportCarries(5.0f) < 2.0f && reportCarries(0.0f) == 0.0f);
    CHECK(reportCarries(50.0f) > 120.0f && reportCarries(40.0f) > 50.0f && reportCarries(40.0f) < 90.0f);     // a gun without a word about it; a pistol

    // What draws his eyes: something new, something near, and the rest now and then.
    Heard noise;
    noise.what = NoiseShot;
    noise.away = 90.0f;
    noise.since = 100.0;
    noise.last = 100.2;
    CHECK(drawsEyes(noise, 100.2, 22.0f));
    noise.last = 104.0;
    CHECK(!drawsEyes(noise, 104.0, 22.0f));                         // the same gun, further on
    noise.away = 15.0f;
    CHECK(drawsEyes(noise, 104.0, 22.0f));
    CHECK(!drawsEyes(noise, 109.0, 22.0f));                         // it has been quiet since
    noise.away = 90.0f;
    int looks = 0;
    for (int i = 0; i < 600; ++i)
    {
        noise.last = 100.0 + i * 0.1;
        looks += drawsEyes(noise, noise.last, 22.0f) ? 1 : 0;
    }
    CHECK(looks > 60 && looks < 240);                               // a gun that goes on for a minute: a look every few seconds

    // Six guns far off for a minute: he looks up at them now and then, and most of the time at what is before him. A near one he looks to at once.
    Attention mind;
    int far = 0;
    for (int i = 0; i < 600; ++i)
    {
        const double time = 200.0 + i * 0.1;
        std::vector<Heard> six(6);
        std::vector<unsigned int> keys;
        for (int k = 0; k < 6; ++k)
        {
            six[k].what = NoiseShot;
            six[k].away = 70.0f + 5.0f * k;
            six[k].since = 200.0 + k * 0.7;
            six[k].last = time;
            keys.push_back(100 + k);
        }
        if (i == 300)
        {
            six[3].away = 12.0f;
            six[3].what = NoiseSteps;
        }
        const int which = attends(six, keys, time, 22.0f, 3, mind);
        CHECK(which >= -1 && which < 6);
        if (i == 300)
            CHECK(which == 3);
        far += which >= 0 ? 1 : 0;
    }
    CHECK(far > 60 && far < 190);

    // Steps behind him make him stop and turn round, those before him he would see.
    Heard steps;
    steps.what = NoiseSteps;
    steps.away = 9.0f;
    steps.since = steps.last = 50.0;
    CHECK(startles(steps, 2.8f, 50.1, -100.0, 22.0f));
    CHECK(startles(steps, -2.8f, 50.1, -100.0, 22.0f));
    CHECK(!startles(steps, 0.4f, 50.1, -100.0, 22.0f));
    CHECK(!startles(steps, 2.8f, 50.1, 47.0, 22.0f));               // not at every step
    CHECK(!startles(steps, 2.8f, 52.0, -100.0, 22.0f));
    steps.away = 21.0f;
    CHECK(!startles(steps, 2.8f, 50.1, -100.0, 22.0f));
    steps.away = 9.0f;
    steps.what = NoiseShot;
    CHECK(startles(steps, 2.8f, 50.1, -100.0, 22.0f));
    steps.what = NoiseEngine;
    CHECK(!startles(steps, 2.8f, 50.1, -100.0, 22.0f));
    steps.what = NoiseSteps;
    CHECK(!startles(steps, 2.8f, 50.1, -100.0, 0.0f));              // switched off

    std::printf("bot_hearing: %d checks\n", checks);
    return 0;
}
