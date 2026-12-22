// The hollows and the level of a ground: Game/Weather/WeatherLand.h. weather_land.cmd builds and runs it.
#include "../BF2/Game/Weather/WeatherLand.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

using namespace dice::hfe::weather;

namespace {

int s_wrong = 0;

void check(bool right, const char* what)
{
    if (!right)
        std::printf("WRONG: %s\n", what);
    s_wrong += !right;
}

// A slope with a bowl in it, a hill, and a hole in the map.
float ground(void*, float x, float z)
{
    if (x > 400.0f && x < 402.0f && z > 400.0f && z < 402.0f)
        return -1.0e9f;
    float height = 100.0f + 0.05f * x;
    const float bowl = std::sqrt((x - 100.0f) * (x - 100.0f) + z * z) / 15.0f;
    if (bowl < 1.0f)
        height -= 2.0f * (1.0f - bowl * bowl);
    const float hill = std::sqrt((x + 200.0f) * (x + 200.0f) + z * z) / 15.0f;
    if (hill < 1.0f)
        height += 2.0f * (1.0f - hill * hill);
    return height;
}

// The same as one works it out by hand.
float meanAround(float x, float z, float half, float metres)
{
    const float step = 2.0f * half / kLandSide;
    const int r = static_cast<int>(metres / step + 0.5f);
    double sum = 0.0;
    for (int i = -r; i <= r; ++i)
        for (int k = -r; k <= r; ++k)
            sum += ground(0, x + i * step, z + k * step);
    return static_cast<float>(sum / ((2 * r + 1) * (2 * r + 1)));
}

} // namespace

int main()
{
    Land land;
    check(!land.begun() && !land.ready() && land.hollowAt(3.0f, 4.0f) == 0.0f, "nothing is known at first");
    land.begin(0.0f);
    check(!land.begun() && !land.step(ground, 0, 10), "a map without a width is left alone");

    for (const float half : { 256.0f, 1024.0f, 4096.0f })
    {
        const unsigned before = land.number();
        land.begin(half);
        int steps = 0;
        const std::chrono::steady_clock::time_point begun = std::chrono::steady_clock::now();
        while (!land.step(ground, 0, 7) && steps < 100000)
            ++steps;
        const double taken = std::chrono::duration<double>(std::chrono::steady_clock::now() - begun).count() * 1000.0;
        check(land.ready() && steps == (2 * kLandSide - 1) / 7, "it is there after as many rows as it has, twice");
        check(land.number() == before + 1 && !land.step(ground, 0, 7), "and only once");
        const float step = 2.0f * half / kLandSide;
        const float x = (std::floor((100.0f + half) / step) + 0.5f) * step - half, z = 0.5f * step;
        check(std::fabs(land.levelAt(x, z) - meanAround(x, z, half, 60.0f)) < 0.02f, "the level is the mean of a square");
        const float lower = (meanAround(x, z, half, 24.0f) - ground(0, x, z)) / 1.2f;
        check(std::fabs(land.hollowAt(x, z) - (std::min)(1.0f, (std::max)(0.0f, lower))) < 0.01f, "the hollow is told from its own square");
        check(land.hollowAt(100.0f, 0.0f) > 0.5f, "a bowl is a hollow");
        check(land.hollowAt(-200.0f, 0.0f) == 0.0f && land.hollowAt(0.0f, 100.0f) < 0.02f, "a hill is none, nor is a slope");
        check(land.levelAt(2.0f * half, 0.0f) == land.levelAt(half, 0.0f), "beyond the map it goes on as its edge");
        check(land.texels().size() == 2u * kLandSide * kLandSide, "two numbers for each place");
        float highest = -100000.0f;
        for (size_t i = 1; i < land.texels().size(); i += 2)
            highest = (std::max)(highest, land.texels()[i]);
        check(land.highest() == highest && highest >= land.levelAt(100.0f, 0.0f), "the highest of all levels is known");
        std::printf("half %4.0f m: hollow %.2f, level %.1f, %.0f ms in all\n", half, land.hollowAt(100.0f, 0.0f), land.levelAt(100.0f, 0.0f), taken);
    }
    land.forget();
    check(!land.begun() && land.hollowAt(100.0f, 0.0f) == 0.0f && land.highest() == 0.0f, "it is forgotten with its level");
    std::printf(s_wrong ? "%d wrong\n" : "all right\n", s_wrong);
    return s_wrong ? 1 : 0;
}
