// [CHOSEN, not recovered] docs/command-assets.md. What a commander has in the air over a place: the drone that looks (docs/ability-radar.md, Missions) and the one that
// jams (JamField.h). One of a group at a time, over a place or along with a squad, for as long as its craft and its trailer live.
//
// All of it is decided on the server. Asked elsewhere every one of these says that there is nothing.
#ifndef GAME_COMMAND_FLIGHTS_H
#define GAME_COMMAND_FLIGHTS_H

#include "../../Math/Vec3.h"

#include <string>
#include <vector>

namespace dice {
namespace hfe {

namespace world { class IObject; class IPlayer; }

namespace command {

struct AssetSheet;
struct Sighting;
struct State;
struct Threat;

// One of the mod, KindRecon or KindJam. 0: it is on its way, else why not. `squad`: it goes along with that one; 0: it stays there.
const char* takeOff(int team, int asset, const AssetSheet& sheet, const std::vector<int>& notches, const Vec3& at, int squad);
// The drone of the game has started, however it was asked for.
void droneFlies(int team, const Vec3& at, float seconds);

// The scan is told to the commander alone. A squad that has asked for it has one look over the whole map out of it: whoever is found then is on its maps for as long as a mark of
// the scan stays (gameLogic.satelliteScanVisibleTime).
void scanFor(int team, int squad);

void followFlights(double time);
void flightsAnew();                                         // another round

// The craft over a side has something to do there; how it moves with whom it goes along with, metres a second.
bool flies(int team);
bool driftOf(int team, const Vec3& craft, Vec3& drift);
// Seconds until another one of that group can start; 0: at once.
float busyFor(int team, const std::string& group);

// Whether somebody stands where the enemy jams his map: nobody tells him where the enemy is. Quick while nothing is jammed.
bool jams();
bool mapJammed(world::IPlayer& player);
// Who stands at that place is hidden from what looks from above for that side.
bool hiddenFrom(int team, const Vec3& at);
// What the drone of the game sees comes to him as measurements of the server: he needs none of the objects.
bool measures(world::IPlayer& player);

// For GameLogic::findBestTargetObject. `from`: the weapon, or the missile on its way; `by`: that one itself; `launcher`: what it has been fired from.
bool lockRefused(const Vec3& from, world::IObject* launcher, const world::IObject* by, world::IObject* targetRoot);
void lockWasRefused(const world::IObject* by);              // and there was nothing else

// What a commander without a player's eyes knows from it, men who are not there among them.
bool droneSees(int team, std::vector<Sighting>& all);       // false: it is not the server that measures
void decoysFor(int team, std::vector<Sighting>& all);

void tellFlights(world::IPlayer& player, State& state);     // his part of it

// What the side hears when this one finds somebody new: .radar radarSound, or that of the game; empty: nothing.
std::string contactSound(const AssetSheet& sheet);

// GameServer tells everybody in it that a missile has found it: for a commander who is a bot.
void warned(world::IObject* vehicle);
void threatsOf(int team, std::vector<Threat>& all);
bool jamsFor(int team, double seconds);                     // something of that side has jammed for so long already

// Whoever leads that squad, else one of the others who live; 0: nobody does.
world::IPlayer* headOf(int team, int squad);

} // namespace command
} // namespace hfe
} // namespace dice

#endif // GAME_COMMAND_FLIGHTS_H
