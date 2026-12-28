#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md, "Whoever does not show himself any more".

#include "CoverMap.h"

namespace dice {
namespace hfe {
namespace ai {

class BotMain;

namespace brain {

struct Hunt
{
    bool on = false;
    Contact man;                            // where he was seen last
    double since = 0.0, there = -1.0;       // when he set out, and when he got to where he sees that place
    double idle = 0.0;                      // nobody in sight since then
    double asked = 0.0, rests = 0.0;        // not again before
};

// Whether this one goes after somebody who has gone into hiding near the place they hold or take, and to where: beside him. `flag` and
// `within`: whoever is that near to it keeps them from taking it; 0: nobody does. `rests`: he is at his place; on his way there he
// goes only after one of those.
bool goesHunting(BotMain* bot, const CoverQuery& query, const Vec3& flag, float within, bool rests, float pressure, Hunt& hunt, Place& place);
// Why it is over; 0: it is not.
const char* huntEnds(BotMain* bot, Hunt& hunt, bool arrived, bool sees, bool called);
void stopHunt(BotMain* bot, Hunt& hunt, const char* why);

struct HuntStats { int sent = 0, met = 0, empty = 0, broken = 0; };
HuntStats& huntStats(int side);
void forgetHunts();                         // a new map

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
