// [CHOSEN, not recovered] docs/weather.md. A thing gets wet, white and dry at the same pace whatever the number of pictures per second.
#include "../BF2/Geom/Weather/Soaking.h"

#include <cstdio>

using namespace dice::hfe::geom::weatherfx;

static int g_failed = 0;

static void check(bool right, const char* what, double fps, float found, float wanted)
{
    if (right)
        return;
    ++g_failed;
    std::printf("FAILED at %.0f pictures per second: %s, %.4f and not %.4f\n", fps, what, found, wanted);
}

static Soaking after(Soaking one, float sky, float rain, float snow, double seconds, double fps)
{
    const int pictures = static_cast<int>(seconds * fps + 0.5);
    for (int i = 0; i < pictures; ++i)
        soakFor(one, sky, rain, snow, 1.0 / fps);
    return one;
}

int main()
{
    const double rates[] = { 20, 30, 60, 144, 300, 1000 };
    for (double fps : rates)
    {
        const Soaking dry = { 0.0f, 0.0f, 1.0f };
        const Soaking storm = after(dry, 1.0f, 1.0f, 0.0f, 14.0, fps);
        check(std::fabs(storm.wet - 0.632f) < 0.01f, "water after 14 s of a storm", fps, storm.wet, 0.632f);
        const Soaking drizzle = after(dry, 1.0f, 0.05f, 0.0f, 60.0, fps);
        check(std::fabs(drizzle.wet - 0.108f) < 0.005f, "water after a minute of the least rain", fps, drizzle.wet, 0.108f);
        const Soaking snow = after(dry, 1.0f, 0.0f, 1.0f, 40.0, fps);
        check(std::fabs(snow.cover - 0.632f) < 0.01f, "snow after 40 s of a blizzard", fps, snow.cover, 0.632f);
        check(snow.wet == 0.0f, "no water from snow that falls", fps, snow.wet, 0.0f);

        const Soaking roof = after(storm, 0.0f, 1.0f, 0.0f, 55.0, fps);
        check(std::fabs(roof.wet - 0.632f * 0.368f) < 0.01f, "water after 55 s under a roof", fps, roof.wet, 0.2326f);
        check(roof.open < 0.001f, "no sky under a roof", fps, roof.open, 0.0f);
        const Soaking thaw = after(snow, 1.0f, 0.0f, 0.0f, 35.0, fps);
        check(thaw.wet > 0.1f && thaw.cover < snow.cover * 0.4f, "snow melts into water", fps, thaw.wet, 0.2f);
        const Soaking end = after(thaw, 1.0f, 0.0f, 0.0f, 600.0, fps);
        check(end.wet == 0.0f && end.cover == 0.0f, "dry in the end", fps, end.wet + end.cover, 0.0f);
    }
    if (!g_failed)
        std::printf("weather soaking: all passed\n");
    return g_failed ? 1 : 0;
}
