// [CHOSEN, not recovered] Not in Battlefield 2 1.50: what the local player's keys mean on foot. docs/controls.md
//
// Each option rewrites the sampled input of one tick, before the prediction and before the action is sent. The server
// sees keys that any player could have pressed, so an original server needs no change.
//
// The toggle of the crouch key follows BF2CE's CrouchToggle.cpp (AndreasLauvhjell/OpenBF2CE, 1fe1f0f72, GPL-3.0).

#ifndef GAME_GAMECLIENT_INPUTCOMFORT_H
#define GAME_GAMECLIENT_INPUTCOMFORT_H

#include "../../Core/BuildConfig.h"

#if !DEDICATED

namespace dice {
namespace hfe {

namespace io { class PlayerInput; }
namespace world { class IPlayer; }

namespace input_comfort {

struct Settings
{
    bool  parachuteOnJump;      // the jump key opens the parachute in a fall; its own key still does
    bool  holdToAim;            // aiming lasts as long as the key is held; off: each press changes it, as in retail
    bool  crouchToggle;         // one press crouches until the next one; off: held, as in retail
    bool  sprintToggle;         // one press sprints until the soldier stops; off: held, as in retail
    float aimSpeed;             // of the mouse while aiming, on top of the weapon's own factor; 1 is retail
    bool  windowsKey;           // it works outside of the full screen; off: never, as in retail
};

const Settings& settings();
void setParachuteOnJump(bool on);
void setHoldToAim(bool on);
void setCrouchToggle(bool on);
void setSprintToggle(bool on);
void setAimSpeed(float factor);
void setWindowsKey(bool on);

// Who lies there and waits for a medic gives up by holding the key to jump, which does nothing else then. 0 to 1: how much of the time he has
// held it. docs/kits.md
float givesUp();

// Once per sampled tick, by GameClient on a server and by GameServer in a game of this computer. `sampled` is false when no input was waiting; the keys then stay as they were last seen.
void apply(world::IPlayer* local, io::PlayerInput& input, bool sampled);

} // namespace input_comfort
} // namespace hfe
} // namespace dice

#endif // !DEDICATED

#endif // GAME_GAMECLIENT_INPUTCOMFORT_H
