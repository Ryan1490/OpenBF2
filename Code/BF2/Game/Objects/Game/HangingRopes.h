#pragma once
// [CHOSEN, not recovered] docs/bot-soldiers.md: the ropes and the lines that hang in the level, for bots.

#include <string>
#include <vector>

#include "../../../Math/Vec3.h"
#include "RopeFlight.h"

namespace dice {
namespace hfe {
namespace world {

class IPlayer;

struct HangingRope
{
    int id = 0;
    bool line = false;                              // a line to slide along, from `high` to `low`
    bool holds = true;                              // its hook does; else it flies, or lies there
    Vec3 low = {0.0f, 0.0f, 0.0f}, high = {0.0f, 0.0f, 0.0f};       // of a rope: where one gets hold of it first and last
    Vec3 hook = {0.0f, 0.0f, 0.0f};
    int riders = 0;
    int owner = -1;                                 // the player who has thrown it; -1 for a line
    float thrown = 0.0f;                            // at how many degrees
};

enum HangsOn { HangsOnNothing, HangsOnRope, HangsOnLine };

// The ropes, also those nobody can climb: then `low` and `high` are one. And the lines.
void hangingRopes(std::vector<HangingRope>& out);
HangsOn hangsOn(const IPlayer* player);
// How that weapon throws its rope; false for one that throws none.
bool ropeThrowOf(const std::string& weapon, RopeThrow& how);

} // namespace world
} // namespace hfe
} // namespace dice
