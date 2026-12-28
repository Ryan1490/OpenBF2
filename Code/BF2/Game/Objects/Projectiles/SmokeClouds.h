// [CHOSEN, not recovered] docs/retail-fixes.md: Smoke hides from bots.
#ifndef GAME_OBJECTS_PROJECTILES_SMOKECLOUDS_H
#define GAME_OBJECTS_PROJECTILES_SMOKECLOUDS_H

#include "SmokeRules.h"
#include "../../../Math/Vec3.h"

#include <string>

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

// Gas that fills a room is there: what the sprites of its effect (smoke.insteadOf) do to whoever stands in it, ObjectTemplate.blurryVisionTime, blurryVisionHoldTime and gasCloudDamage.
bool gasOn(const Vec3& head, float& blur, float& hold, float& damage);

// openbf2.smoke.volume, docs/smoke-volume.md: smoke fills the room that it is in, the same on the server and on every computer that shows it.
bool fillsRooms();
// Whether smoke that stops `what` (Settings::Blocks) lies between the two points, thick enough to hide one from the other. Never without smoke that fills rooms.
bool blocks(const Vec3& from, const Vec3& to, unsigned what);
// An explosion, and a round on its way: both leave a hole for a while.
void blast(const Vec3& at, float radius);
void shot(const Vec3& from, const Vec3& to, bool traced);
void step();                // of a server: smoke begins and goes on whether somebody asks for it or not
bool isAnywhere();          // some smoke fills a room now
void log(bool on);          // openbf2.smoke.log: a line in OpenBF2.log, OpenBF2_server.log on a dedicated server, for each smoke
// The words of ObjectTemplate.smoke.blocks.
unsigned    blocksOf(const std::string& words);
std::string wordsOf(unsigned blocks);
// Some smoke takes the place of this effect on the screen (ObjectTemplate.smoke.insteadOf), and whether it does so now.
void standsFor(const std::string& effect);
bool isStoodFor(const std::string& effect);
void frame();               // once a picture, on a computer that shows the game
void levelEnds();

} // namespace smoke
} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_PROJECTILES_SMOKECLOUDS_H
