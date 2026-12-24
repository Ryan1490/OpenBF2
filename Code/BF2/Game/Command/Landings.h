// [CHOSEN, not recovered] docs/command-assets.md, "Men out of the sky". A place where a side, or one of its squads, comes to life for a while: under a parachute, or on the
// ground where a mod wants it so. It is a spawn group like that of a squad leader, so an unmodified client sees it on its map and can choose it.
//
// All of it is decided on the server. Asked elsewhere every one of these says that there is nothing.
#ifndef GAME_COMMAND_LANDINGS_H
#define GAME_COMMAND_LANDINGS_H

#include "../../Math/Vec3.h"

#include <vector>

namespace dice {
namespace hfe {

namespace world { class IPlayer; }

namespace command {

struct AssetSheet;
struct State;

// 0: it is open, else why not: "enemies" are too near, or there is no "sky". `squad`: for that one alone; 0: for the side.
const char* openLanding(int team, const AssetSheet& sheet, const std::vector<int>& notches, const Vec3& at, int squad);
void followLandings(double time);
void landingsAnew();                                        // another round

// Somebody is about to come to life (ServerGameLogic::uPlayingSpawning). EntersThere: where he begins, and how he is turned. EntersLater: as many have come as there were
// places; the next step of the server tells him to choose again.
enum Entrance { EntersAsEver, EntersThere, EntersLater };
Entrance entranceOf(world::IPlayer& player, Vec3& at, Vec3& turned);
void hasEntered(world::IPlayer& player, int group);         // the one that he had chosen: whoever plays on this computer has chosen none any more

int  landingFor(int team, int squad);                       // the spawn group of the one that is open for that squad alone; 0: there is none
void tellLandings(world::IPlayer& player, State& state);    // those that he may use, and for the commander all of his side

// openbf2.command.paradrop: whether there is one although no mod has written it. -1: in a local match, not on a dedicated server; 0: no; 1: yes
int  paradropRule();
void setParadropRule(int rule);
bool hasParadrop();

} // namespace command
} // namespace hfe
} // namespace dice

#endif // GAME_COMMAND_LANDINGS_H
