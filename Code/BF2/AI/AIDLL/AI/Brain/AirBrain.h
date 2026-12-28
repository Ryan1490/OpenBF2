#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md, "Whoever flies": where a pilot goes whom a player has told something, himself or his squad.
//
// The shipped strategy hears of the orders of its own commander only, and a pilot without one of those circles where he is. How he flies there is not
// decided here.

#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {

class Bot;
class Information;

namespace brain {

// Over which place, how near counts as there, and how high above what lies there. False: nobody of flesh has told him anything.
bool flightTo(Bot* bot, Vec3& to, float& round, float& height);

// Whether those in the back get out here, or he himself when he is alone: 1 yes, 0 not here, -1 he has not been told, the original decides.
int dropsHere(Bot* bot, Information* aircraft, bool alone);

// What one falls on there: the ground, the deck of a ship; not the water. False: nothing to stand on.
bool landsDry(const Vec3& from, Vec3& below);

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
