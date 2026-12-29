#pragma once
// [CHOSEN, not recovered] docs/command-assets.md, "Vehicles". The vehicles that a commander can let fall, in the game; DropList.h is the rule. What a map has written in its
// Init.con is heard while it is being loaded and at no other time: a console, a server's or a player's, cannot change it. A map without such lines has the one of the original.

#include "DropList.h"

#include <string>
#include <vector>

namespace dice {
namespace hfe {

namespace world { class IObject; }

namespace command {
namespace drops {

const unsigned int kRidesBlock = 0x434D4456u;       // "CMDV", server to client: "v 1", then tell() of each one, a line for each

// ---- while a level is being loaded, by a server and by a client alike

void cleared();                                     // GameLogic::ClearDropVehicles
void levelBegins();                                 // from now on its scripts run
void original(int team, const std::string& vehicle);                // gameLogic.setTeamDropVehicle, whenever somebody calls it
void hear(const std::string& what, const std::vector<std::string>& with);       // one of our lines: "addTeamDropVehicle", { "2", "ustnk_m1a2" }
void levelRan(const std::string& ofMatch);          // they have run; `ofMatch`: write() of DropList.h, empty: the match has no lists of its own
void preCache();                                    // so that the first one that falls does not hold up a picture

// ---- the server

const std::vector<Choice>& of(int team);            // what there is for that side in this match
bool plain(int team);                               // as in the original: one at the most, of which nothing is said
void roundBegins();
Answer answerOf(int team, int place);
int  there(int team, int place);                    // how many of it stand on the map now
int  most(int team);                                // of all kinds together, at one time: gameLogic.setNumDropVehiclesForTeam, or two falls, each of as many as he may ask for
void numbered(int team);                            // that line has been run
int  nearest(int team, Answer& answer);             // the first one that is ready, else the one that will be next; -1: there is none
void wants(int team, const std::string& vehicle);   // for what falls next; empty: the first one that is ready
int  takes(int team);                               // the place of what falls now, and it is remembered; -1: nothing can
int  falls(int team);                               // that one
bool another(int team);                             // whether one more of it may fall with it
void fell(int team, world::IObject* vehicle);
std::string told(int team);                         // of a kRidesBlock; empty: as in the original
unsigned int stamp();                               // another number when told() may have something else to say

// ---- the client

const std::vector<Choice>& known();                 // of his side; empty: the server says nothing, and there is the one of the original at the most
unsigned int knownNumber();                         // another one each time
void received(const std::string& text);
void leaves();

} // namespace drops
} // namespace command
} // namespace hfe
} // namespace dice
