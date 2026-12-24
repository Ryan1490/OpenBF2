// [CHOSEN, not recovered] docs/command-assets.md, "What flies about a place and shoots": the gunship of a commander. Nobody sits in it. The server leads it round, and lets its
// shells go like those of any other weapon, so an unmodified client sees them, and the craft if the mod has one.
//
// All of it is decided on the server. Asked elsewhere every one of these says that there is nothing.
#ifndef GAME_COMMAND_SHIPS_H
#define GAME_COMMAND_SHIPS_H

#include "../../Math/Vec3.h"

#include <vector>

namespace dice {
namespace hfe {

namespace world { class IObject; class IPlayer; }

namespace command {

struct AssetSheet;
struct State;

// 0: it is there, else why not. `player`: who commands, -1: nobody.
const char* sendShip(int team, int asset, const AssetSheet& sheet, const std::vector<int>& notches, const Vec3& at, int player);
// It is there already: whoever asks for it again says where it shoots, for a while. 0: it does, else why not.
bool shipFlies(int team, int asset);
const char* aimShip(int team, int asset, const Vec3& at, int player);
// Where it can shoot: for a commander who is a bot. False: there is none that he aims.
bool shipReaches(int team, int asset, Vec3& over, float& metres);

// ServerGameLogic::giveDamage: the part of a hit that the armour of that object feels. 1, but for the craft of a ship whose health a mod has written.
float partOfHit(const world::IObject* armoured);

void followShips(double time);
void shipsAnew();                                           // another round
void tellShips(world::IPlayer& player, State& state);       // of his side

} // namespace command
} // namespace hfe
} // namespace dice

#endif // GAME_COMMAND_SHIPS_H
