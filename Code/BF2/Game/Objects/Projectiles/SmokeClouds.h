// [CHOSEN, not recovered] docs/retail-fixes.md: Smoke hides from bots.
#ifndef GAME_OBJECTS_PROJECTILES_SMOKECLOUDS_H
#define GAME_OBJECTS_PROJECTILES_SMOKECLOUDS_H

#include "SmokeRules.h"
#include "../../../Math/Vec3.h"

namespace dice {
namespace hfe {

namespace world {

class IObject;

namespace smoke {

// A projectile that makes smoke was launched. The cloud goes with it until leave().
void follow(IObject* projectile, const Settings& settings);
// The projectile is gone; its cloud stays where it was. `at` is null when the object is being deleted.
void leave(const IObject* projectile, const Vec3* at);
// A shell landed: a cloud of its own, there.
void burst(const Vec3& at, const Settings& settings);
// Whether the clouds between the two points hide one from the other.
bool hides(const Vec3& from, const Vec3& to);
// The cloud of tear gas around a place: its middle, and how far it reaches now. False without one.
bool gasAt(const Vec3& at, Vec3& middle, float& radius);

} // namespace smoke
} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_PROJECTILES_SMOKECLOUDS_H
