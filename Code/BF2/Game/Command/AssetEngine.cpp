// [CHOSEN, not recovered] docs/command-assets.md. See AssetEngine.h.

#include "AssetEngine.h"
#include "DropVehicles.h"
#include "../Functions/ModLog.h"
#include "Flights.h"
#include "Scans.h"
#include "Landings.h"
#include "Ships.h"

#include "../Common/GameEvent.h"
#include "../GameLogic/GameLogic.h"
#include "../IGame.h"
#include "../IGameLogic.h"
#include "../MatchRulesEngine.h"
#include "../Objects/GameLogicComp/AbilityRadar.h"
#include "../Objects/GameLogicComp/IArmorGLComp.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/ObjectLayoutAccess.h"
#include "../Objects/Base/SimpleObjectTemplate.h"
#include "../Objects/Game/ArtilleryHandler.h"
#include "../Objects/Game/PlayerControlObject.h"
#include "../Objects/Game/TargetObject.h"
#include "../Objects/TargetObjectTemplate.h"
#include "../Objects/Projectiles/GenericProjectile.h"
#include "../Objects/Projectiles/GenericProjectileTemplate.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../IO/Console/Console.h"
#include "../../IO/Network/INetworkable.h"
#include "../../IO/Network/NetworkManager.h"
#include "../../Math/Mat4.h"
#include "../../Physics/BasicPhysicsSystem.h"
#include "../../Physics/HeightmapCluster.h"
#include "../../Physics/IPhysicsNode.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <list>
#include <sstream>

namespace dice {
namespace hfe {

namespace world {
extern IBase* heightmapCluster;                     // Core/Globals.cpp
extern IBase* basicPhysicsSystem;
}

namespace command {

namespace {

struct Falling                                      // something that is on its way down, or lies there for a while
{
    int            object = -1;                     // by its number on the network: it may be gone at any time
    WeakPtr<world::IObject> chute;                  // that of the server; each client has its own. It can be shot away
    Vec3           last = { 0.0f, 0.0f, 0.0f };
    double         stillSince = 0.0, until = 0.0;   // until: it is taken away then; 0: it stays
    int            grounded = 0;
    bool           hangs = false;
};

struct Salvo                                        // a strike that goes on
{
    const world::IObjectTemplate* made = 0;
    Vec3         at = { 0.0f, 0.0f, 0.0f };
    float        height = 0.0f, angle = 0.0f, turn = 0.0f, speed = 0.0f, radius = 0.0f, rhythm = 0.0f;
    int          shells = 0, fired = 0, team = 0, player = -1;
    unsigned int lot = 0;
    double       next = 0.0;
};

AssetBook s_book;
struct Said { bool type; std::string owner; std::vector<std::string> words; std::string where; };
std::vector<Said> s_said;                           // by the templates, in the order of the files
std::string s_level;
bool s_read = false, s_told = false;
AssetUse s_uses[2][kMostAssets];
std::vector<int> s_chosen[2];
int s_heading[2] = { -1, -1 };
std::vector<route::Place> s_way[2];
int s_along[2] = { 0, 0 };
bool s_old = false;
double s_round = 0.0;
std::vector<Falling> s_falling;
std::vector<Salvo> s_salvos;
struct Aimed { WeakPtr<world::IObject> target; double until = 0.0; };          // what a guided missile looks for, and when it is of no more use
std::vector<Aimed> s_aimed;
struct Traced { int object = -1; Vec3 last = { 0.0f, 0.0f, 0.0f }, wanted = { 0.0f, 0.0f, 0.0f }; double said = 0.0; unsigned int id = 0; };     // with OPENBF2_MENU_TRACE: where a shell has really gone
std::vector<Traced> s_traced;
bool tells()
{
    static const bool s_tells = std::getenv("OPENBF2_MENU_TRACE") != 0;
    return s_tells;
}
std::vector<AssetSheet> s_sheets;
unsigned int s_number = 0;

bool isTeam(int team) { return team == 1 || team == 2; }
double now() { return g_system ? g_system->getExactTime() : 0.0; }

// The times that the game has as numbers of its own: 30 and 5 seconds of the drone, 11 and 16 of the scan, 100 metres of the drone.
void setTimes(const AssetSheet* drone, const AssetSheet* scan)
{
    if (gameLogic)
        static_cast<GameLogic*>(gameLogic)->setAssetTimes(drone && drone->duration > 0.0f ? drone->duration : 30.0f, drone && drone->reloadTime >= 0.0f ? drone->reloadTime : 5.0f,
                                                          drone && drone->radius > 0.0f ? drone->radius : 100.0f, scan && scan->duration > 0.0f ? scan->duration : 11.0f,
                                                          scan && scan->reloadTime >= 0.0f ? scan->reloadTime : 16.0f);
}

world::IObject* objectOf(int number)
{
    return number >= 0 && io::networkManager ? io::networkManager->getObject(static_cast<unsigned short>(number)) : 0;
}

bool still(const Traced& one)                       // it is that shell, not what has got its number since
{
    world::IObject* const thing = objectOf(one.object);
    return thing && thing->getObjectId() == one.id;
}

// The ground there, or the water.
float landAt(float x, float z)
{
    world::IHeightmapCluster* const land = static_cast<world::IHeightmapCluster*>(world::heightmapCluster);
    return land ? (std::max)(static_cast<float>(land->getHeightInWorldCoords(x, z)), static_cast<float>(land->getWaterLevelInWorldCoords(x, z))) : 0.0f;
}

// Likewise, or what stands on it.
float groundAt(float x, float z)
{
    float high = landAt(x, z);
    world::IObject* hit = 0;
    Vec3 point = { 0.0f, 0.0f, 0.0f };
    const Vec3 from = { x, high + 500.0f, z }, to = { x, high, z };
    if (checkIfRayHitAnyObjectOrGround(from, to, 0, hit, false, false, true, &point) && point.y > high)
        high = point.y;
    return high;
}

bool isUsed(world::IObject& thing)
{
    return thing.getTemplate() && thing.getTemplate()->getClassID() == world::CID_PlayerControlObjectTemplate && static_cast<world::PlayerControlObject&>(thing).vehicleIsUsed();
}

void tellAll(unsigned int event, int number)
{
    game->sendGameEventToAll(new PostRemoteEvent(ECGameLogic, event, false, &number, 4u, 0.0f));
}

// Metres a second a second that it falls, and how fast it has to begin at least.
float fallOf(const world::IObjectTemplate* made, float& least)
{
    world::IObjectTemplate* const one = const_cast<world::IObjectTemplate*>(made);
    const world::SimpleObjectTemplate* const simple = static_cast<const world::SimpleObjectTemplate*>(one->queryImplementation(world::CID_SimpleObjectTemplate));
    const world::GenericProjectileTemplate* const flies = static_cast<const world::GenericProjectileTemplate*>(one->queryImplementation(world::CID_GenericProjectileTemplate));
    least = flies && flies->getThrust() > 0.0f ? flies->getThrustLimit() : 0.0f;
    return static_cast<world::IPhysicsSystem*>(world::basicPhysicsSystem)->getGravity() * (simple ? simple->getGravityModifier() : 1.0f);
}

// A shell of its own, as FireComp::launchProjectile lets one go, without a weapon. It is on the network like that of the guns, so every client sees it.
void launch(const world::IObjectTemplate* made, const Shot& shot, int team, int player, const Vec3& wanted, int number, int all)
{
    const float flat = std::sqrt(shot.vx * shot.vx + shot.vz * shot.vz);
    Mat4 way = Mat4::getIdentity();
    setRotationZXY(way, 0.0f, std::atan2(shot.vy, flat) * 57.295776f, flat > 0.01f ? -std::atan2(shot.vx, shot.vz) * 57.295776f : 0.0f);
    float zDegrees = 0.0f, xDegrees = 0.0f, yDegrees = 0.0f;
    getRotationZXY(way, zDegrees, xDegrees, yDegrees);
    const Vec3 from = { shot.x, shot.y, shot.z }, turned = { -yDegrees, -xDegrees, -zDegrees }, speed = { shot.vx, shot.vy, shot.vz };
    world::IObject* const object = gameLogic->spawnObject(made, from, turned, 1);
    world::IProjectileObject* const face = object ? static_cast<world::IProjectileObject*>(object->queryInterface(world::IID_IProjectileObject)) : 0;
    if (!face)
    {
        if (object)
            game->destroyObject(object);
        return;
    }
    world::GenericProjectile* const shell = static_cast<world::GenericProjectile*>(face);
    shell->setTeam(team);
    shell->activate();
    shell->setPlayer(player >= 0 && world::playerManager ? world::playerManager->getPlayerFromId(player) : 0);
    if (world::IPhysicsNode* const node = static_cast<world::IPhysicsNode*>(world::object_detail::LayoutAccess::physicsNode(object)))
    {
        node->setIsAwake();
        node->setPositionalSpeed(speed);
    }
    shell->initOnLaunch();
    if (tells())
    {
        std::fprintf(stderr, "Command assets: shell %d of %d from %.0f/%.0f/%.0f to %.0f/%.0f/%.0f at %.0f/%.0f/%.0f\n", number, all, from.x, from.y, from.z, wanted.x, wanted.y, wanted.z, speed.x,
                     speed.y, speed.z);
        Traced one;
        one.object = object->getNetworkable() ? object->getNetworkable()->m_networkableId : -1;
        one.last = from;
        one.id = object->getObjectId();
        one.wanted = wanted;
        s_traced.push_back(one);
    }
}

void shoot(const Salvo& salvo)
{
    float x = 0.0f, z = 0.0f, least = 0.0f;
    spread(salvo.fired, salvo.shells, salvo.radius, salvo.lot, x, z);
    const Vec3 to = { salvo.at.x + x, landAt(salvo.at.x + x, salvo.at.z + z), salvo.at.z + z };
    const float gravity = fallOf(salvo.made, least);
    launch(salvo.made, shotAt(to.x, to.y, to.z, salvo.height, salvo.angle, salvo.turn, salvo.speed, gravity, least), salvo.team, salvo.player, to, salvo.fired + 1, salvo.shells);
}

// As ArtilleryHandler has one for each side: on the server alone, for the missile is what the network carries.
void aimAt(const Vec3& at, double until)
{
    world::TargetObjectTemplate* const made = static_cast<world::TargetObjectTemplate*>(world::objectTemplateManager->getTemplate(std::string("UniqueTarget")));
    world::TargetObject* const target = made && made->getTargetType() == 3 ? static_cast<world::TargetObject*>(made->createObject()) : 0;
    if (!target)
        return;
    target->init();
    Vec3 place = at;
    place.y = landAt(at.x, at.z);
    target->setAbsolutePosition(place);
    target->setTargetActive(true, true);
    Aimed one;
    one.target = target->getWeakPtr();
    one.until = until;
    s_aimed.push_back(one);
}

const char* strike(int team, const AssetSheet& sheet, const std::vector<int>& notches, const Vec3& at, int player)
{
    Salvo one;
    one.made = world::objectTemplateManager ? world::objectTemplateManager->getTemplate(sheet.projectile) : 0;
    if (!one.made)
        return "object";
    if (s_salvos.size() >= 8)
        return "cooldown";
    one.at = at;
    one.shells = (std::max)(1, (std::min)(60, static_cast<int>(valueOf(sheet, notches, "shells", 1.0f) + 0.5f)));
    one.radius = valueOf(sheet, notches, "radius", one.shells > 1 ? 25.0f : 0.0f);
    one.rhythm = (std::max)(0.05f, valueOf(sheet, notches, "rhythm", 0.4f));
    one.height = valueOf(sheet, notches, "height", 400.0f);
    one.angle = valueOf(sheet, notches, "angle", 75.0f);
    one.speed = valueOf(sheet, notches, "speed", 150.0f);
    one.lot = static_cast<unsigned int>(WorldPref::getTickCount()) * 7919u + static_cast<unsigned int>(team);
    one.turn = static_cast<float>(one.lot % 6283u) * 0.001f;
    one.team = team;
    one.player = player;
    one.next = now() + valueOf(sheet, notches, "delay", 3.0f);
    s_salvos.push_back(one);
    // One that looks for the "unique target" of a commander (seek.targetType TTUnique, as the cruise missile of AIX) would else go where the guns have fired last.
    const world::GenericProjectileTemplate* const flies = static_cast<const world::GenericProjectileTemplate*>(const_cast<world::IObjectTemplate*>(one.made)->queryImplementation(world::CID_GenericProjectileTemplate));
    if (flies && flies->getThrust() > 0.0f)
        aimAt(at, one.next + one.rhythm * static_cast<float>(one.shells) + 20.0);
    return 0;
}

const char* letFall(int team, const AssetSheet& sheet, const std::vector<int>& notches, const Vec3& at);

// What the mod names and the game does not have, or cannot show to everybody.
void checkBook()
{
    const std::vector<AssetSheet> all = s_book.all();
    for (const AssetSheet& one : all)
    {
        const std::string names[2] = { one.kind == KindStrike ? one.projectile : one.object[0], one.kind == KindStrike ? one.projectile : one.object[1] };
        const bool craft = one.kind == KindRecon || one.kind == KindJam || one.kind == KindAircraft;
        bool shoots = true;
        for (const Gun& gun : one.guns)
        {
            world::IObjectTemplate* const made = world::objectTemplateManager ? world::objectTemplateManager->getTemplate(gun.projectile) : 0;
            if (made && !made->getNetworkableInfo().empty() && made->queryImplementation(world::CID_GenericProjectileTemplate))
                continue;
            modlog::wrong("Command assets: %s is left out, for \"%s\" is no projectile that everybody would see", one.id.c_str(), gun.projectile.c_str());
            shoots = false;
            break;
        }
        if (!shoots)
        {
            s_book.leaveOut(one.id);
            continue;
        }
        for (int i = 0; i < 2 && !one.standard && one.kind != KindReinforce; ++i)
        {
            if (craft && (names[i].empty() || names[i] == "none"))
                continue;                           // that of the game, or none that one could see
            world::IObjectTemplate* const made = world::objectTemplateManager ? world::objectTemplateManager->getTemplate(names[i]) : 0;
            const char* const why = !made ? "is not there" : made->getNetworkableInfo().empty() ? "has no ObjectTemplate.setNetworkableInfo, so nobody would see it"
                                  : one.kind == KindStrike && !made->queryImplementation(world::CID_GenericProjectileTemplate) ? "is not a projectile"
                                  : craft && made->getClassID() != world::CID_UAVVehicleTemplate ? "is not a UAVVehicle" : 0;
            if (!why)
                continue;
            modlog::wrong("Command assets: %s is left out, for \"%s\" %s", one.id.c_str(), names[i].c_str(), why);
            s_book.leaveOut(one.id);
            break;
        }
    }
}

std::string placeNow() { return io::mainConsole ? modlog::where() + ": " : std::string(); }

} // anonymous namespace

const AssetBook& book() { return s_book; }

void templateIs(const std::string& owner, const std::string& type)
{
    const Said one = { true, owner, std::vector<std::string>(1, type), placeNow() };
    s_said.push_back(one);
    s_old = true;
}

void templateSays(const std::string& owner, const std::vector<std::string>& words)
{
    const Said one = { false, owner, words, placeNow() };
    s_said.push_back(one);
    s_old = true;
}

void templatesGone()
{
    s_said.clear();
    s_old = true;
}

void bookOfLevel()
{
    if (s_read && !s_old && (!game || game->getCurrentMapLevelPath() == s_level))
        return;
    s_told = false;
    readBook();
}

void readBook()
{
    const std::string level = game ? game->getCurrentMapLevelPath() : std::string();
    s_book = AssetBook();
    s_level = level;
    s_read = true;
    s_old = false;
    for (const Said& one : s_said)
        if (one.type)
            s_book.made(one.owner, one.words[0], one.where);
        else
            s_book.say(one.owner, one.words, one.where);
    for (const std::string& line : s_book.finish())
        modlog::wrong("Command assets: %s", line.c_str());
    checkBook();
    std::istringstream without(matchrules::withoutOfMatch());       // whoever has made the match has switched them off
    for (std::string id; std::getline(without, id, ',');)
        s_book.without(id);
    if (s_book.changes())
    {
        std::fprintf(stderr, "Command assets: %u, %u lines of the mod and of the level\n", static_cast<unsigned int>(s_book.all().size()), static_cast<unsigned int>(s_said.size()));
        std::string names;
        for (const AssetSheet& one : s_book.all())
            names += (names.empty() ? "" : ", ") + one.id;
        modlog::note("What a commander has here: " + names);
    }
    setTimes(s_book.find("drone"), s_book.find("scan"));
    world::radar::missionSounds(std::string());
    for (const AssetSheet& one : s_book.all())
        if (one.kind == KindDrone || one.kind == KindRecon)
        {
            double gap = 0.5;
            for (const std::pair<std::string, std::string>& line : one.radar)
                if (line.first.size() == 18 && (line.first == "radarSoundCooldown" || line.first == "radarsoundcooldown"))
                    gap = std::atof(line.second.c_str());
            if (!contactSound(one).empty())
                world::radar::missionSounds(contactSound(one), gap);
        }
}

void bookIsOld() { s_old = true; }
bool bookIsStale() { return s_read && s_old; }

// What the book cannot know: what the guns, the drone and the scan of this match do by themselves.
const float kGunsSpread = 35.0f;                    // metres, while there is no gun that could tell it

void fit(int team)
{
    int guns = 0, shells = 0;
    float every = 0.0f;
    world::ArtilleryHandler* const all = isTeam(team) && world::artilleryManager ? world::artilleryManager->getHandler(static_cast<unsigned char>(team)) : 0;
    if (all && all->ownSalvo(guns, shells, every))
    {
        s_book.fit(AssetArtillery, "shells", static_cast<float>(shells));
        s_book.fit(AssetArtillery, "rhythm", every);
    }
    const float around = all ? all->ownSpread() : 0.0f;
    s_book.fit(AssetArtillery, "radius", around > 0.0f ? around : kGunsSpread);
    if (!gameLogic)
        return;
    s_book.fit(AssetDrone, "radius", gameLogic->getUAVRadius());
    s_book.fit(AssetDrone, "duration", gameLogic->getUAVActiveTime());
    s_book.fit(AssetScan, "duration", gameLogic->getSatelliteScanActiveTime());
}

float ownInterval(int team)
{
    world::ArtilleryHandler* const all = isTeam(team) && world::artilleryManager ? world::artilleryManager->getHandler(static_cast<unsigned char>(team)) : 0;
    return all ? all->getOwnInterval() : -1.0f;
}

int bookStamp(int team)
{
    int guns = 0, shells = 0;
    float every = 0.0f;
    world::ArtilleryHandler* const all = isTeam(team) && world::artilleryManager ? world::artilleryManager->getHandler(static_cast<unsigned char>(team)) : 0;
    return all && all->ownSalvo(guns, shells, every) ? 4000 * team + shells + (all->ownSpread() > 0.0f ? 2000 : 0) : 4000 * team;
}

std::string bookText(int team)
{
    fit(team);
    if (!s_book.changes() && !s_told)
        return std::string();
    s_told = true;                                  // from now on also that it is as in the original again
    std::string text = "v 1\n";
    for (std::size_t i = 0; i < s_book.all().size(); ++i)
    {
        AssetSheet one = s_book.all()[i];
        if (one.reloadTime < 0.0f && i < static_cast<std::size_t>(kAssets) && gameLogic)      // a page tells what a dial costs before it is used
            one.reloadTime = i == AssetArtillery ? ownInterval(team) : i == AssetDrone ? gameLogic->getUAVReloadTime() : i == AssetScan ? gameLogic->getSatelliteScanReloadTime() : 60.0f;
        text += tellOf(one) + "\n";
    }
    return text;
}

void usesAnew(double time)
{
    for (int team = 0; team < 2; ++team)
    {
        for (int i = 0; i < kMostAssets; ++i)
            s_uses[team][i] = AssetUse();
        s_chosen[team].clear();
        s_along[team] = 0;
    }
    s_round = time;
    drops::roundBegins();
    flightsAnew();
    scansAnew();
    landingsAnew();
    shipsAnew();
    for (const Aimed& one : s_aimed)                // that is ours alone
        if (world::IObject* const target = one.target.get())
            game->destroyObject(target);
    s_aimed.clear();
    s_falling.clear();                              // the game takes away what is there
    s_salvos.clear();
}

const AssetUse& useOf(int team, int asset)
{
    static const AssetUse s_none;
    return isTeam(team) && asset >= 0 && asset < kMostAssets ? s_uses[team - 1][asset] : s_none;
}

double roundBegan() { return s_round; }

int chosenHeading(int team) { return isTeam(team) ? s_heading[team - 1] : -1; }

const std::vector<route::Place>& chosenWay(int team)
{
    static const std::vector<route::Place> s_none;
    return isTeam(team) ? s_way[team - 1] : s_none;
}

void choose(int team, const std::vector<int>& notches, int squad, int heading, const std::vector<route::Place>& way)
{
    if (!isTeam(team))
        return;
    fit(team);
    s_heading[team - 1] = heading;
    s_way[team - 1] = way;
    s_chosen[team - 1] = notches;
    s_along[team - 1] = squad;
}
int chosenSquad(int team) { return isTeam(team) ? s_along[team - 1] : 0; }

const std::vector<int>& chosen(int team)
{
    static const std::vector<int> s_none;
    return isTeam(team) ? s_chosen[team - 1] : s_none;
}

float lasting(int team, int asset, const char* what, float original)
{
    return isTeam(team) && asset >= 0 && asset < static_cast<int>(s_book.all().size()) ? valueOf(s_book.all()[asset], s_chosen[team - 1], what, original) : original;
}

int severalAtMost(int asset)
{
    int most = 1;
    if (asset >= 0 && asset < static_cast<int>(s_book.all().size()))
        for (const Dial& dial : s_book.all()[asset].dials)
            for (std::size_t i = 0; dial.name == "count" && i < dial.notches.size(); ++i)
                most = (std::max)(most, std::atoi(dial.notches[i].name.c_str()));
    return (std::min)(4, most);
}

int several(int team, int asset) { return (std::max)(1, (std::min)(4, static_cast<int>(lasting(team, asset, "count", 1.0f) + 0.5f))); }

float used(int team, int asset, float original, float running)
{
    if (!isTeam(team) || asset < 0 || asset >= static_cast<int>(s_book.all().size()))
        return running + original;
    const AssetSheet& sheet = s_book.all()[asset];
    AssetUse& use = s_uses[team - 1][asset];
    use.at = now();
    ++use.used;
    const float along = s_along[team - 1] > 0 && sheet.follow > 0.0f ? sheet.follow : 1.0f;
    use.wait = running + (sheet.reloadTime < 0.0f && sheet.dials.empty() ? original * along : reloadOf(sheet, s_chosen[team - 1], original, 0.0f, along));
    return use.wait;
}

void bar(int team, int asset, float seconds)
{
    if (isTeam(team) && asset >= 0 && asset < static_cast<int>(s_book.all().size()))
        s_uses[team - 1][asset].barred = now() + seconds;
}

float waitOf(int team, int asset, float original)
{
    if (gameLogic && !gameLogic->isServer())        // a player, before he asks: by what the server has told him
        return asset >= 0 && asset < static_cast<int>(s_sheets.size()) ? reloadOf(s_sheets[asset], std::vector<int>(), original) : original;
    const AssetUse& use = useOf(team, asset);
    return use.used > 0 ? use.wait : original;
}

const char* begin(int team, const AssetSheet& sheet, const std::vector<int>& notches, const Vec3& at, int player)
{
    return !isTeam(team) || !gameLogic || !game ? "none" : sheet.kind == KindDrop ? letFall(team, sheet, notches, at) : sheet.kind == KindStrike ? strike(team, sheet, notches, at, player) : "none";
}

int salvoOf(int team, int guns, int own)
{
    const float before = static_cast<float>(guns * own), all = lasting(team, AssetArtillery, "shells", before);
    return all > 0.0f && all != before && guns > 0 ? (std::max)(1, static_cast<int>(all + 0.5f)) : 0;
}

int shellsOf(int gun, int guns, int salvo) { return guns > 0 ? salvo / guns + (gun < salvo % guns ? 1 : 0) : salvo; }

void aside(int team, int shell, int all, const Vec3& target, Vec3& place)
{
    const float radius = lasting(team, AssetArtillery, "radius", -1.0f);
    float times = 1.0f;
    if (radius < 0.0f)                              // as the guns have it, or so many times as wide
    {
        if (!isTeam(team) || !timesOf(s_book.all()[AssetArtillery], s_chosen[team - 1], "radius", times) || times == 1.0f)
            return;
        place.x = target.x + times * (place.x - target.x);
        place.z = target.z + times * (place.z - target.z);
        place.y = landAt(place.x, place.z);
        return;
    }
    float x = 0.0f, z = 0.0f;
    spread(shell, (std::max)(shell + 1, all), radius, static_cast<unsigned int>(WorldPref::getTickCount()), x, z);
    place.x = target.x + x;
    place.z = target.z + z;
    place.y = landAt(place.x, place.z);
}

namespace {

const char* letFall(int team, const AssetSheet& sheet, const std::vector<int>& notches, const Vec3& at)
{
    world::IObjectTemplate* const made = isTeam(team) && world::objectTemplateManager ? world::objectTemplateManager->getTemplate(sheet.object[team - 1]) : 0;
    if (!made)
    {
        modlog::wrong("Command assets: %s has no object \"%s\"", sheet.id.c_str(), isTeam(team) ? sheet.object[team - 1].c_str() : "");
        return "object";
    }
    const int count = (std::max)(1, (std::min)(16, static_cast<int>(valueOf(sheet, notches, "count", 1.0f) + 0.5f)));
    const float height = valueOf(sheet, notches, "height", gameLogic->getVehicleDropHeight()), life = valueOf(sheet, notches, "life", 0.0f);
    int fallen = 0;
    if (tells())
        std::fprintf(stderr, "Command assets: %d of %s from %.0f metres at %.0f/%.0f\n", count, sheet.object[team - 1].c_str(), height, at.x, at.z);
    for (int i = 0; i < count; ++i)
    {
        // The first one where it is wanted, the others around it.
        const float turn = count > 1 ? 6.2831853f * static_cast<float>(i - 1) / static_cast<float>(count - 1) : 0.0f, away = i ? 9.0f + 1.5f * static_cast<float>(count) : 0.0f;
        Vec3 where = { at.x + away * std::cos(turn), 0.0f, at.z + away * std::sin(turn) };
        where.y = groundAt(where.x, where.z) + height;
        const Vec3 none = { 0.0f, 0.0f, 0.0f };
        world::IObject* const thing = game->createObjectOnAllClients(made, where, none, true, 0, 0);
        io::INetworkable* const known = thing ? thing->getNetworkable() : 0;
        if (!known)
            continue;
        ++fallen;
        Falling one;
        one.object = known->m_networkableId;
        one.last = where;
        one.stillSince = now();
        one.until = life > 0.0f ? now() + life : 0.0;
        // A crate has its own; everything else hangs on that of the vehicles of the game, which every client knows how to put there.
        world::IObjectTemplate* const chute = made->getClassID() == world::CID_SupplyObjectTemplate ? 0 : world::objectTemplateManager->getTemplate(std::string("supply_parachute"));
        if (chute)
        {
            tellAll(22u, one.object);
            if (world::IObject* const above = chute->createObject())
            {
                above->init();
                thing->addChild(above);
                const Vec3 over = { 0.0f, 2.5f, 0.0f };
                above->setRelativePosition(over);
                one.chute = above->getWeakPtr();
                one.hangs = true;
            }
        }
        s_falling.push_back(one);
    }
    return fallen ? 0 : "object";
}

} // anonymous namespace

void shootFrom(const world::IObjectTemplate* made, const Vec3& from, const Vec3& to, float speed, int team, int player)
{
    float least = 0.0f;
    const float gravity = made ? fallOf(made, least) : 0.0f;
    if (made)
        launch(made, shotFrom(from.x, from.y, from.z, to.x, to.y, to.z, speed, gravity, least), team, player, to, 1, 1);
}

void followFalling(double time)
{
    for (std::size_t i = 0; i < s_aimed.size();)
        if (time < s_aimed[i].until && s_aimed[i].target.get())
            static_cast<world::TargetObject*>(s_aimed[i++].target.get())->setTargetActive(true, false);         // else it goes out after a while
        else
        {
            if (world::IObject* const target = s_aimed[i].target.get())
                game->destroyObject(target);
            s_aimed.erase(s_aimed.begin() + i);
        }
    for (std::size_t i = 0; i < s_traced.size();)
        if (still(s_traced[i]))
        {
            Traced& one = s_traced[i++];
            one.last = objectOf(one.object)->getAbsolutePosition();
            if (time - one.said >= 1.0 && i <= 3)
            {
                one.said = time;
                std::fprintf(stderr, "Command assets: shell %d is at %.0f/%.0f/%.0f\n", one.object, one.last.x, one.last.y, one.last.z);
            }
        }
        else
        {
            const Traced one = s_traced[i];
            std::fprintf(stderr, "Command assets: a shell for %.0f/%.0f/%.0f was last at %.1f/%.1f/%.1f, %.1f metres beside it\n", one.wanted.x, one.wanted.y, one.wanted.z, one.last.x, one.last.y, one.last.z,
                         std::hypot(one.last.x - one.wanted.x, one.last.z - one.wanted.z));
            s_traced.erase(s_traced.begin() + i);
        }
    for (std::size_t i = 0; i < s_salvos.size();)
    {
        Salvo& one = s_salvos[i];
        for (int now_ = 0; now_ < 4 && one.fired < one.shells && time >= one.next; ++now_)         // no more than four in one step of the server
        {
            shoot(one);
            ++one.fired;
            one.next += one.rhythm;
        }
        if (one.fired >= one.shells)
            s_salvos.erase(s_salvos.begin() + i);
        else
            ++i;
    }
    for (std::size_t i = 0; i < s_falling.size();)
    {
        Falling& one = s_falling[i];
        world::IObject* const thing = objectOf(one.object);
        if (!thing)
        {
            s_falling.erase(s_falling.begin() + i);         // and its chute with it: that is a child
            continue;
        }
        if (one.hangs)
        {
            world::IPhysicsNode* const body = static_cast<world::IPhysicsNode*>(world::object_detail::LayoutAccess::physicsNode(thing));
            world::IArmorGLComp* const armour = static_cast<world::IArmorGLComp*>(thing->getArmorComponent());
            const Vec3 at = thing->getAbsolutePosition();
            const float x = at.x - one.last.x, y = at.y - one.last.y, z = at.z - one.last.z;
            one.grounded = body && !body->getIsInAir() ? one.grounded + 1 : 0;
            if (x * x + y * y + z * z >= 0.01f || time < one.stillSince)
                one.stillSince = time;
            one.last = at;
            if (one.grounded > 1 || time - one.stillSince > 0.5 || (armour && armour->isDestroyed()))
            {
                if (world::IObject* const above = one.chute.get())
                    world::objectManager->destroyObject(above);
                one.hangs = false;
                tellAll(23u, one.object);
            }
        }
        if (one.until > 0.0 && time >= one.until && isUsed(*thing))
            one.until = time + 10.0;                        // nobody loses the seat under him
        if (one.until > 0.0 && time >= one.until)
        {
            game->destroyObject(thing);
            s_falling.erase(s_falling.begin() + i);
            continue;
        }
        if (!one.hangs && one.until <= 0.0)
        {
            s_falling.erase(s_falling.begin() + i);         // it is there to stay
            continue;
        }
        ++i;
    }
}

const std::vector<AssetSheet>& sheets() { return s_sheets; }
unsigned int sheetsNumber() { return s_number; }

void bookReceived(const std::string& text)
{
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || line.compare(0, 2, "v ") != 0)
        return;
    std::vector<AssetSheet> all;
    while (std::getline(in, line) && all.size() < static_cast<std::size_t>(kMostAssets))
    {
        AssetSheet one;
        if (!readTold(line, one))
            return;                                 // their places are their numbers: all of them, or none
        all.push_back(one);
    }
    if (all.size() < static_cast<std::size_t>(kAssets))
        return;
    s_sheets.swap(all);
    ++s_number;
    if (!gameLogic || !gameLogic->isServer())
        setTimes(&s_sheets[AssetDrone], &s_sheets[AssetScan]);          // what the screen of the mod counts by
}

void bookLeaves()
{
    drops::leaves();
    if (!s_sheets.empty())
        ++s_number;
    s_sheets.clear();
    if (!gameLogic || !gameLogic->isServer())
        setTimes(0, 0);
}

} // namespace command
} // namespace hfe
} // namespace dice
