// [CHOSEN, not recovered] docs/career.md. The career of the player of this computer: counted while he hosts a match, kept beside the settings of
// his profile, and applied where a match says that weapons are opened by it (openbf2.kits.unlocks 2). Client images only.
#ifndef GAME_CAREER_CAREERENGINE_H
#define GAME_CAREER_CAREERENGINE_H

#include "Career.h"

#include <map>

namespace dice {
namespace hfe {

namespace world { class IPlayer; }

namespace career {

struct Now
{
    bool    there;                          // a profile is chosen
    Record  record;
    Rules   rules;
    int     rank, toOpen;
    Numbers round;                          // of the one that is on, or was the last
};
Now now();

int  highest(int place);                    // how many weapons the kits of that class can unlock; 0 outside of a level
bool open(int place);                       // one more, now
void reset();                               // to nothing; what was there stays in another file until the next time

void step();                                // of the clock of the server
// What he has on a server where the career decides. False: that is not for this player, or not so there.
bool unlocksOf(world::IPlayer& player, std::map<int, int>* unlocks);

} // namespace career
} // namespace hfe
} // namespace dice

#endif // GAME_CAREER_CAREERENGINE_H
