#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: what really stands in a soldier's way, and the way round it.
//
// The mesh of the map knows neither vehicles nor wrecks, and goes through some of its own pipes and walls. So his own
// collision is asked about the next few metres of his path, and a search over what it says leads him round. Where he gets
// nowhere all the same he goes back the way he came, and remembers the place.

#include <string>
#include <vector>

#include "BrainContracts.h"

namespace dice {
namespace hfe {
namespace ai {

class Bot;

namespace brain {

// Asked by the walk of every plan, in place of the original's wide circle round the middle of a vehicle. `next`: the
// next point of his path; `goal`: its end; `object`: what he wants to reach, kNobody without one. A direction of zero:
// he waits. False: the original decides.
bool steer(Bot* bot, const Vec2& next, const Vec3& goal, unsigned int object, Vec2& direction);
// He goes round something, and a corner of that way is near.
bool turnsOnDetour(unsigned int bot, const Vec3& at);
bool isShut(unsigned int bot);              // he has looked all around: nothing leads there
std::string whatHolds(unsigned int bot);    // the thing in his way just now, for the journal; empty: none
// -1, or the SoldierPose his way asks for: upright to jump, flat to slip off what he hangs on.
int poseForWay(unsigned int bot);
void restLegs(Bot* bot);                    // every frame: lets go of the jump

// A place he gave up. Those two of them gave up are no places for the whole team, for the rest of the game.
void forsake(int side, const Vec3& place, unsigned int bot);
bool isForsaken(int side, const Vec3& place);

struct DetourStats
{
    int looks = 0, searches = 0, found = 0, shut = 0, hops = 0, missed = 0, hung = 0, turned = 0, questions = 0;
    double microseconds = 0.0, worst = 0.0;
};
DetourStats& detourStats();
void forgetDetours();                       // a new map

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
