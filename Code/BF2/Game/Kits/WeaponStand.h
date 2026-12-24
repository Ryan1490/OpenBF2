// [CHOSEN, not recovered] docs/kits.md, "The thing in three dimensions": how a weapon stands before the camera of the page of the spawn. Without the
// engine: Code/Tests/weapon_stand.cpp.
#ifndef GAME_KITS_WEAPONSTAND_H
#define GAME_KITS_WEAPONSTAND_H

namespace dice {
namespace hfe {
namespace kits {

struct Region { float left, top, width, height; };          // of the window, 0 to 1
struct Bounds { float least[3], most[3]; };                 // of a mesh in its own space: right, up, ahead in metres

// How he has turned it: degrees, 0/0 is the side with the muzzle to the right; `larger` by the wheel, 1 fits into the region.
struct Turned { float turn, tilt, larger; };

// Rows right, up, ahead and place, in the space of the camera (right, up, ahead). It turns about its middle, which stands in the middle of the region,
// and fits into that however it is turned. What is a metre long or longer fills it; the shorter a thing is, the smaller it stands there, so that one sees
// which is the larger one of two (not quite as small as it would be: a grenade has to be seen, too). `half`: tangent of half the angle that the window is high; `aspect`: width by height of the window.
void standing(const Bounds& bounds, const Region& region, const Turned& turned, float half, float aspect, float (&rows)[12]);

} // namespace kits
} // namespace hfe
} // namespace dice

#endif // GAME_KITS_WEAPONSTAND_H
