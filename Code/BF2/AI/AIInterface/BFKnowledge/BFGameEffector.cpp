// [INFERRED] Source placement.

#include "BFGameEffector.h"
#include "../../../Game/Objects/Projectiles/SmokeClouds.h"   // [CHOSEN] Smoke hides from bots
#include "../../../Game/Objects/Game/HangingRopes.h"         // [CHOSEN] docs/bot-soldiers.md

#include "../../AIDLL/AI/Main/CommonSingletonServer.h"
#include "../../AIDLL/AI/Main/AISettingsInterfaces.h"   // IAISettings::getBotName
#include "../../../Core/ClassManager.h"
#include "../../../Core/Ids.h"                          // IID_IGameServer
#include "../../../Game/IGame.h"                        // the `game` global
#include "../../../Game/IGameServer.h"                  // createPlayer, slot +0x20
#include "../../../Scene/Object/PlayerManager.h"        // the `playerManager` global
#include "../../../Game/IGameLogic.h"                   // the `gameLogic` global
#include "../../../Game/GameLogic/ServerGameLogic.h"    // forceSpawnBot
#include "../../../Core/SettingsRepostitory.h"          // the `settings` global
#include "../../../Physics/MaterialManager.h"
#include "AIPlayer.h"
#include "AITemplate.h"                                   // [CHOSEN] hasRole
#include "../../../Game/GameLogic/SpawnSystem/SpawnGroup.h"    // [CHOSEN] squadOfSpawnGroup
#include "../../../Game/GameLogic/SpawnSystem/SpawnManager.h"
#include "../../../Game/Objects/Game/Soldier.h"            // [CHOSEN] bodyPoint
#include "AIPlayerFactory.h"                              // [CHOSEN] AIX autoControllers
#include "../../../Game/MatchRulesEngine.h"                 // [CHOSEN, not recovered] docs/match-rules.md
#include "../../../Game/GameServer/AutoControllerSeats.h" // [CHOSEN] AIX autoControllers
#include "../../../Game/GameServer/BotFireLog.h"          // [CHOSEN] bot fire log
#include "../../../Game/Objects/Game/AutoController.h"    // findAutoControllerTemplate
#include "../../../Game/GameLogic/Player.h"               // Player::isAutoController
#include "../../../Game/Objects/IObject.h"                // getRootParent
#include "../../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "IAIObject.h"
#include "../../../Game/Objects/GameLogicComp/IArmorGLComp.h"   // [CHOSEN] AIX flipOutAtHealth
#include "../../../Game/Objects/GameLogicComp/ArmorGLComp.h"    // [CHOSEN, not recovered] armor.aiTarget, as the four below
#include "../../../Game/Objects/GameLogicComp/ArmorProjectile.h"
#include "../../../Game/Objects/ObjectLayoutAccess.h"
#include "../../../Game/Objects/Projectiles/GenericProjectile.h"
#include "../../../Physics/IPhysicsNode.h"
#include "BFTimer.h"
#include <cmath>
#include "../../../IO/Console/Console.h"                   // [CHOSEN] ai\Brain files
#include "../../../IO/File/FileManager.h"
#include "../../../Game/Vision/VisionEngine.h"              // [CHOSEN, not recovered] docs/visions.md
#include "../../../Game/Weather/WeatherEngine.h"            // [CHOSEN, not recovered] docs/weather.md
#include "../../../Game/Objects/GameLogicComp/AbilityRadar.h"   // [CHOSEN, not recovered] docs/ability-radar.md
#include <map>
#include "../../../Game/Objects/Weapons/DeviationComponents/DeviationComp.h"

namespace dice {
namespace hfe {
extern IBase* spawnManager;                                 // Core/Globals.cpp

extern ClassManager* classManager;
namespace world { extern IBase* materialManager; }

namespace ai {

// First wins in, exact match out.
// ELF 0x840E1E0 / 0x840E260.
IAIGameEffector::IAIGameEffector()
{
    if (!CommonSingletonServer::m_iaiGameEffector)
        classManager->registerSimpleSingleton(std::string("IAIGameEffector"), this);
}

// ELF 0x840E2E0 / 0x840E360 / 0x840E3E0.
// BF2.exe 0x00826B00; dedicated PE 0x00753840; ELF 0x840E2E0.
IAIGameEffector::~IAIGameEffector()
{
    if (CommonSingletonServer::m_iaiGameEffector == this)
        classManager->unregisterSimpleSingleton(std::string("IAIGameEffector"));
}

// ELF 0x8400300 / 0x8400340.
BFGameEffector::BFGameEffector()
{
}

// ELF 0x8400380 / 0x84003E0 / 0x8400440.
// BF2.exe 0x0081FBF0; dedicated PE 0x0074AEA0: vector member then interface base destruction.
BFGameEffector::~BFGameEffector()
{
}

// bf2 0x84004B0: IGame +0xA4 enterVehicle(player, the vehicle's engine object, false); the
// vehicle's object (IObjectComponent +0x20) is read before the player.
// ELF 0x84004B0.
int BFGameEffector::enterVehicle(IAIPlayer* player, IAIObject* vehicle)
{
    world::IObject* const object = vehicle->getObject();
    return game->enterVehicle(player->getPlayer(), object, false);
}

// bf2 0x8400500: IGame +0xA8 exitVehicle(player, true, true).
// ELF 0x8400500.
int BFGameEffector::exitVehicle(IAIPlayer* player)
{
    return game->exitVehicle(player->getPlayer(), true, true);
}

// Includes the overload arguments in the terminatePlayer frontier diagnostic.
// bf2 0x8400720: the player manager's player (+0x20) goes to IGameServer +0x28 destroyPlayer
// (the server is queried from `game`, which is not tested before the query's own null arm).
// [CHOSEN, not recovered] destroyPlayer is void; the ELF answers its leftover AL. 0 here.
int BFGameEffector::terminatePlayer(int playerId)
{
    world::IPlayer* const player = world::playerManager->getPlayerFromId(playerId);
    IGameServer* const server =
        game ? static_cast<IGameServer*>(game->queryInterface(IID_IGameServer)) : 0;
    server->destroyPlayer(player);
    return 0;
}

// bf2 0x8400780: the same for the wrapper's player.
// ELF 0x8400780.
int BFGameEffector::terminatePlayer(IAIPlayer* player)
{
    world::IPlayer* const target = player->getPlayer();
    IGameServer* const server =
        game ? static_cast<IGameServer*>(game->queryInterface(IID_IGameServer)) : 0;
    server->destroyPlayer(target);
    return 0;
}

// Creates an AI player through the game server and returns its player ID.
// ELF 0x8400540.
int BFGameEffector::addBot(int& a, int& b, std::string& name)
{
    if (name.empty())
    {
        const IAISettings* const settings =
            static_cast<const IAISettings*>(CommonSingletonServer::m_iaiSettings);

        name.assign(settings->getBotName());
    }

    // equal weights - the engine balances, not the AI.
    float one = 1.0f, two = 1.0f;
    matchrules::weightSides(one, two);          // [CHOSEN, not recovered] docs/match-rules.md
    b = world::playerManager->getTeamToAddPlayer(one, two);

    IGameServer* const server =
        game ? static_cast<IGameServer*>(game->queryInterface(IID_IGameServer)) : 0;

    if (server)
    {
        // asked A second time. See the block above; the binary does not reuse `server`.
        IGameServer* const target =
            game ? static_cast<IGameServer*>(game->queryInterface(IID_IGameServer)) : 0;

        a = target->createPlayer(name, true);
        return a;
    }

    a = -1;
    return 0;
}

// bf2 0x8400620: IGameLogic +0x70 reSpawnPlayer.
// ELF 0x8400620.
int BFGameEffector::respawnBot(IAIPlayer* player)
{
    return gameLogic->reSpawnPlayer(player->getPlayer());
}

// bf2 0x8400650: only on a server (setting "GSIsServer", default false), the server game logic
// spawns the player at (position, rotation).
// ELF 0x8400650.
void BFGameEffector::forceSpawnBot(IAIPlayer* player, const Vec3& position, const Vec3& rotation)
{
    if (!settings->boolGet(std::string("GSIsServer"), false))
        return;
    std::pair<Vec3, Vec3> at(position, rotation);
    static_cast<ServerGameLogic*>(gameLogic)->spawnPlayer(player->getPlayer(), &at);
}

// bf2 0x84007D0: IGameLogic +0xE4 giveDamage on the target's engine object with no victim
// list, weapon or projectile objects, a zero position and an up (0, 1, 0) direction, -1 and the
// flags false, true, false. The int is the damage type slot.
// ELF 0x84007D0.
int BFGameEffector::giveDamage(IAIObject* target, world::IPlayer* from, int type, float amount)
{
    world::IObject* const object = target->getObject();
    Vec3 position;
    position.x = 0.0f;
    position.y = 0.0f;
    position.z = 0.0f;
    Vec3 direction;
    direction.x = 0.0f;
    direction.y = 1.0f;
    direction.z = 0.0f;
    return gameLogic->giveDamage(object, amount, from, 0, 0, type, 0, 0, position, direction, -1,
                                 false, true, false);
}

// ELF 0x8400880. The final engine effect call has no return value.
void BFGameEffector::playEffect(const Vec3& position, int a, int b)
{
    queueSoundEffect(position, a, b);
    const Vec3 up = { 0.0f, 1.0f, 0.0f };
    const world::IObjectTemplate* const effect = static_cast<const world::IObjectTemplate*>(
        static_cast<world::MaterialManager*>(world::materialManager)
            ->getEffectTemplate(static_cast<unsigned int>(a), static_cast<unsigned int>(b), 0));
    const Vec3 point = position;
    gameLogic->playEffect(point, effect, up);
}

// BF2.exe 0x81FC40. Both dedicated images ship an empty body (PE 0x74AC90,
// ELF 0x8400920). The budget is tested after dispatch; the unvisited suffix is discarded.
// [FRONTIER] Frame scheduling is unverified in the game images and AIDLL.dll.
// Recover the caller before wiring this consumer into the AI tick.
void BFGameEffector::playSoundEffects(double budget)
{
#if !DEDICATED
    IBFTimer* const timer = static_cast<IBFTimer*>(CommonSingletonServer::m_iBFTimer);
    // [CHOSEN, not recovered] Consume the shared return carrier in the client's
    // existing clock arithmetic type; widening the ABI must not widen the addition.
#if defined(BF2X87_NATIVE_EXTENDED)
    using ClockValue = bf2x87::Real;
#else
    using ClockValue = double;
#endif
    // BFTimer's PE table 0x947D18 +0x0C is 0x81FE20 -> 0x81FD80, getUpdateTime.
    const double deadline = static_cast<ClockValue>(timer->getUpdateTime()) + budget;
    for (std::vector<SoundEffect>::const_iterator it = m_soundEffects.begin();
         it != m_soundEffects.end(); ++it)
    {
        const Vec3 up = { 0.0f, 1.0f, 0.0f };
        const world::IObjectTemplate* const effect = static_cast<const world::IObjectTemplate*>(
            static_cast<world::MaterialManager*>(world::materialManager)
                ->getEffectTemplate(static_cast<unsigned int>(it->materialA),
                                    static_cast<unsigned int>(it->materialB), 0));
        const Vec3 point = it->position;
        gameLogic->playEffect(point, effect, up);
        if (static_cast<ClockValue>(timer->getUpdateTime()) > deadline)
            break;
    }
    m_soundEffects.clear();
#endif
}

// BF2.exe 0x81FCF6..0x81FD25 appends before the immediate effect dispatch.
// The dedicated ELF 0x8400930 and PE 0x74ACA0 ship empty bodies.
void BFGameEffector::queueSoundEffect(const Vec3& /*position*/, int /*materialA*/, int /*materialB*/)
{
    // [FRONTIER] [CHOSEN, not recovered] Withhold the client append of a copied
    // position and two material IDs until playSoundEffects' frame caller is recovered;
    // storing records without its drain would grow the queue for the entire session.
    // playEffect still dispatches its immediate effect.
    // [RETIRE-WHEN: ai-material-effect-drain-caller] Recover and wire the caller,
    // validate its frame lifecycle, then restore the PE 0x81FCF6..0x81FD25 append:
    // m_soundEffects.push_back(SoundEffect{position, materialA, materialB});
}

// bf2 0x8400940: this effector's own giveDamage (+0x24) of 1e8f on the player's soldier, from
// the player, typed with its side; side, player and soldier are read in that order.
// ELF 0x8400940.
int BFGameEffector::suicide(IAIPlayer* player)
{
    const int side = player->getSide();
    world::IPlayer* const from = player->getPlayer();
    IAIObject* const soldier = player->getSoldier();
    return giveDamage(soldier, from, side, 1e8f);
}

// [CHOSEN, not recovered] AIX build: BF2142 IAIGameEffector +0x20 (0x89E8D0) asks the game server
// (+0xD8, 0x4A6040) for the player. BF2142's AI then finds the player's wrapper by id; this tree
// creates wrappers from the player-created event, which the autoController path does not raise,
// so the wrapper is made here.
int BFGameEffector::createAutoControllerPlayer()
{
    if (!game || !gameLogic || !gameLogic->isServer())
        return -1;
    const int id = autocontroller::createPlayer();
    if (id < 0)
        return -1;
    world::IPlayer* const player = world::playerManager->getAutoControllerFromId(id);
    IAIPlayerFactory* const factory =
        static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory);
    if (!player || !factory)
        return -1;
    factory->create(player);
    return id;
}

bool BFGameEffector::enterAutoControllerSeat(IAIPlayer* player, unsigned int seatId, int team)
{
    if (!player || !player->getPlayer() || !autocontroller::enterSeat(player->getPlayer(), seatId, team))
        return false;
    // BF2142's activation marks the player alive (IAIPlayer +0x38, 0x1004DA09); an autoController
    // never spawns, so it is made alive once seated.
    player->getPlayer()->setIsAlive(true);
    return true;
}

void BFGameEffector::setBotFireTarget(IAIPlayer* player, world::IObject* target)
{
    if (player && player->getPlayer())
        firelog::setTarget(player->getPlayer(), target);
}

int BFGameEffector::setAutoControllerSiren(IAIPlayer* player, const std::string& sirenTemplate, bool on)
{
    if (!player || !player->getPlayer())
        return -1;
    return autocontroller::switchSiren(player->getPlayer(), sirenTemplate, on);
}

bool BFGameEffector::getAutoControllerSeat(unsigned int seatId, int& team, bool& occupied,
                                           bool& crewPresent, float& health)
{
    world::IPlayerControlObject* const seat = autocontroller::findSeat(seatId);
    if (!seat)
        return false;
    world::IPlayer* const occupant = seat->getOccupingPlayer();
    occupied = occupant && !static_cast<Player*>(occupant)->isAutoController();
    team = seat->getTeam();
    crewPresent = false;
    world::IObject* const self = static_cast<world::IObject*>(
        seat->queryInterface(world::IID_IObject));
    world::IObject* const root = self ? world::getRootParent(self) : 0;
    world::IPlayerControlObject* const rootPco = root ? static_cast<world::IPlayerControlObject*>(
        root->queryInterface(world::IID_IPlayerControlObject)) : 0;
    if (rootPco && rootPco->getPcos())
    {
        std::map<int, world::IPlayerControlObject*>& pcos = *rootPco->getPcos();
        for (std::map<int, world::IPlayerControlObject*>::iterator it = pcos.begin();
             it != pcos.end(); ++it)
        {
            world::IPlayer* const p = it->second ? it->second->getOccupingPlayer() : 0;
            if (it->second != seat && p && !static_cast<Player*>(p)->isAutoController())
            {
                crewPresent = true;
                if (team <= 0)
                    team = p->getTeam();
                break;
            }
        }
    }
    // flipOutAtHealth: BF2142 0x10097D60 reads the controlled object's armour, hit points over
    // maxHitPoints (its sentry gun is a root object with its own armour). [CHOSEN] a BF2 seat is
    // often a child without armour (the WASP turret on the ship): the nearest armour from the seat
    // up to the root counts.
    health = 1.0f;
    for (world::IObject* o = self; o; o = o->getParent())
    {
        world::IArmorGLComp* const armor =
            static_cast<world::IArmorGLComp*>(o->getArmorComponent());
        if (armor && armor->getMaxHitPoints() > 0.0f)
        {
            health = armor->getHitPoints() / armor->getMaxHitPoints();
            break;
        }
    }
    return true;
}

const world::AutoControllerTemplate* BFGameEffector::getAutoControllerTemplate(const std::string& name)
{
    return world::findAutoControllerTemplate(name);
}

void BFGameEffector::autoControllerLog(const std::string& line)
{
    world::autoControllerLog("%s", line.c_str());
}

void BFGameEffector::setBotsAimByLevel(int side, bool on)
{
    world::setBotsAimByLevel(side, on);
}

int BFGameEffector::runBrainFiles()
{
    static const char* const names[] = {"Difficulte", "Personnalites", "Postures", "Armes", "Escouade", "Vehicules",
                                        "Commandant", "Kits"};
    std::vector<std::string> files;
    for (std::size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
        files.push_back(std::string("AI/Brain/") + names[i] + ".ai");
    // A map may have its own, read last.
    files.push_back(settings->stringGet(std::string("GLGameLevelPath"), std::string()) + "/AI/Brain.ai");
    int count = 0;
    for (std::size_t i = 0; i < files.size(); ++i)
    {
        if (!io::fileManager->fileExists(files[i]))
            continue;
        const std::string none;
        std::string out;
        io::mainConsole->run(files[i], none, none, none, none, none, none, none, none, out);
        ++count;
    }
    return count;
}

bool BFGameEffector::smokeHides(const Vec3& from, const Vec3& to)
{
    return world::smoke::hides(from, to);
}

bool BFGameEffector::seesThroughSmoke(IAIPlayer* player, const Vec3& from, const Vec3& to)
{
    const float x = to.x - from.x, y = to.y - from.y, z = to.z - from.z;
    return player && player->getPlayer() && vision::throughSmoke(*player->getPlayer(), std::sqrt(x * x + y * y + z * z))
        && !world::smoke::blocks(from, to, world::smoke::Settings::Thermal);        // docs/smoke-volume.md
}

bool BFGameEffector::gasAt(const Vec3& at, world::IPlayer* player, Vec3& middle, float& radius)
{
    return world::smoke::gasAt(at, middle, radius) && !(player && static_cast<Player*>(player)->isSafeFromGas());
}

float BFGameEffector::noiseCover(const Vec3& at) { return weather::noiseAt(at); }

namespace {

struct Told { std::vector<IAIGameEffector::Echo> echoes; double until; };
std::map<const world::IPlayer*, Told> s_told;                       // what the last step of the radars told each bot

void readEchoes(world::IPlayer* recipient, const world::radar::Reading* readings, unsigned count)
{
    if (!count)
    {
        s_told.erase(recipient);
        return;
    }
    Told& told = s_told[recipient];
    told.echoes.clear();
    told.until = static_cast<IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime() + 1.0;
    for (unsigned i = 0; i < count; ++i)
    {
        const IAIGameEffector::Echo echo = { readings[i].key, { readings[i].position.x, readings[i].position.y, readings[i].position.z } };
        told.echoes.push_back(echo);
    }
}

} // namespace

void BFGameEffector::echoesFor(IAIPlayer* player, std::vector<Echo>& out)
{
    out.clear();
    world::radar::setBotReader(readEchoes);                         // the end of a level takes it out
    const std::map<const world::IPlayer*, Told>::const_iterator it = s_told.find(player ? player->getPlayer() : 0);
    if (it != s_told.end() && static_cast<IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime() < it->second.until)
        out = it->second.echoes;
}

void BFGameEffector::hangingRopes(std::vector<world::HangingRope>& out) { world::hangingRopes(out); }
void BFGameEffector::thingsNear(int playerId, float metres, std::vector<ThingToShoot>& out)
{
    out.clear();
    world::IPlayer* const player = world::playerManager->getPlayerFromId(playerId);
    const world::IObject* const man = player ? player->getVehicle() : 0;
    if (!man)
        return;
    const Vec3 from = man->getAbsolutePosition();
    for (int laid = 0; laid < 2; ++laid)
    {
        const std::set<world::IObject*>& all = laid ? world::projectile_armor::targets() : world::projectile_armor::marked();
        for (std::set<world::IObject*>::const_iterator it = all.begin(); it != all.end(); ++it)
        {
            world::IObject* const one = *it;
            world::IArmorGLComp* const armor = one ? static_cast<world::IArmorGLComp*>(world::object_detail::LayoutAccess::armorComponent(one)) : 0;
            if (!armor || one->getObjectInDestroyList() || !(armor->getMaxHitPoints() > 0.0f) || !(armor->getHitPoints() > 0.0f))
                continue;
            const Vec3& at = one->getAbsolutePosition();
            const float x = at.x - from.x, y = at.y - from.y, z = at.z - from.z;
            if (x * x + y * y + z * z > metres * metres
                || !world::projectile_armor::wantedByBots(
                    world::projectile_armor::registry().policy(static_cast<world::ArmorGLComp*>(armor)->getTemplateForSpawner()),
                    laid && world::radar::beaconCandidate(player, one, metres)))
                continue;
            int team = 0;
            if (laid)
            {
                world::IPhysicsNode* const node = static_cast<world::IPhysicsNode*>(world::object_detail::LayoutAccess::physicsNode(one));
                const Vec3 speed = node ? node->getPositionalSpeed() : Vec3{0.0f, 0.0f, 0.0f};
                if (node && world::projectile_armor::inFlight(one->getParent() != 0, node->getEnabled() && !node->getIsSleeping(),
                                                              std::sqrt(speed.x * speed.x + speed.y * speed.y + speed.z * speed.z)))
                    continue;               // not before it lies there
                team = static_cast<world::GenericProjectile*>(static_cast<world::IProjectileObject*>(one->queryInterface(world::IID_IProjectileObject)))->getTeam();
            }
            else if (world::IPlayerControlObject* const seat = static_cast<world::IPlayerControlObject*>(one->queryInterface(world::IID_IPlayerControlObject)))
                team = seat->getTeam();
            if (team == player->getTeam())
                continue;
            ThingToShoot thing;
            thing.id = one->getObjectId();
            thing.at = at;
            thing.radius = one->getPhysicBoundingRadius();
            thing.health = armor->getHitPoints();
            thing.name = one->getTemplate() ? one->getTemplate()->getName() : std::string();
            out.push_back(thing);
        }
    }
}

int BFGameEffector::squadOfSpawnGroup(int group)
{
    ISpawnGroup* const one = group > 0 ? static_cast<SpawnManager*>(spawnManager)->getSpawnGroup(group) : 0;
    return one ? one->getSquad() : 0;
}

// The curve of BFGame::getRecomendedViewDistance, which stops at 0.8.
float BFGameEffector::furthestSight()
{
    const Vec4& fog = gameLogic->getFogStartEndAndBase();
    float t = 0.0f;
    while (t < 1.0f && (fog.w > fog.z * t ? fog.z * t : t * t * t + fog.w) < 0.95f)
        t += 0.01f;
    return fog.y > 1.0f ? std::min(1.0f, t) * fog.y : 1.0e6f;
}

bool BFGameEffector::bodyPoint(IAIObject* soldier, bool head, Vec3& at)
{
    world::IObject* const object = soldier && soldier->isOfType(ITSoldier) ? soldier->getObject() : 0;
    if (!object || !const_cast<world::IObjectTemplate*>(object->getTemplate())->queryImplementation(world::CID_SoldierTemplate))
        return false;
    at = static_cast<world::Soldier*>(object)->getSkeletonRayTestPoint(head ? world::Soldier::SkeletonRayTestPointHead : world::Soldier::SkeletonRayTestPointTorso);
    return true;
}

bool BFGameEffector::hasRole(InformationType role) { return role >= ITFirstRole && ((AITemplate::s_roles >> (role - ITFirstRole)) & 1) != 0; }
bool BFGameEffector::ropeThrowOf(const std::string& weapon, world::RopeThrow& how) { return world::ropeThrowOf(weapon, how); }

} // namespace ai
} // namespace hfe
} // namespace dice
