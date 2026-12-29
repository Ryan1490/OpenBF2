#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: who rides in which vehicle on the ground, for how long, and where it stops.
//
// A ride belongs to a vehicle: seats promised to men by name, a goal (that of its driver's squad), a place to stop at. The
// driver waits for those who have a seat; what has no armour lets everyone off before the enemy's fire and is left there,
// beside the way and never in a narrow passage; armour lets its passengers off and stays. The way it is driven is not
// decided here (docs/navmesh.md).
//
// Only with squadSystem and botSystem Advanced over the engine's own mesh; aircraft, boats and mounted guns are left to the
// original choice, and so is everyone whose squad a player leads.

#include <string>

#include "BrainContracts.h"

namespace dice {
namespace hfe {
namespace ai {

class Bot;
class BotMain;
class Information;

} // namespace ai
namespace io { class PlayerInput; }
namespace ai {
namespace brain {

bool crewsServe();                          // the layer is on
void thinkCrews();                          // once a frame at most; does something twice a second
void forgetCrews();                         // a new map

// ---- asked by BBChange

enum SeatWord
{
    SeatOriginal,                           // the original decides
    SeatKeep,                               // he stays where he is
    SeatTake,                               // into `seat`
    SeatLeave                               // out
};
SeatWord seatFor(Bot* bot, unsigned int& seat);
// Not a vehicle for him to pick by himself: rides are the squad's business, and he has just left this one.
bool refusesVehicle(Bot* bot, Information* vehicle);
// He has set out for something else than a ride, a gun, a boat, an aircraft: he does not change his mind every second.
void setsOutFor(BotMain* bot, unsigned int handle, double until);
void hasLeft(Bot* bot, unsigned int primary);       // as BF2CE's re-enter delay (their commit 3d6396a95) does it
// He got out of it less than twenty seconds ago: it is nothing to go back to.
bool leftJustNow(Bot* bot, Information* vehicle);
// In a helicopter in the air, whoever flies it and his passengers: what lies below leads to no flag, he does not jump yet.
bool keepsAboard(Bot* bot, Information* aircraft);
bool keepsGun(Bot* bot);                    // he sits at a gun that stands there, and stays (aiSettings.setBrain Fight.gunStay)

// ---- asked by BotSpawner

// The group of spawn points he comes back at, so that a squad fights together; 0 = the original decides.
int spawnsAt(BotMain* bot);

// ---- asked by the body

bool wheelsTo(Bot* bot, Vec3& to, float& near);     // where he drives; false = he has no ride, or not the wheel
bool holdsWheels(Bot* bot);                 // he stands, whatever the way
bool drivesRide(Bot* bot);                  // at the wheel of a ride
bool sailsRide(Bot* bot);                   // of one that is a boat
bool boatsNear(const Vec3& at);             // one lies within a walk from there, or has lain there before
bool mustDrive(Bot* bot);                   // he falls back, or gets away from where he was caught: no target stops him
void caughtWith(Information* primary);      // the engine keeps bots out of what one of them was stuck in: not for ever
void worksAtBlock(BotMain* bot, io::PlayerInput* input);    // after his plan: against what stops the way up

// ---- asked by the squad and the soldier

bool hasSeat(Bot* bot);                     // promised or taken
bool answersCalls(Bot* bot);                // for a lift: his squad does, not the original
// aiTemplatePlugIn.bailOutHealth, whichever brain he has: the share of health below which he gets out of that seat, < 0 when the
// mod's files say nothing about it; whether that is so now; and the share above which one gets into a vehicle.
float bailsOutBelow(unsigned int bot, Information* seat, int side);
bool bailsOut(Bot* bot);
// Armour of his side that has fallen back to be mended and stands there: the number of the object, 0 without one within so many metres.
unsigned int wornRide(int side, const Vec3& at, float within);
bool wornState(unsigned int object, Vec3& at, float& health);         // false: it is gone, or goes on
bool boatFor(BotMain* bot, unsigned int& seat, Vec3& at);           // for one who swims: a boat of ours beside him that has room
unsigned int wantedSeat(unsigned int bot);  // the one he set out for on his own, kNobody without
void watchesHealth(Bot* bot);               // says so when he does not get out all the same
float boardsAbove(Information* seat, int side);
float armourComing(int side, const Vec3& place);    // seconds until armour of that side covers it, < 0: none is on its way
bool seatTask(BotMain* bot, Task& task);    // for one on foot who has a seat
// Whether something that rolls stands there with a free wheel, nobody going to it.
bool seatsNear(int side, const Vec3& at, float metres);
// A free seat in what `his` sits in, else in the closest vehicle to him with room for two.
bool seatBeside(BotMain* bot, Information* his, unsigned int& seat, Vec3& at);
// docs/squads.md, "Orders": a vehicle that his leader has pointed at. The nearest one within so many metres that nobody has and a bot of this side may
// drive, by its handle, with where it stands and how many seats it has; kNobody: none. Bots who were on their way to it go elsewhere, and for as long as
// somebody is sent into it (seatIn) no other one sets out for it.
unsigned int emptyRide(int side, const Vec3& at, float metres, Vec3& where, int& seats);
// A seat in that one which is free, and which no other bot is on his way to: the wheel before the others.
bool seatIn(BotMain* bot, unsigned int vehicle, unsigned int& seat, Vec3& at);
void freesFrom(BotMain* bot, const char* why);      // from the seat that was promised to him, if he does not sit in it yet
void missesSeat(BotMain* bot, const char* why);     // he does not get to it

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
