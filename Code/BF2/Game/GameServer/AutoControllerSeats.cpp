// [CHOSEN, not recovered] AIX build: the engine half of BF2142's autoControllers.
// Addresses are BF2142 1.51 BF2142.exe; the behaviour is recovered there and written for this
// fork, which BF2 1.50 does not have.

#include "AutoControllerSeats.h"

#include <map>
#include <string>
#include <vector>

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

// [CHOSEN, not recovered] AIX: seats created while the AI image has no manager yet; the
// registration was dropped silently before (the turret then never woke up).
struct PendingSeat
{
    std::string name;
    WeakPtr<world::IObject> object;
};
std::map<unsigned int, PendingSeat>& pending()
{
    static std::map<unsigned int, PendingSeat> table;
    return table;
}

// [CHOSEN, not recovered] AIX: seats whose autoController was thrown out by the seat's
// destruction. The wreck can stay in the world; the AI must treat it as gone.
std::map<unsigned int, bool>& deadSeats()
{
    static std::map<unsigned int, bool> table;
    return table;
}

ai::IAIAutoControllersManager* manager()
{
    return static_cast<ai::IAIAutoControllersManager*>(
        classManager->getSimpleSingleton(std::string(ai::autoControllersManagerName())));
}

// [CHOSEN, not recovered] AIX: every autoController player ever created, and whether a seat uses
// it. A level unload frees them all; the next level reuses them instead of new ids (the AI's
// per-player tables stop at 512).
struct PooledPlayer
{
    world::IPlayer* player;
    bool used;
};
std::vector<PooledPlayer>& pool()
{
    static std::vector<PooledPlayer> table;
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
    seats()[object->getObjectId()] = object->getWeakPtr();
    ai::IAIAutoControllersManager* const ai = manager();
    if (!ai)
    {
        PendingSeat& seat = pending()[object->getObjectId()];
        seat.name = name;
        seat.object = object->getWeakPtr();
        world::autoControllerLog("seat %u (%s): AI not ready, registration deferred",
                                 object->getObjectId(), name.c_str());
        return;
    }
    ai->registerAutoController(name, object->getObjectId());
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

void flushPendingSeats()
{
    if (pending().empty())
        return;
    ai::IAIAutoControllersManager* const ai = manager();
    if (!ai)
        return;
    for (std::map<unsigned int, PendingSeat>::iterator it = pending().begin();
         it != pending().end(); ++it)
    {
        if (it->second.object.get())
            ai->registerAutoController(it->second.name, it->first);
    }
    pending().clear();
}

void resetSeats()
{
    std::size_t used = 0;
    for (std::size_t i = 0; i < pool().size(); ++i)
    {
        if (pool()[i].used)
            ++used;
        pool()[i].used = false;
    }
    if (!seats().empty() || !pending().empty() || used)
        world::autoControllerLog("level unload: %u seats, %u pending, %u players freed",
                                 static_cast<unsigned>(seats().size()),
                                 static_cast<unsigned>(pending().size()),
                                 static_cast<unsigned>(used));
    seats().clear();
    pending().clear();
    deadSeats().clear();
}

void releaseSeat(world::IPlayer* player)
{
    world::IObject* const seat = player->getVehicle();
    player->setIsAlive(false);
    if (!seat)
        return;
    const unsigned int seatId = seat->getObjectId();
    deadSeats()[seatId] = true;
    world::autoControllerLog("seat %u destroyed: player %d leaves it", seatId, player->getId());
    game->exitVehicle(player, false, false);
    if (player->getVehicle())
        player->setVehicle(0, -1);   // no body to come out in: the exit leaves the seat set
    world::autoControllerLog("seat %u destroyed: player %d out", seatId, player->getId());
}

void spawnerTeamChanged(world::IObject* spawned, int team)
{
    if (!spawned)
        return;
    // Only objects that carry an autoController seat.
    bool carries = false;
    for (std::map<unsigned int, WeakPtr<world::IObject> >::iterator it = seats().begin();
         it != seats().end(); ++it)
    {
        world::IObject* const object = it->second.get();
        if (object && !deadSeats().count(it->first) && world::getRootParent(object) == spawned)
            carries = true;
    }
    if (!carries)
        return;
    world::IPlayerControlObject* const root = static_cast<world::IPlayerControlObject*>(
        spawned->queryInterface(world::IID_IPlayerControlObject));
    if (!root)
        return;
    // BF2142 0x5AE490: a human occupant leaves (game +0xAC, 1, 1), then the object takes the team.
    // BF2142 keeps one team per vehicle (its getTeam, 0x5C9500); this engine keeps one per seat
    // and aborts in PlayerControlObject::updateTeam when two occupants of one vehicle differ, so
    // [CHOSEN] every seat of the vehicle is handled: humans out, autoController occupants and
    // every seat (and its default team) to the new team.
    std::map<int, world::IPlayerControlObject*>* const pcos = root->getPcos();
    std::vector<world::IPlayer*> humans;
    for (std::map<int, world::IPlayerControlObject*>::iterator it = pcos->begin(); it != pcos->end(); ++it)
        if (world::IPlayer* const occupant = it->second->getOccupingPlayer())
        {
            if (static_cast<Player*>(occupant)->isAutoController())
                occupant->setTeam(team, false);
            else
                humans.push_back(occupant);
        }
    for (unsigned int i = 0; i < humans.size(); ++i)
        game->exitVehicle(humans[i], true, true);
    for (std::map<int, world::IPlayerControlObject*>::iterator it = pcos->begin(); it != pcos->end(); ++it)
    {
        it->second->setDefaultTeam(team);
        if (it->second->getTeam() != team)
            it->second->setTeam(team);
    }
    world::autoControllerLog("object %s: spawner team changed to %d (%u seats, %u humans out)",
        spawned->getTemplate()->getName().c_str(), team, static_cast<unsigned int>(pcos->size()),
        static_cast<unsigned int>(humans.size()));
}

world::IPlayerControlObject* findSeat(unsigned int seatId)
{
    if (deadSeats().count(seatId))
        return 0;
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
    for (std::size_t i = 0; i < pool().size(); ++i)
    {
        if (!pool()[i].used)
        {
            pool()[i].used = true;
            world::IPlayer* const player = pool()[i].player;
            player->setTeam(0, false);
            world::autoControllerLog("createPlayer %d: reused", player->getId());
            return player->getId();
        }
    }
    const int id = world::playerManager->getNumberOfAutoControllers() + 0x100;
    world::autoControllerLog("createPlayer %d: new player", id);
    world::IPlayer* const player = world::playerManager->createAutoControllerPlayer(id);
    if (!player)
        return -1;
    world::autoControllerLog("createPlayer %d: setIsAIPlayer", id);
    player->setIsAIPlayer(true);                                   // IPlayer +0x64 in BF2142
    player->setIsRemote(true);                                     // +0x5C
    // BF2142's Player ctor gives an autoController player no free camera (0x59C6E1: the
    // flag +0x3D1 set skips 0x5956D0, which builds "MultiPlayerFreeCamera"). Here the free-camera
    // mode is on by default and Player::handleInput then sends every input to that (missing)
    // camera, never to the seat: the mode is switched off, as the spawn does before entering
    // the body (ServerGameLogic, setFreeCameraEnabled(false) then enterVehicle).
    player->setFreeCameraEnabled(false);
    PooledPlayer entry = {player, true};
    pool().push_back(entry);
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
