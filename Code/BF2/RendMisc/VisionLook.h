// [CHOSEN, not recovered] docs/visions.md. How the picture is seen now: as ever, with amplified light, or by warmth. The renderer asks for it in each picture of the game
// (category 11, as RendMisc/OverlayFrame.h).
#ifndef RENDMISC_VISIONLOOK_H
#define RENDMISC_VISIONLOOK_H

namespace dice {
namespace hfe {

const unsigned int kVisionEvent = 47;

struct HeatSpot                         // a place that is warmer than the rest, in the world
{
    float place[3];
    float radius;                       // metres
    float heat;                         // 0 to 1
};

const int kHeatSpots = 4;
struct HeatThing                        // a soldier, a vehicle, a wreck
{
    void*    geometry = 0;              // of its world::IObject
    float    heat = 0.0f;               // 0 to 1, all over
    int      spots = 0;
    HeatSpot spot[kHeatSpots];
};

struct VisionLook
{
    int              kind = 0;          // Kind of Game/Vision/VisionBook.h: day, night, thermal, thermalBlack, fusion
    int              way = 0;           // from one to the next: 0 through dark, 1 iris, 2 out of focus
    float            cover = 0.0f;      // 0 to 1: how much of that there is now
    float            range = 900.0f;    // metres at which warmth is lost
    float            weak = 0.0f;       // 0 to 1: the battery ends, or the enemy jams
    const HeatThing* things = 0;
    int              count = 0;
    float            time = 0.0f;       // seconds
};

} // namespace hfe
} // namespace dice

#endif // RENDMISC_VISIONLOOK_H
