// [CHOSEN, not recovered] docs/weather.md. The numbers that the shaders read the weather from: WeatherData of
// Shaders/openbf2_weather.fxh, which says what each of them is. Free of the game, for Code/Tests/weather_look.cpp too.

#ifndef GEOM_WEATHER_WEATHERCONSTANTS_H
#define GEOM_WEATHER_WEATHERCONSTANTS_H

#include "AirPictures.h"
#include "CloudPictures.h"
#include "WeatherFx.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace geom {
namespace weatherfx {

const int kConstants = 33;
typedef float Constants[kConstants][4];

struct Scene
{
    const Look*             look;
    const weather::Weather* weather;
    float    half;                          // of the map, metres
    Settings settings;

    struct Roofs { float x, z, half; };     // the middle of a map of them, and half its width
    Roofs    roofs[2];                      // near, and of the level
    int      roofSide;                      // texels
    float    roofScale, roofTop;            // of their depth: a metre, and its beginning

    const clouds::Ground* ground;
    bool     shade;                         // the clouds have theirs on it
    float    shadeHeight;                   // of the ground that it was drawn for

    double   seconds;
    float    sea;                           // its height
    const float* skyAbove;                  // on a clear day, or 0
    float    snowMetres;                    // that its texture covers
    float    tracks[4];                     // tracks::place
    float    shelter[4];                    // shelter::place
    float    strike[3], strikeLight;        // the way to the lightning, and its light

    air::Place mist;                        // air::ready
    Vec3     eye;
    float    right[3], up[3], forward[3];   // of the camera, the first two at the edge of the picture
    float    level;                         // the height of the ground around it on the whole
};

inline float within(float value) { return std::max(0.0f, std::min(1.0f, value)); }

// How far the clouds have closed the sky, for the way that its light comes.
inline float closedSky(const Look& look) { return within(look.levels.cloud * 1.4f - 0.3f); }

// The light of the sky on snow, which is a little darker than the clouds above it, and in the shade of a clear day has the blue of the sky.
// By night a map has a black sky and still lights what is white: the snow then goes by that.
inline void skyOnSnow(const Look& look, float light[3])
{
    const float grey = 0.3f * look.haze[0] + 0.55f * look.haze[1] + 0.15f * look.haze[2];
    const float lit = grey + look.colours.night * std::max(0.0f, 1.3f * look.groundSky - grey);
    for (int k = 0; k < 3; ++k)
        light[k] = (1.0f + 0.14f * closedSky(look)) * lit * (1.0f + 0.4f * (look.haze[k] / std::max(grey, 0.001f) - 1.0f)) * look.colours.light[k];
}

inline void fillConstants(const Scene& scene, Constants& c)
{
    const Look& look = *scene.look;
    std::memset(c, 0, sizeof(c));
    for (int side = 0; side < 2; ++side)
    {
        const Scene::Roofs& roof = scene.roofs[side];
        c[0][2 * side] = 0.25f / roof.half;
        c[0][2 * side + 1] = -0.5f / roof.half;
        c[1][2 * side] = (side ? 0.75f : 0.25f) + 0.25f / scene.roofSide - 0.25f * roof.x / roof.half;
        c[1][2 * side + 1] = 0.5f + 0.5f / scene.roofSide + 0.5f * roof.z / roof.half;
    }
    c[2][0] = -scene.roofScale;
    c[2][1] = scene.roofTop * scene.roofScale;
    c[2][2] = 0.5f / scene.roofSide;
    c[3][0] = look.levels.rain;
    c[3][1] = look.levels.snow;
    c[3][2] = scene.settings.surfaces ? look.wet : 0.0f;
    c[3][3] = scene.settings.surfaces ? look.cover : 0.0f;
    c[4][0] = static_cast<float>(std::fmod(scene.seconds, 1000.0));
    c[4][1] = look.windX;
    c[4][2] = look.windZ;
    c[4][3] = scene.sea;
    for (int k = 0; k < 3; ++k)
        c[5][k] = look.haze[k];
    c[5][3] = (scene.roofTop - 1.0f - 2.5f * scene.roofs[1].half / scene.roofSide) * scene.roofScale;

    const clouds::Ground& ground = *scene.ground;
    const bool shade = scene.shade && ground.shade[2] > 0.0f;
    const float steep = std::max(0.2f, look.sun.y);
    c[9][0] = look.skyShare;
    c[9][1] = look.sunShare * look.sunInSand;
    c[9][2] = look.sun.x / steep;
    c[9][3] = look.sun.z / steep;
    c[6][0] = shade ? ground.shade[0] + c[9][2] * scene.shadeHeight * ground.shade[2] : 0.0f;
    c[6][1] = shade ? ground.shade[1] + c[9][3] * scene.shadeHeight * ground.shade[2] : 0.0f;
    c[6][2] = shade ? ground.shade[2] : 0.0f;
    c[6][3] = std::max(clouds::kShadeKeeps, look.sunLeft);
    c[14][0] = ground.middle[0];
    c[14][1] = ground.middle[1];
    c[14][2] = shade ? 1.0f / ground.half : 0.0f;
    c[14][3] = 1.0f / std::max(0.25f, scene.snowMetres);

    // What lies on the ground, before the change that comes over the map and after it.
    const weather::State& state = scene.weather->state();
    const float most = std::max(std::max(state.wet, state.wetBefore), std::max(state.cover, state.coverBefore));
    const int detail = std::max(1, std::min(4, scene.settings.ground));
    c[2][3] = scene.settings.surfaces && most > 0.002f ? 1.0f + detail : 1.0f;
    c[10][0] = state.wetBefore;
    c[10][1] = state.wet;
    c[10][2] = state.coverBefore;
    c[10][3] = state.cover;
    // Weather::fallenAt, in pieces.
    const float from = state.after.from * 3.14159265f / 180.0f;
    const float middle = within((scene.weather->changeAt(0.0f, 0.0f) - 0.4f) / 0.6f);
    const float come = middle * middle * (3.0f - 2.0f * middle);
    c[15][0] = scene.half > 0.0f ? std::sin(from) / scene.half : 0.0f;
    c[15][1] = scene.half > 0.0f ? std::cos(from) / scene.half : 0.0f;
    c[15][2] = 1.6f * scene.weather->change() - 0.3f;
    c[15][3] = come > 0.0f ? 1.0f / come : 0.0f;

    // The sky that water mirrors: what a map shows straight above, and the clouds from below.
    static const float kAbove[3] = { 0.5f, 0.66f, 0.9f };
    for (int k = 0; k < 3; ++k)
    {
        c[12][k] = scene.skyAbove ? scene.skyAbove[k] : kAbove[k] * look.haze[k];
        c[11][k] = std::min(1.0f, 0.62f * look.colours.skyLight[k] + 0.1f * look.colours.sunLight[k] * look.sunMean + 0.12f * look.flash);
    }
    c[11][3] = shade && detail > 2 ? look.field.base : 0.0f;
    c[12][3] = ground.land;
    std::memcpy(c[13], scene.tracks, sizeof(c[13]));
    std::memcpy(c[32], scene.shelter, sizeof(c[32]));

    // Under clouds the light comes from above, and a little more from where the sun stands behind them.
    const float closed = closedSky(look);
    const float level = std::sqrt(look.sun.x * look.sun.x + look.sun.z * look.sun.z);
    c[7][0] = closed;
    c[7][1] = level > 0.01f ? closed * look.sun.x / level : 0.0f;
    c[7][2] = level > 0.01f ? closed * look.sun.z / level : 0.0f;
    c[7][3] = std::max(clouds::kShadeKeeps, look.sunMean);
    for (int k = 0; k < 3; ++k)
        c[8][k] = scene.strikeLight > 0.0f ? scene.strike[k] : k == 1 ? 1.0f : 0.0f;
    c[8][3] = scene.strikeLight;

    skyOnSnow(look, c[29]);
    for (int k = 0; k < 3; ++k)
    {
        c[30][k] = look.colours.light[k];
        c[31][k] = look.colours.snow[k];
    }
    c[29][3] = 1.0f / std::max(0.02f, look.groundSky);

    c[16][0] = scene.eye.x;
    c[16][1] = scene.eye.y;
    c[16][2] = scene.eye.z;
    const float high = weather::mistIn(look.levels).high;
    c[21][1] = 1.0f / high;
    c[21][2] = scene.level;
    c[21][3] = 0.5f * std::max(0.0f, scene.eye.y - scene.level - 2.0f * high);     // of the metres of clear air under the eye, before the mist counts
    const float sun = look.sunShare * look.sunLeft;
    c[23][0] = look.sun.x;
    c[23][1] = look.sun.y;
    c[23][2] = look.sun.z;
    c[23][3] = sun / std::max(0.05f, sun + look.skyShare);
    if (look.layer.lost > 0.0f)
    {
        c[27][0] = look.field.base;
        c[27][1] = look.field.base + look.field.thickness;
        c[27][2] = look.layer.lost;
        c[27][3] = 1.0f / look.field.thickness;
        for (int k = 0; k < 3; ++k)
            c[28][k] = std::min(1.0f, look.colours.within[k] + 0.3f * look.flash);
        c[28][3] = 1.0f;
    }

    if (scene.mist.mode)
    {
        const weather::Mist mist = weather::mistIn(look.levels);
        c[16][3] = 1.0f / scene.mist.range;
        const auto squared = [](const float* way) { return way[0] * way[0] + way[1] * way[1] + way[2] * way[2]; };
        const float across = squared(scene.right), up = squared(scene.up);
        for (int k = 0; k < 3; ++k)
        {
            c[17][k] = scene.right[k] / across;
            c[18][k] = scene.up[k] / up;
            c[19][k] = scene.forward[k];
            c[22][k] = std::min(1.0f, look.colours.mist[k] + 0.12f * look.flash);
            c[26][k] = std::min(1.0f, look.colours.dust[k] + 0.12f * look.flash);
        }
        c[17][3] = scene.mist.inset[0];
        c[18][3] = scene.mist.inset[1];
        c[19][3] = 0.5f / std::max(mist.lost, 0.000001f);
        c[20][0] = scene.mist.tile[0];
        c[20][1] = scene.mist.tile[1];
        c[20][2] = static_cast<float>(scene.mist.across);
        c[20][3] = static_cast<float>(scene.mist.slices);
        c[21][0] = mist.lost;
        c[22][3] = static_cast<float>(scene.mist.mode);

        const weather::Weather::Wall wall = scene.weather->wall();
        const float half = scene.half > 0.0f ? scene.half : 1.0e9f, along = std::sqrt(wall.alongX * wall.alongX + wall.alongZ * wall.alongZ);
        c[24][0] = wall.alongX / half;
        c[24][1] = wall.alongZ / half;
        c[24][2] = wall.come - 0.5f;
        c[24][3] = 1.0f / weather::sandIn(look.levels).high;
        c[25][0] = wall.before;
        c[25][1] = wall.after - wall.before;
        c[25][2] = wall.alongZ / along;
        c[25][3] = -wall.alongX / along;
        c[26][3] = wall.before > 0.0f || wall.after > 0.0f ? 1.0f : 0.0f;
    }
}

} // namespace weatherfx
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_WEATHER_WEATHERCONSTANTS_H
