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
    double longest = 30.0;                  // seconds he gives himself; more up a ladder
    double idle = 0.0;                      // nobody in sight since then
    double asked = 0.0, rests = 0.0;        // not again before
    bool tank = false;                      // docs/bot-brain.md, "Armour": with a launcher, to where he gets it from the side
    bool looks = false;                     // for one nobody has seen: he only looks into a place
    double atFlag = -1.0, lookNot = 0.0;    // at the flag since then; not looking again before
};

// Whether this one goes after somebody who has gone into hiding near the place they hold or take, and to where: beside him. `flag` and
// `within`: whoever is that near to it keeps them from taking it; 0: nobody does. `rests`: he is at his place; on his way there he
// goes only after one of those.
bool goesHunting(BotMain* bot, const CoverQuery& query, const Vec3& flag, float within, bool rests, float pressure, Hunt& hunt, Place& place);
// The flag does not turn although he is at it, and nobody is in sight: somebody is there. Whether he looks for him, and where: where none of
// them sees from where they are and none has been lately, on roofs and upper floors first.
bool goesLooking(BotMain* bot, Information* own, const Vec3& pole, float radius, float pressure, Hunt& hunt, Place& place);
// Whether he goes for this tank with his launcher, which reaches so many metres, and to where: in reach, beside or behind it, three at most of a side.
bool goesAfterTank(BotMain* bot, const CoverQuery& query, const Contact& tank, float reach, float pressure, Hunt& hunt, Place& place);
// Why it is over; 0: it is not.
const char* huntEnds(BotMain* bot, Hunt& hunt, bool arrived, bool sees, bool called);
void stopHunt(BotMain* bot, Hunt& hunt, const char* why);

// Whom one of his squad is on his way round to: those who stay fire at the place until he is there. False: nobody.
bool mateGoesTo(BotMain* bot, Contact& man);
void dropHunt(unsigned int bot);            // he is dead, or no longer ours
// Where somebody hides whom a grenade that goes from `least` to `most` metres with that blast would reach; false: nobody.
bool grenadeAt(BotMain* bot, float least, float most, float blast, Vec3& at);
// Men in the open that one shell reaches at once: at least `few` of them, from `least` to `most` metres away. For a launcher.
bool groupAt(BotMain* bot, float least, float most, float blast, int few, Vec3& at);

struct HuntStats { int sent = 0, met = 0, empty = 0, broken = 0, looked = 0, found = 0, tanks = 0; };
HuntStats& huntStats(int side);
void forgetHunts();                         // a new map

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
