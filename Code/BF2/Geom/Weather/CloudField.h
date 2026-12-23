// [CHOSEN, not recovered] docs/weather.md. The clouds in numbers: the volumes that their shapes are cut out of, where they are in a
// weather, what they let through and the colours they have over a map. Plain values, without the engine or a graphics card:
// Code/Tests/weather_look.cpp. The card works them out by the same rules, in Code/Shaders/openbf2_clouds.fx.

#ifndef GEOM_WEATHER_CLOUDFIELD_H
#define GEOM_WEATHER_CLOUDFIELD_H

#include "../../Game/Weather/Weather.h"
#include "../../Math/Vec3.h"

#include <vector>

namespace dice {
namespace hfe {
namespace geom {
namespace clouds {

struct Volume
{
    int across, high;                   // texels along x and z, and upwards; it goes on at every side
    std::vector<unsigned char> texels;  // x first, then height, then z
};
const Volume& shapes();                 // every value equally often. Made by all the cores there are when it is first asked for.
const Volume& details();
// Whether both are there. If not, they are made beside the game from now on, at half of the cores; finishShapes waits for the end of that.
bool shapesMade();
void finishShapes();
Volume smaller(const Volume& volume);   // half as large each way, for the next level of a texture

const float kShapeAcross = 5200.0f, kShapeHigh = 2600.0f, kDetailSize = 640.0f;     // metres

// Where they are now, over the whole map.
struct Field
{
    float  base, thickness;             // metres; the height is that of the world
    float  loss;                        // the share of light that a metre of the densest cloud takes
    float  drift[3];                    // metres they have gone since the map began
    float  half;                        // of the width of the map; 0: not known
    const weather::Weather* weather;
    float  air[3];                      // seeFar

    Field() : base(1200.0f), thickness(850.0f), loss(0.03f), half(0.0f), weather(0)
    {
        drift[0] = drift[1] = drift[2] = 0.0f;
        air[0] = air[1] = air[2] = 0.0f;
    }
    weather::Levels levelsOver(float x, float z) const;
};
// The layer of a weather over a ground whose highest place is `top`. Clouds with gaps between them stay above the height `eye`.
void place(Field& field, const weather::Layer& layer, float top, float eye);

// What of the sun comes through them to a place, 0 to 1. `sun`: the way to it.
float sunThrough(const Field& field, const Vec3& place, const Vec3& sun);
const float kShadeKeeps = 0.05f;        // of the sun, under the thickest
// And what of it comes through the sand in the air: a storm of it leaves next to no shadows, and lights the day from all sides instead.
float sunThroughSand(const weather::Levels& levels);

// How much light of the sky a ground under these clouds gets, against what it has on a clear day: `sky` and `sun` are what each of the two
// gives a ground in the open there. Clouds spread the light of the sun, so that the ground keeps most of its light; a storm takes more; a dark
// map keeps more of what it has, or nothing would be seen there, and most of it by night (Colours::night).
float skyGain(const weather::Levels& levels, float sky, float sun, float night);

// The colours over a map: `fog` the one that its distance fades into, `sun` that of its sun, 0 to 1.
struct Colours
{
    float sunLight[3], skyLight[3];     // of the clouds in the sun and under the sky
    float haze[3];                      // of the air at the horizon, which the ground fades into
    float hazeShare;                    // how much of that is the weather's, 0 to 1
    float air[3];                       // and what the weather's is like by itself: in the sky, that of the map shows through it
    float hazeUp;                       // how much air there is straight above
    float glow[3];                      // on the side of the sun
    float mist[3], dust[3];             // of a mist on the ground, and of the sand that a storm carries
    float within[3];                    // of the clouds, for who is in them
    float light[3];                     // times all that the map lights with
    float snow[3];                      // of what lies on the ground, in a white light
    float flake[3];                     // of what falls: times its colour
    float night;                        // whether this map is dark by itself, 0 to 1
};
// `over`: how much of the clouds is below the eye, 0 to 1. The colours that the map gives its weather come before those that are worked out.
Colours coloursFor(const weather::Levels& levels, const float fog[3], const float sun[3], float over);
// The air before the clouds, for who is among them or above them; `over`: how much of them is below him, and from below there is none of it. It
// is that of a clear day, and what is far away in it ends in the colour of the horizon. The pictures only keep how much light of the sun and
// of the sky comes from each side: `air` has that colour as so much of the two, and what a metre of it takes. `rest`: what they lack of it.
void seeFar(Field& field, const Colours& colours, float over);
void restOf(const Field& field, const Colours& colours, float rest[3]);
// A closed cover as one sees it from below, 0 to 1.
void seenAs(const Colours& colours, float cloud[3]);

} // namespace clouds
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_WEATHER_CLOUDFIELD_H
