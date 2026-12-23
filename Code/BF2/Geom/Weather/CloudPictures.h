// [CHOSEN, not recovered] docs/weather.md. The clouds on the graphics card: a picture of the whole sky, worked out a piece at a time
// (Code/Shaders/openbf2_clouds.fx), another one of what lies below who flies in them, and the shade that they cast. It asks for a device, an effect and a way to draw with them, so that
// Code/Tests/weather_look.cpp can draw them without the game.
//
// The shade lies in one texture with what the ground of the level is like (Game/Weather/WeatherLand.h): the ground as the sky sees it,
// WeatherGround of openbf2_weather.fxh.

#ifndef GEOM_WEATHER_CLOUDPICTURES_H
#define GEOM_WEATHER_CLOUDPICTURES_H

#include "CloudField.h"

#include "../../Game/Weather/WeatherLand.h"

struct IDirect3DDevice9;
struct IDirect3DSurface9;
struct IDirect3DTexture9;
struct IDirect3DVolumeTexture9;
struct ID3DXEffect;

namespace dice {
namespace hfe {
namespace geom {
namespace clouds {

enum Detail { Flat, Light, Full, Fine, DetailCount };       // openbf2.weatherLook.clouds

class Canvas
{
public:
    virtual ~Canvas() {}
    virtual IDirect3DDevice9* device() = 0;
    virtual ID3DXEffect* effect() = 0;                      // shaders/openbf2_clouds; 0: there is none
    virtual void begin() = 0;                               // before the first target, and after the last
    virtual void end() = 0;
    virtual void target(IDirect3DSurface9* surface) = 0;
    virtual void square(const char* technique) = 0;         // from -1 to 1
};

// Everything that is made once: false when the card has no room for it. Without room for their pictures the clouds are flat.
// `flies`: the camera is close to the clouds, or above them.
bool ready(Canvas& canvas, Detail detail, bool shade, bool flies);
void release();                                             // before the device is reset, too

// Once per picture, before the world is drawn. `again`: the camera or the sky has jumped, nothing of what was drawn is any good.
void advance(Canvas& canvas, const Field& field, const Vec3& eye, const Vec3& sun, float ground, bool again);

// What a weather's flash is to them: metres from the eye, how bright.
struct Flash { float x, z, light; };
// `right`, `up`: of the camera at the edge of the picture; `width`, `height` of it in pixels.
void drawSky(Canvas& canvas, const Field& field, const Vec3& eye, const Vec3& sun, const float right[3], const float up[3],
             const float forward[3], const Colours& colours, const Flash* flashes, int count, int width, int height);
// The clouds below the camera, over what was drawn before: nothing while it is under them. `depth`: that of a pixel is the first number and
// the second one through the metres.
void drawBelow(Canvas& canvas, const Field& field, const Vec3& eye, const Vec3& sun, const float right[3], const float up[3],
               const float forward[3], const Colours& colours, const Flash* flashes, int count, int width, int height, const float depth[2]);
// CloudLayer, CloudDrift and the shapes, for another effect with openbf2_cloudfield.fxh.
void giveShapes(ID3DXEffect* effect, const Field& field);

// The ground as the sky sees it, for the other effects: first the hollows and the level of the whole map, a square of two thirds of its
// width; beside that the shade of the clouds around the camera, and below it what comes in beside the roofs there (ShelterPictures.h);
// under all of them the mist before the camera (AirPictures.h).
const int kGroundSide = weather::kLandSide * 3 / 2;
struct Ground
{
    IDirect3DTexture9* texture;                             // 0: there is none
    float shade[3];                                         // world x and z to its shade: offset x, offset z, scale; 0: no clouds
    float middle[2], half;                                  // of the square of the shade
    float land;                                             // from the middle of the map to the level: scale; 0: not known yet
};
const Ground& ground();
IDirect3DSurface9* groundSurface();                         // of its texture
unsigned short halved(float value);                         // as such a texture holds a number
bool shaped();                                              // the noise that the clouds are made of is there: `ready` was
// Needs no clouds. False when the card has no room for it.
bool groundReady(IDirect3DDevice9* device, const weather::Land* land);

} // namespace clouds
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_WEATHER_CLOUDPICTURES_H
