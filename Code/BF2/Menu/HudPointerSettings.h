// [CHOSEN, not recovered] Client settings of the in-game HUD pointer (spawn screen, commander map,
// radio menus, TV missile cross).
//   openbf2.hud.pointer.perFrame 0/1  default 0 = retail: the pointer moves once per simulation tick
//                                     and the two settings below have no effect. 1 = the mouse moves
//                                     the pointer every rendered frame. The environment variable
//                                     OPENBF2_HUD_POINTER=1 starts the client with 1.
//   openbf2.hud.pointer.screenPixels 0/1  default 1. Applies while perFrame is 1.
//                                     1 = speed 1.0 moves the pointer one screen pixel per mouse
//                                     count at any resolution; 0 = speed 1.0 is retail travel, which
//                                     is a fixed share of the HUD and grows in pixels with resolution.
//                                     The commander and map modes keep their retail ratio to the
//                                     pointer sensitivity (half with the shipped 20 and 40).
//   openbf2.hud.pointer.speed <f>     default 1.0. Applies while perFrame is 1. Lower values give
//                                     smaller steps, higher values a faster pointer.
// All three are client display state. No value here is sent over the network.
#ifndef MENU_HUDPOINTERSETTINGS_H
#define MENU_HUDPOINTERSETTINGS_H

#include <cstdlib>
#include <cstring>

namespace dice {
namespace hfe {
namespace hud_pointer {

const float kMinSpeed = 0.05f;
const float kMaxSpeed = 10.0f;

struct Settings
{
    bool perFrame;
    float speed;
    bool screenPixels;
};

inline bool perFrameAtStart()
{
    const char* const text = std::getenv("OPENBF2_HUD_POINTER");
    return text && std::strcmp(text, "1") == 0;
}

inline Settings& settings()
{
    static Settings value = { perFrameAtStart(), 1.0f, true };
    return value;
}

inline void setPerFrame(bool on) { settings().perFrame = on; }
inline void setScreenPixels(bool on) { settings().screenPixels = on; }

inline void setSpeed(float speed)
{
    if (!(speed >= kMinSpeed))                  // also catches NaN
        speed = kMinSpeed;
    if (speed > kMaxSpeed)
        speed = kMaxSpeed;
    settings().speed = speed;
}

} // namespace hud_pointer
} // namespace hfe
} // namespace dice

#endif // MENU_HUDPOINTERSETTINGS_H
