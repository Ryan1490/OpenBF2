// [CHOSEN, not recovered] AIX build: the engine half of BF2142's autoControllers.
// Addresses are BF2142 1.51 BF2142.exe; the behaviour is recovered there and written for this
// fork, which BF2 1.50 does not have.

#include "AutoControllerSeats.h"

#include <map>
#include <string>

#include "../../AI/AIInterface/IAIAutoControllersManager.h"
#include "../../Core/ClassManager.h"
#include "../../Core/Ids.h"
#include "../../Core/WeakPtr.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../GameLogic/Player.h"
#include "../IGame.h"
#include "../Objects/IObject.h"
#include "../Objects/Game/PlayerControlObject.h"
#include "../Objects/Game/AutoController.h"   // autoControllerLog

namespace dice {
namespace hfe {

extern ClassManager* classManager;
extern IGame* game;

namespace autocontroller {

bool g_entering = false;

namespace {

std::map<unsigned int, WeakPtr<world::IObject> >& seats()
{
    static std::map<unsigned int, WeakPtr<world::IObject> > table;
    return table;
}

void registerOne(world::IObject* object)
{
    world::IPlayerControlObject* const pco = static_cast<world::IPlayerControlObject*>(
        object->queryInterface(world::IID_IPlayerControlObject));
    if (!pco)
        return;
    // The soldier also answers IID_IPlayerControlObject but is not a PlayerControlObject (Soldier
    // derives from Bundle + IPlayerControlObject): the cast below would read garbage. Soldiers
    // carry no autoController (BF2142 tests the PCO template's +0x110 name only).
    if (object->getTemplate() && object->getTemplate()->getClassID() == world::CID_SoldierTemplate)
        return;
    const std::string& name =
        static_cast<world::PlayerControlObject*>(pco)->getAutoControllerTemplateName();
    if (name.empty())
        return;
    ai::IAIAutoControllersManager* const manager = static_cast<ai::IAIAutoControllersManager*>(
        classManager->getSimpleSingleton(std::string(ai::autoControllersManagerName())));
    if (!manager)
        return;
    seats()[object->getObjectId()] = object->getWeakPtr();
    manager->registerAutoController(name, object->getObjectId());
}

void registerTree(world::IObject* object)
{
    registerOne(object);
    for (world::IObject* child = object->getChild(); child; child = child->getSibling())
        registerTree(child);
}

} // namespace

void registerSeats(world::IObject* object)
{
    if (object)
        registerTree(object);
}

world::IPlayerControlObject* findSeat(unsigned int seatId)
{
    std::map<unsigned int, WeakPtr<world::IObject> >::iterator it = seats().find(seatId);
    if (it == seats().end())
        return 0;
    world::IObject* const object = it->second.get();
    if (!object)
    {
        seats().erase(it);
        return 0;
    }
    return static_cast<world::IPlayerControlObject*>(
        object->queryInterface(world::IID_IPlayerControlObject));
}

int createPlayer()
{
    const int id = world::playerManager->getNumberOfAutoControllers() + 0x100;
    world::autoControllerLog("createPlayer %d: new player", id);
    world::IPlayer* const player = world::playerManager->createAutoControllerPlayer(id);
    if (!player)
        return -1;
    world::autoControllerLog("createPlayer %d: setIsAIPlayer", id);
    player->setIsAIPlayer(true);                                   // IPlayer +0x64 in BF2142
    player->setIsRemote(true);                                     // +0x5C
    world::autoControllerLog("createPlayer %d: done", id);
    return player->getId();
}

bool enterSeat(world::IPlayer* player, unsigned int seatId, int team)
{
    std::map<unsigned int, WeakPtr<world::IObject> >::iterator it = seats().find(seatId);
    if (it == seats().end() || !it->second.get() || !player)
        return false;
    // The seat takes its occupant's team on entry (updateTeam), so the player carries the side
    // the autoController fights for (BF2142 Player::setTeam's autoController arm, 0x594960).
    player->setTeam(team, false);
    world::autoControllerLog("enterSeat seat %u: team %d, entering", seatId, team);
    g_entering = true;
    const bool entered = game->enterVehicle(player, it->second.get(), false);
    g_entering = false;
    world::autoControllerLog("enterSeat seat %u: %s", seatId, entered ? "entered" : "refused");
    return entered;
}

} // namespace autocontroller
} // namespace hfe
} // namespace dice
