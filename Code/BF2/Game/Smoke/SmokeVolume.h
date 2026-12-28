// [CHOSEN, not recovered] docs/smoke-volume.md. Smoke that fills the room it is in: which way it goes from where it comes out, around the walls, and how much of it is between two points.
// Plain arithmetic, without the engine: Code/Tests/smoke_volume.cpp. The same walls and the same place give the same volume on every computer, so nothing of it is sent.
#ifndef GAME_SMOKE_SMOKEVOLUME_H
#define GAME_SMOKE_SMOKEVOLUME_H

#include "../../Math/Vec3.h"

#include <vector>

namespace dice {
namespace hfe {
namespace world {
namespace smoke {

struct Making
{
    Vec3  from;                 // where it comes out
    float cubic;                // cubic metres of it
    float heat;                 // -1: it creeps along the floor and down the stairs; 1: it rises and spreads under the ceiling
    float windX, windZ;         // metres a second

    Making() : cubic(0.0f), heat(0.0f), windX(0.0f), windZ(0.0f) { from.x = from.y = from.z = 0.0f; }
};

// A place that an explosion or a round has cleared: a ball about `a`, or all along the way from `a` to `b`.
struct Hole
{
    Vec3  a, b;
    float radius;               // metres
    float left;                 // 1: open, 0: closed again
};

// How it is at a moment.
struct Moment
{
    float front;                // metres of way that it has come
    float thick;                // 1: as thick as it gets; less while it thins out
    const Hole* holes;
    int   holeCount;

    Moment() : front(0.0f), thick(1.0f), holes(0), holeCount(0) {}
};

const float kCell = 0.25f;                      // metres
const int   kAcross = 112, kHigh = 64;          // cells along x and z, and upwards: 28 by 16 metres
const int   kBelow = 20;                        // of them, below the source
const float kWayStep = 0.125f;                  // metres of way to one step of a byte: 31 m at the most
const float kEdge = 1.2f;                       // metres of way over which it gets thick, behind its front

class Volume
{
public:
    Volume() : m_low(), m_reach(0.0f), m_full(1.0f) {}

    // `corners`: three to a face, in the world, of whatever stops smoke, seen from either side. Their order makes no difference.
    void make(const Making& making, const std::vector<Vec3>& corners);
    bool made() const { return !m_texels.empty(); }

    // Four bytes to a cell, x first, then height, then z: its way from the source in kWayStep; 255 where smoke gets to, 0 where it does not; how much of the sky it has, 255 in the open and
    // less with each metre into a building; nothing. A cell beside one that it gets to has a way as well, so that a card that blends the cells finds it as thick at the wall as before it.
    const std::vector<unsigned char>& texels() const { return m_texels; }
    const Vec3& low() const { return m_low; }                   // the corner of the first cell
    float reach() const { return m_reach; }                     // metres of way, with all the smoke there is
    float full() const { return m_full; }                       // more than 1: a closed room that is smaller than the smoke
    // Metres of way that `share` of it (0 to 1) takes.
    float frontAt(float share) const;

    // 0 to 1, more in a small closed room.
    float thickAt(const Vec3& at, const Moment& now) const;
    // Metres of smoke of thickness 1 on the way.
    float between(const Vec3& from, const Vec3& to, const Moment& now) const;

private:
    static const int           kBytes = 4;
    Vec3                       m_low;
    std::vector<unsigned char> m_texels;
    std::vector<unsigned>      m_counts;        // cells by their way, those before included
    float                      m_reach, m_full;
};

// Metres of way over which it gets thick, behind a front that has come so far.
float edgeOf(float front);

// What of the light gets through so many metres, when one sees `clear` metres far into it: a twentieth at that distance.
float leftOf(float metres, float clear);

} // namespace smoke
} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_SMOKE_SMOKEVOLUME_H
