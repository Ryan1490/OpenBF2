// [CHOSEN, not recovered] docs/weather.md. The textures that water and snow on surfaces are made of: samplers s8, s10 and s11 of
// openbf2_weather.fxh. A mod or a map can have textures of its own in the place of the first and the last. Free of the game.

#ifndef GEOM_WEATHER_SURFACEPICTURES_H
#define GEOM_WEATHER_SURFACEPICTURES_H

#include <vector>

struct IDirect3DDevice9;
struct IDirect3DTexture9;

namespace dice {
namespace hfe {
namespace geom {
namespace surfaces {

// Each goes on at its edges and has all its smaller levels. To be released before the device is reset. 0: there is no room.
IDirect3DTexture9* makeDrops(IDirect3DDevice9* device);         // rg the way that a drop leans, b where one is, a noise
IDirect3DTexture9* makePattern(IDirect3DDevice9* device);       // Game/Weather/WeatherPattern.h
// Out of any picture of snow that goes on at its edges: red, green, blue, alpha for each of its `side` x `side` texels.
IDirect3DTexture9* makeSnow(IDirect3DDevice9* device, int side, const std::vector<unsigned char>& texels);

// Makes it what the shaders take for snow: rgb is kSnowWhite on the whole, however dark or blue the picture was, and a is how high it lies,
// one half on the whole. That is its alpha if it says something, or else what is brighter is higher. `strength`: of spots and shapes, 1 for
// those of snow.
const float kSnowWhite = 0.8f;                                  // SNOW_WHITE of openbf2_weather.fxh
void whiten(std::vector<unsigned char>& texels, float strength);

} // namespace surfaces
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_WEATHER_SURFACEPICTURES_H
