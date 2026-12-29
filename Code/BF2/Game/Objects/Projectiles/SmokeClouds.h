// [CHOSEN, not recovered] docs/retail-fixes.md: Smoke hides from bots.
#ifndef GAME_OBJECTS_PROJECTILES_SMOKECLOUDS_H
#define GAME_OBJECTS_PROJECTILES_SMOKECLOUDS_H

#include "SmokeRules.h"
#include "../../../Math/Vec3.h"

#include <string>

namespace dice {
namespace hfe {
namespace openbf2_channel { struct RoomSmokeMessage; }

namespace world {

class IObject;

namespace smoke {

// A projectile that makes smoke was launched. The cloud goes with it until leave().
void follow(IObject* projectile, const Settings& settings);
// The projectile is gone; its cloud stays where it was. `at` is null when the object is being deleted.
void leave(const IObject* projectile, const Vec3* at);
// A shell landed: a cloud of its own, there.
void burst(const Vec3& at, const Settings& settings, unsigned of = 0);         // `of`: the template of the round, if there was one
// openbf2.smoke.play: as if this round had landed there, for everybody in the match. What comes back is where, or why not.
std::string place(const std::string& round, const Vec3& at);
// The server tells somebody who has just come of the smoke that is there, and his game makes it: as old as it is by then.
void tellPeer(int connection);
void told(const openbf2_channel::RoomSmokeMessage& message);
// An explosion throws up dust there (fx.cloud). False: enough of it hangs about already, or it is out of sight here; then its particles do what they can.
bool dust(const Vec3& at, const Settings& settings);
// What is left to see of one point from the other, through all the smoke between them and what explosions have thrown up. The one sum that everybody asks: bots, names, what locks on.
Sight sight(const Vec3& from, const Vec3& to);
inline bool hides(const Vec3& from, const Vec3& to) { return sight(from, to).hidden; }
// The cloud of tear gas around a place: its middle, and how far it reaches now. False without one.
bool gasAt(const Vec3& at, Vec3& middle, float& radius);

// Gas that fills a room is there: what it does to whoever stands in it (smoke.gasBlur, gasHold, gasDamage).
bool gasOn(const Vec3& head, float& blur, float& hold, float& damage);

// openbf2.smoke.volume, docs/smoke-volume.md: smoke fills the room that it is in, the same on the server and on every computer that shows it.
bool fillsRooms();
// Whether smoke that stops `what` (Settings::Blocks) lies between the two points. Names, tags and marks go where an outline is left; for the rest nothing may be left. Never without smoke that fills rooms.
bool blocks(const Vec3& from, const Vec3& to, unsigned what);
// An explosion, and a round on its way: both leave a hole for a while.
void blast(const Vec3& at, float radius);
void shot(const Vec3& from, const Vec3& to, bool traced);
void step();                // of a server: smoke begins and goes on whether somebody asks for it or not
bool isAnywhere();          // some smoke fills a room now
bool logs();
void watch(bool on);        // openbf2.smoke.watch: five times a second a line with what is left to see of what the middle of the picture points at
void log(int much);         // openbf2.smoke.log: a line in OpenBF2.log, OpenBF2_server.log on a dedicated server, for each smoke; 2: and a file with the walls about it
void frame();               // once a picture, on a computer that shows the game
void levelEnds();

} // namespace smoke
} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_PROJECTILES_SMOKECLOUDS_H
