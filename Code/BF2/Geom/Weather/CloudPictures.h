// [CHOSEN, not recovered] docs/weather.md. The clouds on the graphics card: a picture of the whole sky, worked out a piece at a time
// (Code/Shaders/openbf2_clouds.fx), and the shade that they cast. It asks for a device, an effect and a way to draw with them, so that
// Code/Tests/weather_look.cpp can draw them without the game.

#ifndef GEOM_WEATHER_CLOUDPICTURES_H
#define GEOM_WEATHER_CLOUDPICTURES_H

#include "CloudField.h"

struct IDirect3DDevice9;
struct IDirect3DSurface9;
struct IDirect3DTexture9;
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

// Everything that is made once: false when the card has no room for it.
bool ready(Canvas& canvas, Detail detail, bool shade);
void release();                                             // before the device is reset, too

// Once per picture, before the world is drawn. `again`: the camera or the sky has jumped, nothing of what was drawn is any good.
void advance(Canvas& canvas, const Field& field, const Vec3& eye, const Vec3& sun, float ground, bool again);

// What a weather's flash is to them: metres from the eye, how bright.
struct Flash { float x, z, light; };
// `right`, `up`: of the camera at the edge of the picture; `width`, `height` of it in pixels.
void drawSky(Canvas& canvas, const Field& field, const Vec3& eye, const Vec3& sun, const float right[3], const float up[3],
             const float forward[3], const Colours& colours, const Flash* flashes, int count, int width, int height);

// The shade, for the other effects: its texture, or 0; world x and z to its coordinates: offset x, offset z, scale.
IDirect3DTexture9* shade(float place[3]);

} // namespace clouds
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_WEATHER_CLOUDPICTURES_H
