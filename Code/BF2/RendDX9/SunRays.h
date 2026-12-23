// [CHOSEN, not recovered] docs/sun-rays.md. Sunlight in the haze: the fog of a level takes the light of the sun where nothing
// stands in its way, and stays darker in the shadow of houses and trees. It reads the maps of the sun's shadows (Geom/SunShadows.h)
// and the depth of the scene (SceneDepth.h).
#ifndef BF2_RENDDX9_SUNRAYS_H
#define BF2_RENDDX9_SUNRAYS_H

namespace dice {
namespace hfe {
namespace dx9rend {
namespace scenedepth { struct Frame; }
namespace sunrays {

// openbf2.sunRays.* (SceneDepthConsole.cpp). Values outside a sensible range are clamped where they are used.
struct Settings
{
    bool  enabled;              // off by default
    float strength;             // how much of the haze shows the light
    float shade;                // how much darker the haze is in a shadow, 0 to 1
    float dust;                 // haze that the fog of the level leaves out: the share of the view it takes in 100 metres
    float range;                // metres in front of the camera
};
Settings& settings();

void draw(const scenedepth::Frame& frame);
void releaseDeviceObjects();

} // namespace sunrays
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif
