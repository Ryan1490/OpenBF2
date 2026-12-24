// [CHOSEN, not recovered] docs/squads.md. Who leads a squad and who may come back to it: the judge on the server, and what the player of
// this computer knows of it and asks for. The rules are in SquadRules.h.
#ifndef GAME_SQUADS_SQUADENGINE_H
#define GAME_SQUADS_SQUADENGINE_H

#include "SquadLink.h"
#include "SquadRules.h"

namespace dice {
namespace hfe {

namespace world { class IPlayer; }

namespace squads {

Rules& rules();                                 // of the matches of this server

// ---- the server. The shipped code of the squads asks this, one line each.
// A leader who is a player calls a bot of his side, also out of the squad of another bot. False: it is none of ours, and goes as in retail.
bool calls(int team, int squad, int player);
bool keepsOut(int team, int squad, world::IPlayer& player);     // its leader has removed him and not invited him since. He is told that it is closed
void removed(int team, int squad, int player);
void invited(int team, int squad, int player);
bool holdsBack(world::IPlayer& leader);         // the squad may not come in at him yet
void roundBegins();
void playerLeft(int player);
void step();                                    // of the clock of the server
void wishReceived(world::IPlayer* player, const void* data, unsigned int size);         // kWishBlock

// ---- the player of this computer
Lead lead();                                    // now. `speaks` is false on a server that knows nothing of this
void ask(const Wish& wish);
void stateReceived(const void* data, unsigned int size);        // kStateBlock
void joins();                                   // another server, which has said nothing yet

} // namespace squads
} // namespace hfe
} // namespace dice

#endif // GAME_SQUADS_SQUADENGINE_H
