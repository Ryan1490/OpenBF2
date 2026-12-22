// [CHOSEN, not recovered] docs/weather.md. Where drops hit the ground around the eye: a list for the renderer, which draws a small crown for
// each (Geom/Weather/WeatherDraw.cpp). Of a client alone and never told to anybody: it changes nothing but the picture.

#ifndef GAME_WEATHER_WEATHERSPLASHES_H
#define GAME_WEATHER_WEATHERSPLASHES_H

#include "../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace weather {

struct Splash
{
    Vec3  place;
    float left;                         // 1 when it hits, 0 when nothing of it is left
    float size;                         // times the usual one
};

class Splashes
{
public:
    enum { kMost = 1400 };
    typedef float (*HeightAt)(void* from, float x, float z);

    Splashes();
    // `rain` 0 to 1; (aheadX, aheadZ) the way that the camera looks: they fall where it sees them.
    void step(float seconds, float rain, const Vec3& eye, float aheadX, float aheadZ, HeightAt height, void* from);
    void forget();                      // another level

    int count() const { return m_count; }
    int slot(int i) const { return (m_first + i) % kMost; }     // the same for one splash as long as it is there
    const Splash& at(int i) const { return m_ring[slot(i)]; }

private:
    Splash   m_ring[kMost];             // the oldest first
    int      m_first, m_count;
    unsigned m_seed;
    float    m_owed;                    // the part of one that this step had no room for
};

} // namespace weather
} // namespace hfe
} // namespace dice

#endif // GAME_WEATHER_WEATHERSPLASHES_H
