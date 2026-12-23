// [CHOSEN, not recovered] docs/weather.md. The textures that water and snow on surfaces are made of, out of numbers alone: samplers s8,
// s10 and s11 of openbf2_weather.fxh. weather.txt can put textures of a mod in the place of the first and the last. Free of the game.

#ifndef GEOM_WEATHER_SURFACEPICTURES_H
#define GEOM_WEATHER_SURFACEPICTURES_H

struct IDirect3DDevice9;
struct IDirect3DTexture9;

namespace dice {
namespace hfe {
namespace geom {
namespace surfaces {

// Each goes on at its edges and has all its smaller levels. To be released before the device is reset. 0: there is no room.
IDirect3DTexture9* makeDrops(IDirect3DDevice9* device);         // rg the way that a drop leans, b where one is, a noise
IDirect3DTexture9* makePattern(IDirect3DDevice9* device);       // Game/Weather/WeatherPattern.h
IDirect3DTexture9* makeSnow(IDirect3DDevice9* device);          // rgb its colour, a how high it is

} // namespace surfaces
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_WEATHER_SURFACEPICTURES_H
