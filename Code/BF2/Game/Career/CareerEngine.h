// [CHOSEN, not recovered] docs/career.md. The career of the player of this computer: counted while he hosts a match, kept beside the settings of
// his profile, and applied where a match says that weapons are opened by it (openbf2.kits.unlocks 2). Client images only.
#ifndef GAME_CAREER_CAREERENGINE_H
#define GAME_CAREER_CAREERENGINE_H

#include "Awards.h"
#include "Career.h"

namespace dice {
namespace hfe {

namespace world { class IObject; class IPlayer; }

namespace career {

struct Now
{
    bool    there;                          // a profile is chosen
    Record  record;
    Rules   rules;
    int     rank, toOpen;
    Numbers round;                          // of the one that is on, or was the last
    Service service;                        // badges, medals, ribbons, and what is counted for them
    Book    book;
    bool    plays;                          // a round is on that is counted
};
Now now();

int  highest(int place);                    // how many weapons the kits of that class can unlock; 0 outside of a level
bool open(int place, int known = 0);        // one more, now; known: how many there are, for where no level is loaded
unsigned version();                         // another one: something has changed that now() tells
void reset();                               // to nothing; what was there stays in another file until the next time

void step();                                // of the clock of the server

// Told by the engine where it happens, and by no script. Of anybody; only what the player of this computer does counts.
void did(const world::IPlayer& by, Count what);
void killed(const world::IPlayer& by, const world::IPlayer& whom, const world::IObject* weapon, const world::IObject* vehicle, bool blast);

// For the player of this computer, where weapons are opened by his career: how many he must have killed with this weapon before the accessory is
// his, and how many he has. False: it is open, or not a matter of the career.
bool closed(const std::string& weapon, const std::string& accessory, long& now, long& least);
// What he has on a server where the career decides. False: that is not for this player, or not so there.
bool unlocksOf(world::IPlayer& player, std::map<int, int>* unlocks);

} // namespace career
} // namespace hfe
} // namespace dice

#endif // GAME_CAREER_CAREERENGINE_H
