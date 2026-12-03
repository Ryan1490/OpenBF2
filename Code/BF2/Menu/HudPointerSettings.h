// [CHOSEN, not recovered] Client settings of the in-game HUD pointer (spawn screen, commander map,
// radio menus, TV missile cross).
//   openbf2.hud.pointer.perFrame 0/1  default 1. 1 = the pointer moves every rendered frame;
//                                     0 = retail, once per simulation tick.
//   openbf2.hud.pointer.speed <f>     default 1.0 = retail travel per mouse count. Lower values give
//                                     smaller steps, higher values a faster pointer.
#ifndef MENU_HUDPOINTERSETTINGS_H
#define MENU_HUDPOINTERSETTINGS_H

namespace dice {
namespace hfe {
namespace hud_pointer {

const float kMinSpeed = 0.05f;
const float kMaxSpeed = 10.0f;

struct Settings
{
    bool perFrame;
    float speed;
};

inline Settings& settings()
{
    static Settings value = { true, 1.0f };
    return value;
}

inline void setPerFrame(bool on) { settings().perFrame = on; }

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
