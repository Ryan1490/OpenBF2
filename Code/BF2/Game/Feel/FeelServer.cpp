// [CHOSEN, not recovered] docs/stun.md, docs/suppression.md. The contract is in FeelEngine.h. Both images.
#include "FeelEngine.h"

#include "FeelShared.h"
#include "ShakeComponents.h"
#include "ShakeEngine.h"

#include "../Common/OpenBF2Channel.h"
#include "../Functions/FunctionEngine.h"
#include "../GameServer/ServerSettings.h"
#include "../IGameLogic.h"
#include "../Main/Game.h"
#include "../Objects/Game/Kit.h"
#include "../Objects/Game/Soldier.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/PlayerControlObjectTemplate.h"
#include "../../AI/AIDLL/AI/Main/CommonSingletonServer.h"
#include "../../AI/AIInterface/BFKnowledge/BFCollisionHandler.h"
#include "../../Core/Ids.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/ObjectPredicator.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

namespace dice {
namespace hfe {
namespace feel {

namespace {

const float kStrikes = 3.0f;                // metres: a round that strikes something this close presses, however small its own radius is
const double kSendAgain = 0.1;              // seconds between two messages to one player, as BF2CE has it

struct Pressed
{
    const world::IObject* soldier = 0;      // to know a new one: nothing is asked of it
    Level  level;
    double lastSent = -1000.0;
    bool   unsent = false;
};

struct Victim { int id, team; const world::IObject* soldier; float body[3]; };

struct Flight                               // of a round that presses
{
    const Presses* presses;
    int    shooter, team, pull;
    float  last[3];
    double seen;
    std::vector<std::pair<int, float> > given;
};

struct
{
    double time = 0.0, told = 0.0;          // seconds of the simulation
    int    tick = 0;
    bool   wholeBlur = false;
    std::map<int, Stunned> stunned;         // by player
    std::map<int, Pressed> pressed;
    std::vector<Victim>    victims;         // the players who can be pressed now
    int    victimsOf = -1;                  // the tick they stand for
    std::map<const world::IObject*, Flight> flights;
    Claims claims;
} s;

void place(const Vec3& at, float out[3]) { out[0] = at.x; out[1] = at.y; out[2] = at.z; }

bool isHost(world::IPlayer& player)         // he plays on the computer that is the server
{
#if DEDICATED
    (void) player;
    return false;
#else
    return !isDedicated() && world::playerManager->getLocalHumanPlayer() == &player;
#endif
}

// The game of a player who has the original one is not told that he cannot run: he would run on his own screen, and be drawn back at every step.
bool knowsStun(world::IPlayer& player)
{
    return player.getIsAIPlayer() || isHost(player) || (openbf2_channel::serverClientCapabilities(player.getId()) & openbf2_channel::CAP_STUN) != 0;
}

const std::vector<Victim>& victims()
{
    if (s.victimsOf == s.tick)
        return s.victims;
    s.victimsOf = s.tick;
    s.victims.clear();
    for (world::IPlayer* const player : world::playerManager->getPlayers())
    {
        if (!player || player->getIsAIPlayer() || !player->getIsAlive() || !player->getDefaultVehicle() || !exposed(*player)
            || !(isHost(*player) || (openbf2_channel::serverClientCapabilities(player->getId()) & openbf2_channel::CAP_SUPPRESSION)))
            continue;
        Victim one = { player->getId(), player->getTeam(), player->getDefaultVehicle(), {} };
        place(chest(*player), one.body);
        s.victims.push_back(one);
    }
    return s.victims;
}

// He, if he is still there. The list stands for a whole step, and a round presses after it has hurt: this one, or one before it in the same step, may have killed him, and then he has no
// soldier any more; a script that hears of it may have sent him away.
world::IPlayer* still(const Victim& victim)
{
    world::IPlayer* const player = world::playerManager->getPlayerFromId(victim.id);
    return player && player->getIsAlive() && player->getDefaultVehicle() == victim.soldier ? player : 0;
}

void tell(Pressed& one, world::IPlayer& player)
{
    openbf2_channel::SuppressionMessage message = openbf2_channel::SuppressionMessage();
    message.version = openbf2_channel::kSuppressionVersion;
    message.level = static_cast<float>(one.level.at(s.time));
    message.size = one.level.size;
    message.lockSeconds = static_cast<float>((std::max)(0.0, one.level.held - s.time));
    message.reductionPerSecond = one.level.reductionPerSecond;
    one.lastSent = s.time;
    one.unsent = false;
#if !DEDICATED
    if (isHost(player))
        return feel::pressed(message);      // he has no connection to himself
#endif
    openbf2_channel::serverSendSuppression(player.getId(), message);
}

void press(world::IPlayer& player, float amount, float most, double hold)
{
    world::IObject* const soldier = player.getDefaultVehicle();
    Pressed&              one = s.pressed[player.getId()];
    if (one.soldier != soldier)
    {
        one = Pressed();
        one.soldier = soldier;
    }
    static const Meter kUsual;
    const Meter*       meter = meterOf(static_cast<world::IObject*>(static_cast<world::Soldier*>(soldier)->getKit()));
    if (!meter)
        meter = meterOf(soldier);
    if (!meter)
        meter = &kUsual;
    one.level.size = meter->size;
    one.level.reductionPerSecond = meter->reductionPerSecond;
    one.level.add(amount, most, (std::max)(hold, static_cast<double>(meter->lockTime)), s.time);
    one.unsent = true;
    if (s.time - one.lastSent >= kSendAgain)
        tell(one, player);
}

// What this round is worth to him, less what it has given him already.
void claim(Flight& flight, const Victim& victim, float amount, float far, world::IObject* round)
{
    world::IPlayer* const player = amount > 0.0f ? still(victim) : 0;
    if (!player)
        return;
    std::vector<std::pair<int, float> >::iterator had = std::find_if(flight.given.begin(), flight.given.end(), [&](const std::pair<int, float>& one) { return one.first == victim.id; });
    if (had == flight.given.end())
        had = flight.given.insert(flight.given.end(), std::make_pair(victim.id, 0.0f));
    const float left = s.claims.claim(flight.shooter, victim.id, flight.pull, amount - had->second, amount, s.time);
    if (amount <= had->second || !(left > 0.0f))
        return;
    had->second = amount;
#if !DEDICATED
    if (isHost(*player))
        remember(round, Frightens);
#endif
    press(*player, left, flight.presses->maxLevel, 0.0);
    note("presses", round, far, left, static_cast<float>(s.pressed[victim.id].level.at(s.time)));
}

void goes(Flight& flight, const float to[3], world::IObject* round)
{
    const Presses& says = *flight.presses;
    if (says.nearMiss > 0.0f)
        for (const Victim& victim : victims())
        {
            float distance = 0.0f;
            if (victim.team != flight.team && passes(flight.last, to, victim.body, distance))
                claim(flight, victim, says.nearMiss * nearMissPart(distance, says.nearMissRadius), distance, round);
        }
    std::copy(to, to + 3, flight.last);
    flight.seen = s.time;
}

bool presses() { return gameLogic && gameLogic->isServer() && functions::on(functions::FeelSuppression); }

} // anonymous namespace

namespace { const world::IObject* s_wreck = 0; }

WreckBursts::WreckBursts(world::IObject* object) : m_before(s_wreck)
{
    s_wreck = object && object->getTemplate() && object->getTemplate()->getClassID() != world::CID_GenericProjectileTemplate ? object : 0;
}
WreckBursts::~WreckBursts() { s_wreck = m_before; }
bool burstsAsWreck(const world::IObject* source) { return source && source == s_wreck; }

bool friendlyBlasts() { return serverSettings && serverSettings->m_soldierSplashFriendlyFire > 0; }
bool wholeBlur() { return s.wholeBlur; }
void setWholeBlur(bool on) { s.wholeBlur = on; }

bool isSoldier(world::IObject* object) { return object && object->getTemplate() && object->getTemplate()->getClassID() == world::CID_SoldierTemplate; }

bool isOpen(world::IObject* seat)
{
    if (!seat || isSoldier(seat))
        return true;
    return seat->queryInterface(world::IID_IPlayerControlObject) && seat->getTemplate()
           && static_cast<const world::PlayerControlObjectTemplate*>(seat->getTemplate())->getIsOpenVehicle();
}

bool exposed(world::IPlayer& player) { return isOpen(player.getVehicle()); }

Vec3 chest(world::IPlayer& player)
{
    world::IObject* const body = player.getDefaultVehicle();
    Vec3                  at = body->getAbsolutePosition();
    at.y += player.getIsManDown() ? 0.3f : 1.0f;
    return at;
}

namespace {

class Walls : public world::ObjectFlagPredicator
{
public:
    Walls(world::IObject* own, world::IObject* burst) : world::ObjectFlagPredicator(0x100u), m_own(own), m_burst(burst) {}
    virtual bool predicate(world::IObject* object)
    {
        if (!world::ObjectFlagPredicator::predicate(object) || isSoldier(object))
            return false;
        world::IObject* const root = world::getRootParent(object);
        return root != m_own && root != m_burst;
    }

private:
    world::IObject* const m_own;
    world::IObject* const m_burst;
};

} // anonymous namespace

bool covered(const Vec3& at, world::IPlayer& player, world::IObject* source)
{
    world::IObject* const body = player.getDefaultVehicle();
    if (!body || !world::objectManager)
        return false;
    // Not from the ground itself, on which nearly all of them burst.
    const Vec3 from = { at.x, at.y + 0.6f, at.z }, to = chest(player), way = { to.x - from.x, to.y - from.y, to.z - from.z };
    if (way.x * way.x + way.y * way.y + way.z * way.z < 1.0f)
        return false;
    world::IObject* hit = 0;
    Vec3            point = { 0.0f, 0.0f, 0.0f }, normal = { 0.0f, 0.0f, 0.0f };
    int             part = 0;
    // The line begins inside of a vehicle that bursts, and that is no wall. What a round lies on is one.
    world::IObject* const burst = source && source->getTemplate() && source->getTemplate()->getClassID() != world::CID_GenericProjectileTemplate ? world::getRootParent(source) : 0;
    Walls           walls(world::getRootParent(player.getVehicle() ? player.getVehicle() : body), burst);
    return world::objectManager->intersectLine(hit, point, normal, part, from, way, &walls, true, false, true, true, 0);
}

float stunned(const Stun& stun, const Vec3& at, world::IPlayer& player, world::IObject* source, world::IPlayer* shooter, bool friendsHurt)
{
    if (!player.getIsAlive() || !player.getDefaultVehicle() || !exposed(player))
        return 0.0f;
    if (shooter && shooter != &player && shooter->getTeam() == player.getTeam() && !friendsHurt)
        return 0.0f;
    const Vec3  body = chest(player);
    const float x = body.x - at.x, y = body.y - at.y, z = body.z - at.z, far = std::sqrt(x * x + y * y + z * z);
    if (far >= stun.gone)
        return 0.0f;
    return stunShare(far, stun, covered(at, player, source));
}

void serverBlast(const Vec3& at, float radius, world::IObject* source, world::IPlayer* shooter)
{
    if (!world::playerManager)
        return;
    if (const Stun* const stun = functions::on(functions::FeelStun) && !burstsAsWreck(source) ? stunOf(source) : 0)      // as `stuns` has it
    {
        ai::IBFCollisionHandler* const bots = static_cast<ai::IBFCollisionHandler*>(ai::CommonSingletonServer::m_iBFCollisionHandler);
        for (world::IPlayer* const player : world::playerManager->getPlayers())
        {
            const float share = player && knowsStun(*player) ? stunned(*stun, at, *player, source, shooter, friendlyBlasts()) : 0.0f;
            if (!(share > 0.0f))
                continue;
            Stunned& one = s.stunned[player->getId()];
            const bool is = one.add(*stun, share);
            note(player->getIsAIPlayer() ? "server stuns a bot" : "server stuns", source, 0.0f, share, is ? one.left() : 0.0f);
            if (is && player->getIsAIPlayer() && bots)
                bots->handleStun(player->getId(), one.left());
        }
    }
    const Presses* const says = presses() ? pressesOf(source) : 0;
    if (!says || !(says->explosion > 0.0f) || !(radius > 0.0f))
        return;
    for (const Victim& victim : victims())
    {
        if (shooter && shooter->getId() != victim.id && shooter->getTeam() == victim.team)
            continue;
        const float x = victim.body[0] - at.x, y = victim.body[1] - at.y, z = victim.body[2] - at.z, far = std::sqrt(x * x + y * y + z * z);
        world::IPlayer* const player = far < radius ? still(victim) : 0;
        if (player)
        {
            press(*player, says->explosion * (1.0f - far / radius), says->maxLevel, says->explosionHold);
            note("bursts on", source, far, says->explosion * (1.0f - far / radius), static_cast<float>(s.pressed[victim.id].level.at(s.time)));
        }
    }
}

void serverLaunch(world::IObject& round, world::IPlayer* shooter)
{
    const Presses* const says = shooter && presses() ? pressesOf(&round) : 0;
    s.flights.erase(&round);                // they are used again
    if (!says || !(says->nearMiss > 0.0f || says->impact > 0.0f) || victims().empty())
        return;
    Flight& flight = s.flights[&round];
    flight.presses = says;
    flight.shooter = shooter->getId();
    flight.team = shooter->getTeam();
    flight.pull = s.tick;
    flight.seen = s.time;
    place(round.getAbsolutePosition(), flight.last);
}

void serverStep(world::IObject& round)
{
    if (s.flights.empty())
        return;
    const std::map<const world::IObject*, Flight>::iterator it = s.flights.find(&round);
    if (it == s.flights.end())
        return;
    float now[3];
    place(round.getAbsolutePosition(), now);
    goes(it->second, now, &round);
}

void serverStrikes(world::IObject& round, const Vec3& at)
{
    const std::map<const world::IObject*, Flight>::iterator it = s.flights.find(&round);
    if (it == s.flights.end())
        return;
    Flight& flight = it->second;
    float   where[3];
    place(at, where);
    goes(flight, where, &round);
    if (!(flight.presses->impact > 0.0f))
        return;
    const float radius = (std::max)(kStrikes, flight.presses->nearMissRadius);
    for (const Victim& victim : victims())
    {
        const float x = victim.body[0] - at.x, y = victim.body[1] - at.y, z = victim.body[2] - at.z, far = std::sqrt(x * x + y * y + z * z);
        if (victim.team != flight.team)
            claim(flight, victim, flight.presses->impact * nearMissPart(far, radius), far, &round);
    }
}

void serverGone(const world::IObject& round)
{
    if (!s.flights.empty())
        s.flights.erase(&round);
}

const Presses* pressesBots(world::IObject* round) { return round && functions::on(functions::FeelSuppression) ? pressesOf(round) : 0; }

void serverTick(float seconds)
{
    if (!(seconds > 0.0f) || !world::playerManager || !gameLogic || !gameLogic->isServer())
        return;
    s.time += seconds;
    ++s.tick;
    for (std::map<int, Stunned>::iterator it = s.stunned.begin(); it != s.stunned.end();)
    {
        world::IPlayer* const player = world::playerManager->getPlayerFromId(it->first);
        it->second.step(seconds);
        if (!player || !player->getIsAlive())
            it = s.stunned.erase(it);
        else
            ++it;
    }
    for (std::map<int, Pressed>::iterator it = s.pressed.begin(); it != s.pressed.end();)
    {
        Pressed&              one = it->second;
        world::IPlayer* const player = world::playerManager->getPlayerFromId(it->first);
        if (!player || !player->getIsAlive() || player->getDefaultVehicle() != one.soldier || (!one.unsent && one.level.at(s.time) <= 0.0))
        {
            it = s.pressed.erase(it);
            continue;
        }
        if (one.unsent && s.time - one.lastSent >= kSendAgain)
            tell(one, *player);
        ++it;
    }
    if (s.time - s.told < 1.0)
        return;
    s.told = s.time;
    for (std::map<const world::IObject*, Flight>::iterator it = s.flights.begin(); it != s.flights.end();)
        it = s.time - it->second.seen > 2.0 ? s.flights.erase(it) : std::next(it);
    openbf2_channel::serverCapabilitiesChanged();       // a function that the host has turned, or the damage among friends
}

void serverReset()
{
    s.stunned.clear();
    s.pressed.clear();
    s.victims.clear();
    s.victimsOf = -1;
    s.flights.clear();
    s.claims.clear();
}

bool serverRuns(int player)
{
    const std::map<int, Stunned>::const_iterator it = s.stunned.find(player);
    return it == s.stunned.end() || it->second.runs();
}

} // namespace feel
} // namespace hfe
} // namespace dice
