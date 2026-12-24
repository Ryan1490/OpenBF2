// [CHOSEN, not recovered] docs/retail-fixes.md: A wheeled vehicle changes gear on a slope; A tank rolls out when its driver leaves.

#ifndef GAME_OBJECTS_GAME_DRIVEFIXES_H
#define GAME_OBJECTS_GAME_DRIVEFIXES_H

namespace dice {
namespace hfe {
namespace world {

// The highest gear that a wheeled vehicle may change up to where the road climbs by that sine. Retail knows 0.174, ten degrees:
// any gear below it, none above. So it climbs in the third to fourteen degrees and in the second to twenty.
inline int slopeGear(float climbs)
{
    return climbs < 0.242f ? 3 : climbs < 0.342f ? 2 : 1;
}

// The speed that a tank asks of its tracks, 1 being its fastest, a step after its engine has stopped: four metres a second less in
// a second. A track runs at 0.875 of the differential then.
inline float rollOut(float input, float differential, float dt)
{
    const float step = 4.0f / (differential > 1.0f ? 0.875f * differential : 0.875f) * dt;
    return input > step ? input - step : input < -step ? input + step : 0.0f;
}

} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_GAME_DRIVEFIXES_H
