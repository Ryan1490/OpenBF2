// [CHOSEN, not recovered] docs/accessories.md, "Lasers and lamps": the numbers of it, nothing of the engine. Code/Tests/weapon_rays.cpp.
#ifndef GAME_KITS_RAYMATH_H
#define GAME_KITS_RAYMATH_H

#include <cstddef>
#include <vector>

namespace dice {
namespace hfe {
namespace kits {
namespace raymath {

// Where a laser on the weapon in his own hands points to. Bullets go to the middle of the view whatever that weapon does, so one that he holds
// still points there. When it moves, with his steps, a shot or a new magazine, the laser moves with it.
class Rest
{
public:
    // `ahead`: the way of the barrel in the space of the view, right, up, ahead, of length one. `holds`: he is not at work on the weapon. `way`:
    // where the laser goes, in the same space.
    void follow(const float (&ahead)[3], float step, bool holds, float (&way)[3]);

private:
    bool  m_known = false, m_seen = false;
    float m_yaw = 0.0f, m_pitch = 0.0f;                 // of the barrel when he holds it still, degrees
    float m_lastYaw = 0.0f, m_lastPitch = 0.0f;
    float m_still = 0.0f;                               // for how long it has not moved, seconds
};

// The light of a lamp on what it falls on is that of a small lamp in the air a little before it: dynamic lights of the game shine to all sides.
struct Spot
{
    float before, range;                                // metres: how far before it, and how far it shines from there
    float strength;                                     // 0: nothing is near enough
};
Spot spotOf(float distance, float reach, float cone);

// How much of a lamp or a laser somebody sees who looks into it, 0 to 1. `cosine`: between the way of the light and the way to his eyes. `cone`:
// its whole angle, degrees.
float glare(float cosine, float cone);

// Half of the dot of a laser, metres, that far from the weapon.
float dotSize(float distance);

// How far the rays of all the others go is not asked for in every picture: one question costs as much as a shot, and a server has up to 255
// soldiers. An answer is good for that many seconds, that many metres away.
float goodFor(float distance);

// Until then: how far the ray goes when it still falls on the flat thing that it fell on, which is at `place` and faces to `normal`. `last`: how
// far it went, which is also the answer when it goes past that.
float along(const float (&from)[3], const float (&way)[3], const float (&place)[3], const float (&normal)[3], float last);

// Can something of the stretch between these two be in the picture? Both as the camera has them: right, up, ahead, metres. `wide`, `high`: how far
// the picture goes to each side and up, a metre ahead. `room`: around the stretch, metres.
bool inPicture(const float (&a)[3], const float (&b)[3], float wide, float high, float room);

// Whom to ask about now. `waits`: how long each has waited, in parts of what the last answer was good for; below 1 he is not due. The `most` who
// have waited longest, the longest first.
std::vector<std::size_t> nextOnes(const std::vector<float>& waits, std::size_t most);

} // namespace raymath
} // namespace kits
} // namespace hfe
} // namespace dice

#endif // GAME_KITS_RAYMATH_H
