// Where drops hit the ground: Game/Weather/WeatherSplashes.h. weather_splashes.cmd builds and runs it.
#include "../BF2/Game/Weather/WeatherSplashes.h"

#include <cmath>
#include <cstdio>

using namespace dice::hfe;

namespace {

int s_wrong = 0;

void check(bool good, const char* what)
{
    if (!good)
        ++s_wrong;
    if (!good)
        std::printf("WRONG: %s\n", what);
}

float slope(void*, float x, float z) { return 0.1f * x - 0.05f * z; }

void rain(weather::Splashes& splashes, float seconds, float frame, float amount, const Vec3& eye, float aheadX = 0.0f, float aheadZ = 1.0f)
{
    for (float at = 0.0f; at < seconds; at += frame)
        splashes.step(frame, amount, eye, aheadX, aheadZ, &slope, 0);
}

} // namespace

int main()
{
    static weather::Splashes splashes;
    const Vec3 eye = { 40.0f, slope(0, 40.0f, -20.0f) + 1.7f, -20.0f };

    rain(splashes, 1.0f, 1.0f / 60.0f, 0.0f, eye);
    check(splashes.count() == 0, "none without rain");

    rain(splashes, 1.0f, 1.0f / 60.0f, 1.0f, eye);
    const int whole = splashes.count();
    check(whole > 900 && whole < weather::Splashes::kMost, "a storm has a thousand of them at once");
    int behind = 0;
    for (int i = 0; i < whole; ++i)
    {
        const weather::Splash& one = splashes.at(i);
        const float x = one.place.x - eye.x, z = one.place.z - eye.z, away = std::sqrt(x * x + z * z);
        check(away > 0.5f && away < 16.0f, "around the eye");
        check(std::fabs(one.place.y - slope(0, one.place.x, one.place.z)) < 0.001f, "on the ground");
        check(one.left <= 1.0f && one.size > 0.3f && one.size < 2.0f, "of some size");
        behind += z < 0.0f;
    }
    check(behind == 0, "before the camera");

    // One that is there keeps its place in the list.
    const int slot = splashes.slot(whole - 1);
    const Vec3 last = splashes.at(whole - 1).place;
    splashes.step(1.0f / 60.0f, 1.0f, eye, 0.0f, 1.0f, &slope, 0);
    bool found = false;
    for (int i = 0; i < splashes.count(); ++i)
        found = found || (splashes.slot(i) == slot && splashes.at(i).place.x == last.x && splashes.at(i).place.z == last.z);
    check(found, "it stays where it is in the list");

    const int before = splashes.count();
    splashes.step(0.0f, 1.0f, eye, 0.0f, 1.0f, &slope, 0);
    check(splashes.count() == before, "a paused game keeps them");

    rain(splashes, 0.4f, 1.0f / 144.0f, 0.5f, eye);
    check(std::fabs(splashes.count() - 0.5f * whole) < 0.15f * whole, "half the rain, half as many, however fast the pictures come");
    rain(splashes, 2.0f, 0.25f, 1.0f, eye);
    check(splashes.count() <= weather::Splashes::kMost, "never more than there is room for");
    rain(splashes, 0.4f, 1.0f / 60.0f, 1.0f, eye, 0.05f, 0.05f);
    behind = 0;
    for (int i = 0; i < splashes.count(); ++i)
        behind += splashes.at(i).place.z < eye.z;
    check(behind > splashes.count() / 3, "all around who looks straight down");

    rain(splashes, 0.3f, 1.0f / 60.0f, 0.0f, eye);
    check(splashes.count() == 0, "gone when the rain is over");
    const Vec3 high = { eye.x, eye.y + 40.0f, eye.z };
    rain(splashes, 0.3f, 1.0f / 60.0f, 1.0f, high);
    check(splashes.count() == 0, "none that nobody sees from up there");
    rain(splashes, 0.3f, 1.0f / 60.0f, 1.0f, eye);
    splashes.forget();
    check(splashes.count() == 0, "none of the level before");
    splashes.step(0.1f, 1.0f, eye, 0.0f, 1.0f, 0, 0);
    check(splashes.count() == 0, "none before the ground is known");

    std::printf(s_wrong ? "%d wrong\n" : "weather splashes: all passed\n", s_wrong);
    return s_wrong ? 1 : 0;
}
