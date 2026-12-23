// [CHOSEN, not recovered] docs/weather.md. What went through the snow: soles, wheels, chains, the belly of a man, explosions, bullets. A list for
// the renderer, which draws them into the snow (Geom/Weather/TrackPictures.cpp). Of a client alone and never told to anybody: it changes
// nothing but the picture.

#ifndef GAME_WEATHER_WEATHERTRACKS_H
#define GAME_WEATHER_WEATHERTRACKS_H

#include "../../Math/Vec3.h"

#include <cmath>

namespace dice {
namespace hfe {
namespace weather {

enum Shape { Sole, Tyre, Chain, Belly, Crater, Shot, ShapeCount };      // openbf2_weather.fx, TrackPixel

struct Track
{
    float x, z;                         // its middle
    float alongX, alongZ;               // half of its length, the way that it was made
    float across;                       // half of its width, metres
    float deep;                         // 0 to 1
    float way;                          // metres that this wheel had gone at its beginning; -1 or 1 for a left or a right sole
    float fallen;                       // Tracks::fallen when it was made
    int   shape;
};

struct Tracks
{
    enum { kMost = 32768 };
    Track    ring[kMost];
    unsigned count;                     // ever made on this level; the last one is ring[(count - 1) % kMost]
    unsigned level;                     // another number for each level
    double   fallen;                    // snow since the level began, in what fills a track once
};
// How much is left of one, 0 to 1.
inline float leftOf(const Track& track, double fallen)
{
    const double since = fallen - track.fallen;
    return since <= 0.0 ? 1.0f : static_cast<float>(std::exp(-since));
}

#if DEDICATED
inline void stepped(const Vec3&, const Vec3&, bool, bool, int) {}
inline void rolled(const void*, float, const Vec3&, float, int) {}
inline void blown(const Vec3&, float, float, int) {}
inline bool struck(const Vec3&, float, float, int) { return false; }
#else
// Each does nothing unless snow lies there. `material`: what the map has in this place.
void stepped(const Vec3& place, const Vec3& ahead, bool left, bool prone, int material);
// `wheel`: which one; `mass`: of the whole vehicle in kilograms.
void rolled(const void* wheel, float mass, const Vec3& place, float up, int material);
// An explosion. Mods let bullets explode too, with metres of radius and no damage, for what one hears and sees of it: that digs no hole.
void blown(const Vec3& place, float radius, float damage, int material);
// Something hits what is there; `up`: of its normal, `size`: metres of the decal that the mod has for that. True: snow lies there, and the
// mark is drawn into it. Decals are of the ground under it, brown or black, and lie on top.
bool struck(const Vec3& place, float up, float size, int material);

void tracksBegin();                     // another level
void tracksStep(double seconds, float snow, const Vec3& eye);
const Tracks& tracks();
#endif

} // namespace weather
} // namespace hfe
} // namespace dice

#endif // GAME_WEATHER_WEATHERTRACKS_H
