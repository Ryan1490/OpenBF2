// [CHOSEN, not recovered] docs/kits.md. Kits that a player puts together himself, in the engine. The server decides: a player says
// what he would like, and what he may not have is left out of the kit that he gets.
#ifndef GAME_KITS_KITENGINE_H
#define GAME_KITS_KITENGINE_H

#include "KitLists.h"

namespace dice {
namespace hfe {
namespace world { class IObject; class IObjectTemplate; class IPlayer; }
namespace kits {

// openbf2.kits.mixing, enum Mixing: what may be exchanged where the mod has no file for a kit.
int  mixing();
void setMixing(int value);

void levelBegins();                             // the kits are those of its armies
void playerLeft(int id);

// The kit of a class of the side, 0 for none, and what may go into it. The file of the mod is Menu/KitBuilder/<kit>.con.
const Kit*         kitOf(int team, int place);
std::vector<Offer> offersFor(int team, int place);
const File*        fileOf(int team, int place);
const world::IObjectTemplate* templateOf(const std::string& item);

// For the player of this computer, wherever the server is; kept until the level ends.
void choose(int team, int place, const std::vector<Choice>& choices);
std::vector<Choice> chosen(int team, int place);

// On the server. False when he asks again too soon.
bool wish(world::IPlayer* player, int team, int place, const std::vector<Choice>& choices);
std::vector<Choice> wishOf(int player, int team, int place);
// The kit has been made for him and he has not picked it up yet.
void fill(world::IObject* kit, world::IPlayer* player);
// Somebody takes a kit from the ground: whose game cannot be told what is in it gets it as the mod has it.
void beforePickup(world::IObject* kit, world::IPlayer* player);

// ---- between a server and the clients that know of all this
const unsigned int kRulesBlock = 0x4B495452u, kWishBlock = 0x4B495457u;
std::vector<unsigned char> rulesMessage();
void rulesReceived(const void* data, unsigned int size);        // by a client, which answers with a wish even when it has none
bool wishReceived(world::IPlayer* player, const void* data, unsigned int size);        // false: not one of these

} // namespace kits
} // namespace hfe
} // namespace dice

#endif // GAME_KITS_KITENGINE_H
