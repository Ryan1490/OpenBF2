// [CHOSEN, not recovered] AIX build: the engine half of BF2142's autoControllers. See
// AutoControllerSeats.cpp and docs (AIX.md). Server only.

#ifndef GAME_GAMESERVER_AUTOCONTROLLERSEATS_H
#define GAME_GAMESERVER_AUTOCONTROLLERSEATS_H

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
