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
    bool  room;                 // for the pictures of an effect (SmokeRooms.h): how far the walls are, instead of the sky

    Making() : cubic(0.0f), heat(0.0f), windX(0.0f), windZ(0.0f), room(false) { from.x = from.y = from.z = 0.0f; }
};

// A place that an explosion or a round has cleared: a ball about `a`, or all along the way from `a` to `b`.
struct Hole
{
    Vec3  a, b;
    float radius;               // metres
    float left;                 // 1: open, 0: closed again
    float glow;                 // 1: a tracer has just gone through, 0: nothing glows there
};

// How it is at a moment.
struct Moment
{
    float front;                // metres of way that it has come
    float thick;                // 1, or more of a round that makes thicker smoke
    float lasts;                // 1; on its way to 0 while it thins out: it is torn into wisps, and they get thinner
    const Hole* holes;
    int   holeCount;

    Moment() : front(0.0f), thick(1.0f), lasts(1.0f), holes(0), holeCount(0) {}
};

const float kCell = 0.25f;                      // metres
const int   kAcross = 112, kHigh = 64;          // cells along x and z, and upwards: 28 by 16 metres
const int   kBelow = 20;                        // of them, below the source
const float kWayStep = 0.125f;                  // metres of way to one step of a byte: 31 m at the most
const int   kBytes = 4;                         // of a cell
const float kBeyond = 1.2f;                     // metres that what is drawn may move out of it, as it rolls
const float kEdge = 4.0f;                       // metres of way over which it gets thick, behind its front: a veil first, then wisps, then all of it

// The cells of a volume, wherever they are kept.
struct Cells
{
    const unsigned char* texels;                // Volume::texels
    Vec3                 low;                   // the corner of the first one
    float                full;                  // more than 1 in a small closed room
};
// Of a volume that was made for a room alone. Whether a wall stands between two places; not outside of the volume.
bool parted(const Cells& cells, const Vec3& a, const Vec3& b);
// How far the nearest wall is on each side of a place, along x, y and z; `most` where there is none so near, or nothing is known.
void clearAbout(const Cells& cells, const Vec3& place, float most, float (&low)[3], float (&high)[3]);
// How thick it is there: 0 to 1, more in a small closed room.
float thickAt(const Cells& cells, const Vec3& at, const Moment& now);
// What the holes leave of it there.
float leftByHoles(const Vec3& at, const Moment& now);
// Metres of smoke of thickness 1 on the way, looked at every `step` metres.
float between(const Cells& cells, const Vec3& from, const Vec3& to, const Moment& now, float step);

class Volume
{
public:
    Volume() : m_low(), m_from(), m_reach(0.0f), m_full(1.0f), m_windX(0.0f), m_windZ(0.0f) {}

    // `corners`: three to a face, in the world, of whatever stops smoke, seen from either side. Their order makes no difference.
    // `before`: the volume that it has been until now, of the same source, with its front at `held` metres. What is out stays as it is, and goes on from there: a wall that has gone since lets it
    // through, and where a vehicle stood it closes. There is more of it then: what streams out has not left the room empty.
    void make(const Making& making, const std::vector<Vec3>& corners, const Volume* before = 0, float held = 0.0f);
    bool made() const { return !m_texels.empty(); }

    // Four bytes to a cell, x first, then height, then z: its way from the source in kWayStep, 255 where nobody knows; 255 where smoke gets to, 0 where it does not; how much of the sky it has, 255 in the open and
    // less with each metre into a building; nothing. For a room, instead of the last two: where walls stand (1, 2, 4: on the way to the next cell along x, y, z), and half cells to the nearest one. A cell beside one that it gets to has a way as well, so that a card that blends the cells finds it as thick at the wall as before it.
    const std::vector<unsigned char>& texels() const { return m_texels; }
    const Vec3& low() const { return m_low; }                   // the corner of the first cell
    float reach() const { return m_reach; }                     // metres of way, with all the smoke there is
    float full() const { return m_full; }                       // more than 1: a closed room that is smaller than the smoke
    const Vec3& from() const { return m_from; }
    const Vec3& start() const { return m_start; }               // the middle of the cell that it comes out into
    float windX() const { return m_windX; }                     // none under a roof
    float windZ() const { return m_windZ; }
    // Metres of way that `share` of it (0 to 1) takes.
    float frontAt(float share) const;
    // Of one that has a volume before it: how much is out with the front there, how much there is at all, and where the front is with so much.
    float amountAt(float front) const;
    float amount() const { return m_amounts.empty() ? 0.0f : m_amounts.back(); }
    float frontWith(float amount) const;
    // The corners of what lies within `way` metres of way, whole cells.
    void box(float way, Vec3& low, Vec3& high) const;

    Cells cells() const { const Cells all = { made() ? &m_texels[0] : 0, m_low, m_full }; return all; }
    float thickAt(const Vec3& at, const Moment& now) const { return smoke::thickAt(cells(), at, now); }
    float between(const Vec3& from, const Vec3& to, const Moment& now) const { return smoke::between(cells(), from, to, now, kCell); }

private:
    struct Span { unsigned char low[3], high[3]; };             // cells; none while a low one is larger

    Vec3                       m_low, m_from, m_start;
    std::vector<unsigned char> m_texels;
    std::vector<float>         m_amounts;       // cells of whole smoke while the front is at so many kWayStep
    std::vector<Span>          m_spans;         // the same
    float                      m_reach, m_full, m_windX, m_windZ;
};

// Metres of way over which it gets thick, behind a front that has come so far.
float edgeOf(float front);
// How thick it is on the whole at that share of the edge, 0 at the front, 1 where it is all there. The picture tears it into wisps and heaps (openbf2_smokelook.fxh): this is their mean,
// but for that they leave kDrawn of whole smoke, for which it is drawn so much thicker.
float thickOf(float share);
const float kDrawn = 0.70f;
// What is left of that share while it thins out.
inline float torn(float share, float lasts) { return share * (0.5f + 0.5f * lasts); }

// What of the light gets through so many metres, when one sees `clear` metres far into it: a twentieth at that distance.
float leftOf(float metres, float clear);

} // namespace smoke
} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_SMOKE_SMOKEVOLUME_H
