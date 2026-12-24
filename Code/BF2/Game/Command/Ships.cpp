// [CHOSEN, not recovered] docs/command-assets.md. See Ships.h.

#include "Ships.h"

#include "AssetEngine.h"
#include "CommandDesk.h"
#include "CommandServer.h"
#include "Flights.h"
#include "Orbit.h"
#include "../GameLogic/GameLogic.h"
#include "../IGame.h"
#include "../IGameLogic.h"
#include "../Objects/ControlPointTemplate.h"
#include "../Objects/Game/UAVVehicle.h"
#include "../Objects/GameLogicComp/IArmorGLComp.h"
#include "../Objects/IControlPoint.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/ObjectLayoutAccess.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../Physics/HeightmapCluster.h"
#include "../../Physics/IPhysicsNode.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <list>
#include <string>

namespace dice {
namespace hfe {

namespace world { extern IBase* heightmapCluster; }

namespace command {

namespace {

const double kAimed = 15.0;                         // seconds that it goes on shooting where somebody has pointed
const float kAside = 25.0f;                         // metres from the middle of the craft that a shell begins: not in it
const float kOwn = 25.0f;                           // metres from one of its own side: nearer it does not shoot by itself
const double kBetween = 0.12;                       // seconds from one shell of a burst to the next

struct Barrel
{
    const world::IObjectTemplate* made = 0;
    int    shells = 1, left = 0;                    // left: of the burst that goes on
    float  every = 6.0f, speed = 300.0f;
    double next = 0.0;
};
enum Gunner { NoGunner, Commander, Itself };

struct Ship
{
    int    id = 0, team = 0, asset = 0, player = -1, gunner = Commander, fired = 0;
    std::string needs;
    orbit::Orbit on;
    float  ground = 0.0f, spread = 0.0f, health = 0.0f;         // health: of its own, 0: as the craft of the mod has it
    double since = 0.0, until = 0.0, looked = -1.0e9;
    Vec3   aim = { 0.0f, 0.0f, 0.0f };
    double aimed = -1.0e9;                          // until then it shoots there
    std::vector<Barrel> guns;
    WeakPtr<world::IObject> body;
    bool   hasBody = false;
};

std::vector<Ship> s_ships;
int s_number = 0;

bool isTeam(int team) { return team == 1 || team == 2; }
double now() { return g_system ? g_system->getExactTime() : 0.0; }
bool serverSide() { return gameLogic && gameLogic->isServer(); }
bool tells()
{
    static const bool s_tells = std::getenv("OPENBF2_MENU_TRACE") != 0;
    return s_tells;
}

float landAt(float x, float z)
{
    world::IHeightmapCluster* const land = static_cast<world::IHeightmapCluster*>(world::heightmapCluster);
    return land ? (std::max)(static_cast<float>(land->getHeightInWorldCoords(x, z)), static_cast<float>(land->getWaterLevelInWorldCoords(x, z))) : 0.0f;
}

world::IPhysicsNode* nodeOf(world::IObject* object)
{
    return object ? static_cast<world::IPhysicsNode*>(world::object_detail::LayoutAccess::physicsNode(object)) : 0;
}

world::IObject* bodyOf(world::IPlayer& player)
{
    world::IObject* const body = player.getIsAlive() ? player.getVehicle() : 0;
    return body ? world::getRootParent(body) : 0;
}

Vec3 placeOf(const Ship& one, double time, float* way = 0)
{
    const orbit::Place now_ = orbit::placeAt(one.on, static_cast<float>(time - one.since));
    if (way)
        *way = now_.way;
    return Vec3{ now_.x, one.ground + one.on.high, now_.z };
}

// It comes from where its side has its base.
float beginsAt(int team, const Vec3& at)
{
    const std::map<unsigned int, world::IObject*>* const all = gameLogic->getControlPointMap();
    Vec3 home = at;
    float farthest = 0.0f;
    for (std::map<unsigned int, world::IObject*>::const_iterator it = all ? all->begin() : std::map<unsigned int, world::IObject*>::const_iterator(); all && it != all->end(); ++it)
    {
        world::IControlPoint* const flag = it->second ? static_cast<world::IControlPoint*>(it->second->queryInterface(world::IID_IControlPoint)) : 0;
        if (!flag || flag->getTeam() != team)
            continue;
        const Vec3 there = it->second->getAbsolutePosition();
        const float metres = std::hypot(there.x - at.x, there.z - at.z)
                             + (static_cast<const world::ControlPointTemplate*>(it->second->getTemplate())->getUnableToChangeTeam() ? 100000.0f : 0.0f);
        if (metres > farthest)
        {
            farthest = metres;
            home = there;
        }
    }
    return orbit::beginsFrom(at.x, at.z, home.x, home.z);
}

// Along its circle: as fast as it flies, and back to where it should be if something has moved it.
void lead(Ship& one, double time)
{
    world::IObject* const body = one.body.get();
    world::IPhysicsNode* const node = nodeOf(body);
    if (!node)
        return;
    float way = 0.0f;
    const Vec3 wanted = placeOf(one, time, &way), at = body->getAbsolutePosition();
    const float turn = way * 0.017453293f;
    const Mat4& stands = body->getAbsoluteTransformation();
    const float looks = std::atan2(stands.m[8], stands.m[10]) * 57.295776f;
    const Vec3 speed = { std::sin(turn) * one.on.speed + (wanted.x - at.x) * 0.8f, (std::max)(-15.0f, (std::min)(15.0f, (wanted.y - at.y) * 0.5f)),
                         std::cos(turn) * one.on.speed + (wanted.z - at.z) * 0.8f };
    // To the left is more: UAVVehicleManager leads the drone of the game that way round.
    const Vec3 turns = { 0.0f, one.on.speed / one.on.wide - orbit::turnTo(looks, way) * 0.017453293f, 0.0f };
    node->setIsAwake();
    node->setPositionalSpeed(speed);
    node->setRotationalSpeed(turns);
}

bool isDown(const Ship& one)
{
    if (!one.hasBody)
        return false;
    world::IObject* const body = one.body.get();
    world::IArmorGLComp* const armour = body ? static_cast<world::IArmorGLComp*>(body->getArmorComponent()) : 0;
    if (!body || (armour && armour->isDestroyed()))
        return true;
    return armour && armour->getMaxHitPoints() > 0.0f && !(armour->getHitPoints() > 0.0f);
}

bool isNear(int team, const Vec3& at, float metres)
{
    const std::list<world::IPlayer*>& all = world::playerManager->getPlayers(team);
    for (std::list<world::IPlayer*>::const_iterator it = all.begin(); it != all.end(); ++it)
        if (world::IObject* const body = bodyOf(**it))
        {
            const Vec3 there = body->getAbsolutePosition();
            if (std::hypot(there.x - at.x, there.z - at.z) < metres)
                return true;
        }
    return false;
}

// What it sees from up there of the other side, the nearest to where it has just been shooting. It knows no more than its crew could.
void lookAbout(Ship& one, const Vec3& from, double time)
{
    if (time - one.looked < 1.0)
        return;
    one.looked = time;
    const std::list<world::IPlayer*>& enemies = world::playerManager->getPlayers(3 - one.team);
    const float most = one.on.wide * orbit::kReach;
    float best = 1.0e9f;
    for (std::list<world::IPlayer*>::const_iterator it = enemies.begin(); it != enemies.end(); ++it)
    {
        world::IObject* const body = (*it)->getIsManDown() ? 0 : bodyOf(**it);
        if (!body)
            continue;
        const Vec3 at = body->getAbsolutePosition(), over = { at.x, at.y + 1.5f, at.z };
        const float away = std::hypot(at.x - one.aim.x, at.z - one.aim.z);
        if (away >= best || std::hypot(at.x - one.on.x, at.z - one.on.z) > most || hiddenFrom(one.team, at) || isNear(one.team, at, kOwn))
            continue;
        world::IObject* hit = 0;
        if (checkIfRayHitAnyObjectOrGround(from, over, body, hit, true, false, true, 0) && hit && world::getRootParent(hit) != body)
            continue;
        best = away;
        // Where he will be when it comes down, if he goes on like that; nobody drives straight on for longer than three seconds.
        const world::IPhysicsNode* const node = nodeOf(body);
        const Vec3 goes = node ? const_cast<world::IPhysicsNode*>(node)->getPositionalSpeed() : Vec3{ 0.0f, 0.0f, 0.0f };
        const float metres = std::sqrt((at.x - from.x) * (at.x - from.x) + (at.y - from.y) * (at.y - from.y) + (at.z - from.z) * (at.z - from.z));
        const float flies = one.guns.empty() ? 0.0f : (std::min)(3.0f, metres / one.guns[0].speed);
        one.aim = Vec3{ at.x + goes.x * flies, at.y, at.z + goes.z * flies };
        one.aimed = time + 2.5;
    }
}

void shoot(Ship& one, double time)
{
    const Vec3 from = placeOf(one, time);
    if (one.gunner == Itself)
        lookAbout(one, from, time);
    for (Barrel& gun : one.guns)
    {
        if (time < gun.next)
            continue;
        if (!gun.left)
        {
            if (time > one.aimed)
                continue;
            gun.left = gun.shells;
        }
        float x = 0.0f, z = 0.0f;
        spread(one.fired, one.fired + 7, one.spread, static_cast<unsigned int>(one.id) * 7919u + static_cast<unsigned int>(one.fired), x, z);
        const Vec3 to = { one.aim.x + x, landAt(one.aim.x + x, one.aim.z + z), one.aim.z + z };
        const float away = std::sqrt((to.x - from.x) * (to.x - from.x) + (to.y - from.y) * (to.y - from.y) + (to.z - from.z) * (to.z - from.z)), part = one.hasBody && away > 2.0f * kAside ? kAside / away : 0.0f;
        shootFrom(gun.made, Vec3{ from.x + part * (to.x - from.x), from.y + part * (to.y - from.y), from.z + part * (to.z - from.z) }, to, gun.speed, one.team, one.player);
        ++one.fired;
        --gun.left;
        gun.next = time + (gun.left ? kBetween : gun.every);
    }
}

void end(std::size_t at, const char* why)
{
    const Ship one = s_ships[at];
    s_ships.erase(s_ships.begin() + at);
    if (tells())
        std::fprintf(stderr, "Command ships: side %d: the one over %.0f/%.0f has gone after %.0f s and %d shells: %s\n", one.team, one.on.x, one.on.z, now() - one.since, one.fired, why);
    if (world::IObject* const body = one.body.get())
        game->destroyObject(body);
}

Ship* find(int team, int asset)
{
    for (Ship& one : s_ships)
        if (one.team == team && one.asset == asset)
            return &one;
    return 0;
}

bool isWithin(const Ship& one, const Vec3& at) { return std::hypot(at.x - one.on.x, at.z - one.on.z) <= one.on.wide * orbit::kReach; }

} // anonymous namespace

const char* sendShip(int team, int asset, const AssetSheet& sheet, const std::vector<int>& notches, const Vec3& at, int player)
{
    if (!serverSide() || !isTeam(team) || !world::objectTemplateManager)
        return "none";
    Ship one;
    one.team = team;
    one.asset = asset;
    one.player = player;
    one.needs = sheet.needs;
    const std::string gunner = wordOf(sheet, notches, "gunner", "commander");
    one.gunner = gunner == "auto" ? Itself : gunner == "none" ? NoGunner : Commander;
    one.on.x = at.x;
    one.on.z = at.z;
    one.on.high = valueOf(sheet, notches, "height", 250.0f);
    one.on.wide = sheet.circle > 0.0f ? sheet.circle : 600.0f;
    one.on.speed = valueOf(sheet, notches, "speed", 70.0f);
    one.on.begins = beginsAt(team, at);
    one.ground = landAt(at.x, at.z);
    one.spread = valueOf(sheet, notches, "radius", 4.0f);
    one.health = sheet.health;
    one.since = now();
    one.until = one.since + valueOf(sheet, notches, "duration", lastsOf(sheet));
    one.aim = Vec3{ at.x, one.ground, at.z };
    one.aimed = one.gunner == NoGunner ? one.until : one.gunner == Commander ? one.since + kAimed : 0.0;
    const double begins = one.since + valueOf(sheet, notches, "delay", 3.0f);
    for (const Gun& gun : sheet.guns)
    {
        Barrel barrel;
        barrel.made = world::objectTemplateManager->getTemplate(gun.projectile);
        barrel.shells = gun.shells;
        barrel.every = gun.every;
        barrel.speed = gun.speed;
        barrel.next = begins + 0.4 * static_cast<double>(one.guns.size());
        if (!barrel.made)
            return "object";
        one.guns.push_back(barrel);
    }
    const std::string& craft = sheet.object[team - 1];
    world::IObjectTemplate* const made = craft.empty() || craft == "none" ? 0 : world::objectTemplateManager->getTemplate(craft);
    if (made)
    {
        float way = 0.0f;
        const Vec3 begin = placeOf(one, one.since, &way), turned = { way, 0.0f, 0.0f };
        world::IObject* const body = game->createObjectOnAllClients(made, begin, turned, true, 0, 0);
        if (body && made->getClassID() == world::CID_UAVVehicleTemplate)
            static_cast<world::UAVVehicle*>(body)->setSide(team);
        if (body)
        {
            one.body = body->getWeakPtr();
            one.hasBody = true;
        }
    }
    one.id = ++s_number;
    if (tells())
        std::fprintf(stderr, "Command ships: side %d: %s over %.0f/%.0f, %.0f metres high and %.0f away, %.0f metres a second, for %.0f s, %d guns, %s, aimed by %s\n", team, sheet.id.c_str(),
                     at.x, at.z, one.on.high, one.on.wide, one.on.speed, one.until - one.since, static_cast<int>(one.guns.size()), one.hasBody ? "with a craft" : "without a craft", gunner.c_str());
    s_ships.push_back(one);
    return 0;
}

bool shipFlies(int team, int asset) { return find(team, asset) != 0; }

const char* aimShip(int team, int asset, const Vec3& at, int player)
{
    Ship* const one = find(team, asset);
    if (!one)
        return "none";
    if (one->gunner != Commander)
        return "gunner";
    if (!isWithin(*one, at))
        return "range";
    one->aim = Vec3{ at.x, landAt(at.x, at.z), at.z };
    one->aimed = now() + kAimed;
    one->player = player;
    return 0;
}

bool shipReaches(int team, int asset, Vec3& over, float& metres)
{
    const Ship* const one = find(team, asset);
    if (!one || one->gunner != Commander)
        return false;
    over = Vec3{ one->on.x, one->ground, one->on.z };
    metres = one->on.wide * orbit::kReach;
    return true;
}

float partOfHit(const world::IObject* armoured)
{
    for (const Ship& one : s_ships)
        if (one.health > 0.0f && armoured && one.body.get() == armoured)
        {
            world::IArmorGLComp* const armour = static_cast<world::IArmorGLComp*>(one.body.get()->getArmorComponent());
            return armour && armour->getMaxHitPoints() > 0.0f ? armour->getMaxHitPoints() / one.health : 1.0f;
        }
    return 1.0f;
}

void followShips(double time)
{
    for (std::size_t i = 0; i < s_ships.size();)
    {
        Ship& one = s_ships[i];
        const char* const why = time >= one.until || time < one.since ? "its time is up" : isDown(one) ? "it has been shot down" : !postServesFor(one.team, one.needs) ? "its post is lost" : 0;
        if (why)
        {
            end(i, why);
            continue;
        }
        lead(one, time);
        shoot(one, time);
        ++i;
    }
}

void shipsAnew()
{
    for (const Ship& one : s_ships)
        if (world::IObject* const body = one.body.get())
            game->destroyObject(body);
    s_ships.clear();
}

void tellShips(world::IPlayer& player, State& state)
{
    const double time = now();
    for (const Ship& one : s_ships)
    {
        if (one.team != player.getTeam())
            continue;                               // the others see and hear it, or they do not
        const orbit::Place at = orbit::placeAt(one.on, static_cast<float>(time - one.since));
        ShipState it;
        it.id = one.id;
        it.asset = one.asset;
        it.x = static_cast<int>(std::floor(one.on.x + 0.5f));
        it.z = static_cast<int>(std::floor(one.on.z + 0.5f));
        it.high = static_cast<int>(one.on.high + 0.5f);
        it.wide = static_cast<int>(one.on.wide + 0.5f);
        it.speed = static_cast<int>(one.on.speed + 0.5f);
        it.angle = static_cast<int>(at.turn * 1000.0f) % 1000;
        it.left = (std::max)(1, static_cast<int>(std::ceil(one.until - time)));
        it.guns = one.gunner == Commander && player.getIsCommander();
        if (player.getIsCommander() && time <= one.aimed)
        {
            it.aims = true;
            it.aimX = static_cast<int>(std::floor(one.aim.x + 0.5f));
            it.aimZ = static_cast<int>(std::floor(one.aim.z + 0.5f));
        }
        state.ships.push_back(it);
    }
}

} // namespace command
} // namespace hfe
} // namespace dice
