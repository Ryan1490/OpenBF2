// [CHOSEN, not recovered] docs/weather.md. What went through the snow, as a picture that lies around the camera: WeatherTracks of
// openbf2_weather.fxh. It goes on at its edges, so that a camera that walks costs no more than the strip that it comes to. Asks for a
// way to draw, so that Code/Tests/weather_look.cpp can use it without the game.

#ifndef GEOM_WEATHER_TRACKPICTURES_H
#define GEOM_WEATHER_TRACKPICTURES_H

#include "../../Game/Weather/WeatherTracks.h"

struct IDirect3DDevice9;
struct IDirect3DSurface9;
struct IDirect3DTexture9;

namespace dice {
namespace hfe {
namespace geom {
namespace tracks {

enum Detail { None, Near, Whole, Far, DetailCount };        // openbf2.weatherLook.tracks

struct Corner
{
    float place[3];                     // on the target, -1 to 1
    float across, along, shape, way;    // -1.5 to 1.5: beyond 1 lies what was thrown up
    float width, length, deep, seed;    // half of them, metres
};

class Canvas
{
public:
    virtual ~Canvas() {}
    virtual IDirect3DDevice9* device() = 0;
    virtual void begin(IDirect3DSurface9* target) = 0;      // only what the scissor rectangle holds is to be drawn from here on
    virtual void end() = 0;
    // Shaders/openbf2_weather.fx: "WeatherTrack" keeps the greater of each number, "WeatherTrackFill" takes `share` of what is there.
    virtual void triangles(const char* technique, const Corner* corners, int count, float share) = 0;
};

// Once per picture, before the world is drawn. False when the card has no room for it.
bool advance(Canvas& canvas, Detail detail, const weather::Tracks& made, const Vec3& eye);
void forget();                          // nothing lies there: the next one begins anew
void release();                         // before the device is reset, too

IDirect3DTexture9* texture();           // 0: none
// WeatherData[13]: how much of it a metre is, x and z of its middle, half its width in metres.
void place(float out[4]);

} // namespace tracks
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_WEATHER_TRACKPICTURES_H
