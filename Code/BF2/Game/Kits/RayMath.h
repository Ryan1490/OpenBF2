// [CHOSEN, not recovered] docs/accessories.md, "Lasers and lamps": the numbers of it, nothing of the engine. Code/Tests/weapon_rays.cpp.
#ifndef GAME_KITS_RAYMATH_H
#define GAME_KITS_RAYMATH_H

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

} // namespace raymath
} // namespace kits
} // namespace hfe
} // namespace dice

#endif // GAME_KITS_RAYMATH_H
