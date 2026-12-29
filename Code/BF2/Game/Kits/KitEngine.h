// [CHOSEN, not recovered] docs/kits.md. Kits that a player puts together himself, in the engine. The server decides: a player says
// what he would like, and what he may not have is left out of the kit that he gets.
#ifndef GAME_KITS_KITENGINE_H
#define GAME_KITS_KITENGINE_H

#include "Accessories.h"
#include "KitLists.h"

namespace dice {
namespace hfe {
namespace world { class IObject; class IObjectTemplate; class IPlayer; }
namespace kits {

// openbf2.kits.mixing, enum Mixing: what may be exchanged where the mod has no file for a kit. This line and those below: docs/mod-functions.md.
int  mixing();
bool serverIsOurs();                            // the match is on this computer, or the server that it is on has said that it is one of OpenBF2
// Nothing is exchanged in this kit: what the mod has unlocked is chosen as the mod does it, which every server understands.
bool asTheMod(int team, int place);

// openbf2.kits.unlocks: who has what the mod unlocks. It came from a service of EA that is gone, so that a match on a local network and one's own
// have none of it by themselves (EarnedUnlocks). EveryUnlock: everybody on this server has all of it (ServerGameLogic::setUnlockAll, which retail
// never calls). OfCareer: so have the others, but the player of this computer what his career has opened (Game/Career).
enum Unlocks { EarnedUnlocks, EveryUnlock, OfCareer };
int  unlocks();
void openUnlocks();                             // once the level and the match have said who has them

// openbf2.kits.waitAfterDown: on this server, whoever has died waits as long as the server says. Otherwise, as in retail, the time that he lay
// there and could be helped up is taken off.
bool waitAfterDown();

// openbf2.kits.accessories: on this server, weapons may have what the mod offers for them (WeaponVariants.h).
bool accessories();
std::vector<const Accessory*> accessoriesFor(const std::string& weapon);       // for the player of this computer, wherever the server is

// openbf2.kits.bots: bots choose among the guns that are offered to them. What they do with the rest hangs on their class, and stays.
bool botsChoose();

void levelBegins();                             // the kits are those of its armies
void joins();                                   // this client is about to come to a server
void preCacheThings();                          // what the kits of the level may hold, before the meshes and the sounds are read (WeaponVariants.h)
void playerLeft(int id);

// The kit of a class of the side, 0 for none, and what may go into it. The file of the mod is Menu/KitBuilder/<kit>.con.
const Kit*         kitOf(int team, int place);
std::vector<Offer> offersFor(int team, int place);
const File*        fileOf(int team, int place);
const world::IObjectTemplate* templateOf(const std::string& item);
int slotOf(const world::IObjectTemplate* thing);               // its place in a kit, as its own files say; 0: it is no item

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

// openbf2.squads.cameras: a player who waits to come in may look over the shoulder of a mate of his squad. A server sends its clients what
// is around their own camera alone, so it has to know whom they look at, and says whether they may.
bool squadView();
bool squadViewAlive();                          // and not only while he waits to come back: openbf2.squads.cameras 2
bool sideView();                        // the same for a commander, with everybody of his side (docs/cameras.md)
void look(int mate);                            // the player of this computer; -1: at nobody
world::IPlayer* lookedAt(world::IPlayer& player);       // on the server, asked anew each time; 0: nobody

// ---- between a server and the clients that know of all this
const unsigned int kRulesBlock = 0x4B495452u, kWishBlock = 0x4B495457u, kLookBlock = 0x4B495456u;
std::vector<unsigned char> numbersOf(const std::vector<std::string>& accessories);      // in the order of the mod's files; of unknown ones none
std::vector<std::string>   namesOf(const std::vector<unsigned char>& numbers);
bool lookReceived(world::IPlayer* player, const void* data, unsigned int size);
std::vector<unsigned char> rulesMessage();
void tellRules();                               // they are others than before, in the middle of a match
void rulesReceived(const void* data, unsigned int size);        // by a client, which answers with a wish even when it has none
bool wishReceived(world::IPlayer* player, const void* data, unsigned int size);        // false: not one of these

} // namespace kits
} // namespace hfe
} // namespace dice

#endif // GAME_KITS_KITENGINE_H
