// [CHOSEN, not recovered] AIX build: the engine half of BF2142's autoControllers. See
// AutoControllerSeats.cpp and docs (ENHANCED.md). Server only.

#ifndef GAME_GAMESERVER_AUTOCONTROLLERSEATS_H
#define GAME_GAMESERVER_AUTOCONTROLLERSEATS_H

#include <string>

namespace dice {
namespace hfe {
namespace world {
class IObject;
class IPlayer;
class IPlayerControlObject;
}

namespace autocontroller {

// BF2142.exe 0x4A98C0, called by the server's object creation (0x4AB8A0) after the default team
// is set: the object and its children, each seat whose template names an autoController is
// registered with the AI image.
void registerSeats(world::IObject* object);

// [CHOSEN, not recovered] AIX: registers the seats created before the AI manager existed; called
// once per server update.
void flushPendingSeats();

// [CHOSEN, not recovered] AIX: level unload. Forgets the seats and frees every autoController
// player for the next level (the AI side is cleared by AIMain::reset).
void resetSeats();

// [CHOSEN, not recovered] AIX: the seat of an autoController player was destroyed. BF2142 does not
// kill such a player (it has its own AutoControllerDestroyed event); here the player leaves the
// seat without the PlayerKilled path, whose exit loop never ended for a player with no body.
void releaseSeat(world::IPlayer* player);

// BF2142 ObjectSpawner::setTeam (0x5AE490), after a mid-game team change of a spawner with
// teamOnVehicle: each seat of the spawned object that holds an autoController leaves a human
// occupant out (game +0xAC, 1, 1), then takes the new team (PCO +0x90 when +0x9C differs).
// [CHOSEN] limited to autoController seats: BF2's own spawner does not re-team its vehicles.
void spawnerTeamChanged(world::IObject* spawned, int team);

// [CHOSEN, not recovered] AIX sirenTemplate. on: the seat's fire arm of that template becomes the
// active weapon of its input (PIFire, PIAltFire or PIFlareFire, the seat's three weapon slots) and
// the input is returned, -1 when the seat has none; off: the slot's previous weapon comes back.
int switchSiren(world::IPlayer* player, const std::string& sirenTemplate, bool on);
// A wreck repaired back to life: its autoController seats register again.
void seatsRepaired(world::IObject* root);
// A human enters the seat: a siren still in place gives its slot back first.
void restoreSiren(world::IObject* seat);

// [CHOSEN, not recovered] AIX: round restart without unload (admin.restartMap). GameLogic::reset
// aborts when a seat is still occupied, and the autoController players are not in the player list it
// empties: every one leaves its seat first and the AI forgets the seats (releaseAllSeats); after
// the reset, the seats still in the world register again (registerSurvivingSeats).
void releaseAllSeats();
void registerSurvivingSeats();

// The seat, or null once it was destroyed.
world::IPlayerControlObject* findSeat(unsigned int seatId);

// BF2142 IGameServer +0xD8 (0x4A6040): id = 0x100 + count; -1 on failure.
int createPlayer();

// BF2142 IAIGameEffector::enterVehicle (0x89E720) with IGame +0xA8's fourth argument set.
bool enterSeat(world::IPlayer* player, unsigned int seatId, int team);

// True while IGame::enterVehicle runs for an autoController (its BF2142 fourth argument).
extern bool g_entering;

} // namespace autocontroller
} // namespace hfe
} // namespace dice

#endif
