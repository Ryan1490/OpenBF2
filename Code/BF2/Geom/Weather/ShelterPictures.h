// [CHOSEN, not recovered] docs/weather.md. What rain and snow do beside a roof: the wind carries them in, further where the roof is higher,
// and not at all where a wall holds it. The map of the roofs says what lies right under one and no more: a shed would have a line across
// its floor, as if it was cut.
//
// So the level is looked at from sixteen sides, up to forty degrees from straight above, and each place on the ground around the camera gets
// the share of them that see it. One look for each picture that is drawn, and none while the camera stays. CarriedIn of openbf2_weather.fxh
// reads the map that is ready, which lies on the picture of the ground (CloudPictures.h). It asks for a way to draw the level, so that
// Code/Tests/weather_ground.cpp can use it without the game.

#ifndef GEOM_WEATHER_SHELTERPICTURES_H
#define GEOM_WEATHER_SHELTERPICTURES_H

#include "CloudPictures.h"

namespace dice {
namespace hfe {
struct Mat4;
namespace geom {
namespace shelter {

class Level
{
public:
    virtual ~Level() {}
    virtual float heightAt(float x, float z) = 0;           // of the ground, or of the water above it
    // What stands between `low` and `high`, x and z, into this depth buffer, which is cleared before, and out of its hands after. `texel`: metres.
    // False: the level is not there yet.
    virtual bool draw(IDirect3DSurface9* colour, IDirect3DSurface9* depth, const Mat4& matrix, const float low[2], const float high[2],
                      float texel) = 0;
};

// Once per picture, before the world is drawn, with an effect that has shaders/openbf2_air. `top` is over all that stands there, and
// `depthScale` how much of the depth buffer a metre is.
void advance(clouds::Canvas& canvas, Level& level, const Vec3& eye, float top, float depthScale);
void stale();                           // something was destroyed or put up: it is worked out again
void release();                         // before the device is reset, and with the level
void place(float out[4]);               // WeatherData[32]

} // namespace shelter
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_WEATHER_SHELTERPICTURES_H
