// [CHOSEN, not recovered] docs/hud-extended.md, "The vehicle before him". Which vehicle with a free seat a man on foot stands at or looks at. The game of 2005 asks
// the same of its entry points for its voice, "press ... to enter the vehicle": nothing here is about one that the other side holds, or that he cannot see.
#ifndef MENU_HUDEXTENDED_HUDRIDE_H
#define MENU_HUDEXTENDED_HUDRIDE_H
#if !DEDICATED

#include "../../Math/Vec3.h"

#include <string>

namespace dice {
namespace hfe {
namespace world { class IPlayer; }
namespace hud {
namespace extended {

struct Ride
{
    bool        there = false, ready = false;   // ready: he is near enough to get in
    int         free = 0;                       // seats
    float       distance = 0.0f;                // metres
    std::string name;                           // of a text of the game
};

const Ride& rideOf(world::IPlayer* onFoot, double now);     // once a picture; it looks around five times in a second. Null: there is none
bool        rideCorners(Vec3 (&out)[8]);                    // of the box around it, as it stands now
void        forgetRide();

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
#endif // MENU_HUDEXTENDED_HUDRIDE_H
