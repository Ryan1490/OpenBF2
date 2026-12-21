// [CHOSEN, not recovered] docs/capture-zones.md: where somebody counts as being at a flag, by what he is. Shipped there is one
// ball for all of them, `radius`. Nothing in here needs the engine: Code/Tests/capture_zone.cpp.

#ifndef GAME_OBJECTS_GAME_CAPTUREZONE_H
#define GAME_OBJECTS_GAME_CAPTUREZONE_H

#include <cmath>

#include "../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace world {

enum CaptureKind
{
    CaptureSoldier,                         // a human on foot
    CaptureBot,                             // a bot on foot
    CaptureVehicle,                         // whatever carries somebody, whoever that is
    kCaptureKinds
};

// One zone: a ball, its upper half, or a box that turns with the flag. Anything off the ground counts by its own middle.
struct CaptureZone
{
    Vec3 centre;
    float radius;                           // of the ball, or of one around the box; <= 0: nobody is in it
    bool half;                              // the upper half of the ball only
    bool box;
    Vec3 size;                              // of the box in metres: across, up and along
};

// What a level says about its flag; anything left out is as shipped.
struct CaptureZones
{
    float radiusVehicle, radiusBot;         // < 0: left out; 0: they do not count
    Vec3 box, boxVehicle;                   // all three above 0, else left out
    Vec3 offsetVehicle;                     // from the foot of the flag, in place of radiusOffset
    bool moves;                             // the last one is there

    CaptureZones() : radiusVehicle(-1.0f), radiusBot(-1.0f), box(), boxVehicle(), offsetVehicle(), moves(false) {}

    static bool isBox(const Vec3& size) { return size.x > 0.0f && size.y > 0.0f && size.z > 0.0f; }
    // What a level may ask for: no more than a kilometre, and nothing that is no number.
    static float metres(float said, float least) { return said >= least && said <= 1000.0f ? said : said > 1000.0f ? 1000.0f : least; }
    static Vec3 metres(const Vec3& said, float least)
    {
        const Vec3 kept = {metres(said.x, least), metres(said.y, least), metres(said.z, least)};
        return kept;
    }
    bool areOwn() const { return radiusVehicle >= 0.0f || radiusBot >= 0.0f || isBox(box) || isBox(boxVehicle) || moves; }
};

// The zone for one kind. `flag`: its foot; `radius`, `offset`, `half`: as shipped.
inline CaptureZone captureZoneOf(const CaptureZones& zones, CaptureKind kind, const Vec3& flag, float radius, const Vec3& offset, bool half)
{
    const bool wheels = kind == CaptureVehicle, moved = wheels && zones.moves;
    const Vec3& by = moved ? zones.offsetVehicle : offset;
    const float own = wheels ? zones.radiusVehicle : kind == CaptureBot ? zones.radiusBot : -1.0f;
    CaptureZone zone;
    zone.centre.x = flag.x + by.x;
    zone.centre.y = flag.y + by.y;
    zone.centre.z = flag.z + by.z;
    // The box of the vehicles goes before their radius, any radius of their own before the box of all.
    zone.size = wheels && CaptureZones::isBox(zones.boxVehicle) ? zones.boxVehicle : zones.box;
    zone.box = CaptureZones::isBox(zone.size) && (own < 0.0f || (wheels && CaptureZones::isBox(zones.boxVehicle)));
    zone.half = half && !zone.box;
    zone.radius = zone.box ? 0.5f * std::sqrt(zone.size.x * zone.size.x + zone.size.y * zone.size.y + zone.size.z * zone.size.z)
                           : own >= 0.0f ? own : radius;
    return zone;
}

// Whether a place is inside the ball; just on it is outside, as shipped.
inline bool isInCaptureBall(const CaptureZone& zone, const Vec3& at)
{
    const float x = at.x - zone.centre.x, y = at.y - zone.centre.y, z = at.z - zone.centre.z;
    return zone.radius > 0.0f && x * x + y * y + z * z < zone.radius * zone.radius;
}

// Whether a place inside the ball is in the zone too. `across`, `up`, `along`: the axes of the flag.
inline bool isInCaptureZone(const CaptureZone& zone, const Vec3& at, const Vec3& across, const Vec3& up, const Vec3& along)
{
    const float x = at.x - zone.centre.x, y = at.y - zone.centre.y, z = at.z - zone.centre.z;
    const float high = x * up.x + y * up.y + z * up.z;
    if (!(zone.radius > 0.0f))
        return false;
    if (!zone.box)
        return !zone.half || !(high < 0.0f);
    return std::fabs(x * across.x + y * across.y + z * across.z) <= 0.5f * zone.size.x && std::fabs(high) <= 0.5f * zone.size.y
           && std::fabs(x * along.x + y * along.y + z * along.z) <= 0.5f * zone.size.z;
}

// Metres from the middle of the flag within which a bot on foot is in his zone whichever way he stands off it.
inline float captureRadiusForBots(const CaptureZones& zones, float radius)
{
    if (zones.radiusBot >= 0.0f)
        return zones.radiusBot;
    return CaptureZones::isBox(zones.box) ? 0.5f * (zones.box.x < zones.box.z ? zones.box.x : zones.box.z) : radius;
}

} // namespace world
} // namespace hfe
} // namespace dice

#endif
