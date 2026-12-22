// [CHOSEN, not recovered] docs/weather.md. The mist on the ground and the sand of a storm on the graphics card: a volume before the
// camera (Code/Shaders/openbf2_air.fx), in the part of the picture of the ground that its level and its shade leave free
// (CloudPictures.h). Every surface reads there how much of it is before it.
//
// How thick it is follows from the weather alone (weather::mistIn): a player whose card is spared sees no further than the others.

#ifndef GEOM_WEATHER_AIRPICTURES_H
#define GEOM_WEATHER_AIRPICTURES_H

#include "CloudPictures.h"

namespace dice {
namespace hfe {
namespace geom {
namespace air {

enum Detail { None, Simple, Lying, Banks, Shafts, DetailCount };       // openbf2.weatherLook.fog: 1 without the volume, to 4

// What the shaders have to know: WeatherData [16] to [26] of openbf2_weather.fxh. `mode`: 0 nothing, 1 without the volume, 2 with it.
struct Place
{
    int   mode;
    float range;                                            // metres that the volume reaches
    float inset[2];                                         // half a texel of a tile
    float tile[2];                                          // of the picture of the ground
    int   across, slices;                                   // tiles beside each other, and all of them
};

// Once per picture. `lost`: of the light in a metre, where the camera is; `most`: anywhere, such as behind a wall of sand. False: the card
// has no room for the volume.
bool ready(IDirect3DDevice9* device, Detail detail, float lost, float most, Place& place);
void release();                                             // before the device is reset, too

// What lights the mist around it, at its finest: `range` metres far.
struct Lamp { Vec3 place; float range, light[3]; };
const int kMostLamps = 8;

// After the shadows of the sun. `constants`: WeatherData. `field`: the clouds, in case one flies in them. `drift`: metres that the wind has
// blown the banks; `warm`: the colour of the sun. The effect is shaders/openbf2_air.
void draw(clouds::Canvas& canvas, const Place& place, const float constants[][4], int count, const clouds::Field& field, const Vec3& eye,
          const float right[3], const float up[3], const float forward[3], const double drift[3], const float warm[3], const Lamp* lamps,
          int lampCount);

} // namespace air
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_WEATHER_AIRPICTURES_H
