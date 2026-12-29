// [CHOSEN, not recovered] docs/command-assets.md. See Flights.h.

#include "Flights.h"

#include "AssetEngine.h"
#include "CommandDesk.h"
#include "CommandEngine.h"
#include "CommandServer.h"
#include "JamField.h"
#include "../Common/GameEvent.h"
#include "../GameLogic/GameLogic.h"
#include "../GameLogic/SquadManager/ISquadManager.h"
#include "../IGame.h"
#include "../IGameLogic.h"
#include "../Kits/KitEngine.h"
#include "../Main/Game.h"
#include "../Objects/Game/CommanderToolsManager.h"
#include "../Objects/Game/UAVVehicle.h"
#include "../Objects/Game/UAVVehicleManager.h"
#include "../Objects/GameLogicComp/AbilityRadar.h"
#include "../Objects/GameLogicComp/IArmorGLComp.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/IWeaponObject.h"
#include "../Objects/ObjectLayoutAccess.h"
#include "../Objects/Projectiles/GenericProjectile.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../Physics/HeightmapCluster.h"
#include "../../Physics/IPhysicsNode.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <list>
#include <map>
#include <sstream>

namespace dice {
namespace hfe {

extern IBase* squadManager;
namespace world { extern IBase* heightmapCluster; }

namespace command {

namespace {

struct Flight
{
    int          team = 0, asset = -1, squad = 0;   // squad: that it goes along with
    bool         ofGame = false;                    // the drone of the game: CommanderToolState has its time
    std::string  group, needs;
    unsigned int mission = 0;                       // of the radar; 0: nothing is measured
    jam::Zone    zone;                              // `effect` 0: it looks
    WeakPtr<world::IObject> craft;
    bool         hasCraft = false;
    Vec3         at = { 0.0f, 0.0f, 0.0f }, drift = { 0.0f, 0.0f, 0.0f };
    float        radius = 0.0f, high = 0.0f;        // high: of the craft above the ground there
    std::string  mode;                              // how it looks: "sweep", "cone", "pulse", "steady"
    float        heading = 0.0f;                    // of a cone: degrees from north
    bool         plain = false;                     // the drone of the game, as every client shows it by itself
    float        speed = route::kSpeed;             // metres a second: behind whom it goes along with at most, and along its way
    std::vector<route::Place> way, line;            // that it flies along; fewer than two places: it has none. line: around the corners in a curve
    int          end = route::Still;
    float        flown = 0.0f;                      // metres of it
    BeamState    beam;                              // period 0: it has not set out yet, or none goes round
    double       since = 0.0, until = 0.0;
};

std::vector<Flight> s_flights;
std::vector<jam::Zone> s_zones;                     // of those that jam, for whoever asks many times a second
int s_number = 0;
double s_moved = 0.0, s_told = 0.0, s_logged = 0.0;
std::map<int, double> s_refused;                    // when the missile of a player has last found nothing because of one
struct Warned { int team = 0; Threat threat; };
std::map<unsigned int, Warned> s_warned;            // by the vehicle
std::map<int, bool> s_dark;                         // a client without a radar of ours: the drone is off his map

bool isTeam(int team) { return team == 1 || team == 2; }
double now() { return g_system ? g_system->getExactTime() : 0.0; }
ISquadManager* squads() { return static_cast<ISquadManager*>(squadManager); }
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

unsigned int whoIs(world::IObject* root)
{
    const world::radar::Sort sort = world::radar::sortOf(root);
    return sort == world::radar::OnFoot ? jam::Foot : sort == world::radar::InTheAir ? jam::Air : sort == world::radar::AtSea ? jam::Sea : jam::Ground;
}

// What somebody rides, else himself.
world::IObject* bodyOf(world::IPlayer& player)
{
    world::IObject* const body = player.getIsAlive() ? player.getVehicle() : 0;
    return body ? world::getRootParent(body) : 0;
}

bool place(world::IPlayer& player, jam::Body& body)
{
    world::IObject* const root = bodyOf(player);
    if (!root)
        return false;
    const Vec3 at = root->getAbsolutePosition();
    body.team = player.getTeam();
    body.who = whoIs(root);
    body.x = at.x;
    body.y = at.y;
    body.z = at.z;
    return true;
}

void gatherZones()
{
    s_zones.clear();
    for (const Flight& one : s_flights)
        if (one.zone.effect)
            s_zones.push_back(one.zone);
}

// ---- what the radar asks

bool hides(int team, const world::radar::Point& at, float metres)
{
    return !s_zones.empty() && jam::hides(s_zones, team, at.x, at.y, at.z, metres, now());
}
bool deaf(world::IPlayer* player) { return player && mapJammed(*player); }
void ghosts(int team, std::vector<world::radar::Ghost>& all)
{
    const double time = now();
    for (const jam::Zone& zone : s_zones)
        for (int i = 0; (zone.effect & jam::Decoys) && zone.team != team && jam::works(zone, time) && i < jam::kGhosts; ++i)
        {
            const jam::Ghost one = jam::ghostOf(zone, i, time);
            all.push_back({ one.number, { one.x, landAt(one.x, one.z), one.z } });
        }
}

// ---- in the air

// A cone looks twice as far as a circle, and only ahead of the place: about as much ground. Degrees from edge to edge.
const float kConeReach = 2.0f;
const char* const kConeWide = "70";

// From whoever holds the post, or from the trailer, over that place, unless he has said it.
float outwards(int team, const Vec3& at)
{
    if (chosenHeading(team) >= 0)
        return static_cast<float>(chosenHeading(team));
    ISquadManager* const all = static_cast<ISquadManager*>(squadManager);
    world::IPlayer* const chief = all && world::playerManager ? world::playerManager->getPlayerFromId(all->getCommander(team)) : 0;
    world::IObject* const body = chief && chief->getIsAlive() ? chief->getVehicle() : 0;
    if (!body)
        return 0.0f;
    const Vec3 from = body->getAbsolutePosition();
    const float turn = 57.2957795f * std::atan2(at.x - from.x, at.z - from.z);
    return turn < 0.0f ? turn + 360.0f : turn;
}

void looks(Flight& one, const AssetSheet& sheet, const std::vector<int>& notches)
{
    one.mode = wordOf(sheet, notches, "mode", "sweep");
    if (one.mode != "cone")
        return;
    one.radius *= kConeReach;
    one.heading = outwards(one.team, one.at);
}

// The way that has been drawn for it. A cone looks along it.
void sendAlong(Flight& one, const AssetSheet& sheet, const std::vector<int>& notches)
{
    one.speed = valueOf(sheet, notches, "speed", route::kSpeed);
    one.end = route::endOf(wordOf(sheet, notches, "path", "still"));
    one.way = one.squad > 0 || one.end == route::Still ? std::vector<route::Place>() : chosenWay(one.team);
    if (one.way.size() < 2)
        one.way.clear();
    one.line = route::legs(one.way, one.end);
    if (!one.line.empty() && one.mode == "cone")
        one.heading = route::after(one.line, one.end, 0.0f).heading;
}

bool isSound(std::string what)
{
    std::transform(what.begin(), what.end(), what.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return what == "radarsound";
}

// What the dials and the file say, as the radar wants to read it.
unsigned int observe(const Flight& one, const AssetSheet& sheet, const std::vector<int>& notches, float seconds)
{
    world::radar::Mission mission;
    mission.team = one.team;
    mission.squad = one.squad;
    mission.at = { one.at.x, one.at.y, one.at.z };
    mission.radius = one.radius;
    mission.heading = one.heading;
    mission.height = one.high > 0.0f ? one.high : 120.0f;
    mission.follows = 0.8;                                          // as the marks of the game: 0.3 seconds, and the 0.5 in which they fade (0x007827A0)
    mission.until = WorldPref::getWorldTime() + seconds + 5.0;      // it is ended from here; that is only in case nobody does
    std::vector<std::pair<std::string, std::string> > lines;
    const unsigned int who = jam::whoOf(wordOf(sheet, notches, "targets", "all"));
    if (who && who != jam::Everybody)
        lines.push_back(std::make_pair(std::string("radarTargets"),
                                       std::string(who & jam::Foot ? "infantry " : "") + (who & jam::Ground ? "ground " : "") + (who & jam::Air ? "air " : "") + (who & jam::Sea ? "naval " : "")));
    lines.push_back(std::make_pair(std::string("radarShare"), wordOf(sheet, notches, "share", "team")));
    // docs/ability-radar.md; what the mod writes itself comes after it, and goes before it.
    const auto line = [&lines](const char* what, const char* value) { lines.push_back(std::make_pair(std::string(what), std::string(value))); };
    if (one.mode == "sweep" && one.radius > 100.0f)         // more ground takes longer: the beam of the game covers 100 metres in 1.57 seconds
        lines.push_back(std::make_pair(std::string("radarSweepTime"), std::to_string(1.5708f * (std::min)(3.0f, one.radius / 100.0f))));
    if (one.mode == "cone")
    {
        line("radarMode", "Sector");
        line("radarShape", "Sector");
        line("radarHorizontalAngle", kConeWide);
        line("radarBeamWidth", "20");
        line("radarSweepTime", "1.2");
    }
    else if (one.mode == "pulse")               // everybody at once, and then nobody for a while
    {
        line("radarMode", "Pulse");
        line("radarSweepTime", "4");
        line("radarContactTime", "2.5");
        lines.push_back(std::make_pair(std::string("radarPulseWave"), std::to_string(kPulseWave)));     // each when the wave comes to him, as the map draws it
    }
    else if (one.mode == "steady")
    {
        line("radarMode", "Continuous");
        line("radarContactTime", "0.5");
    }
    // In percent, how fast its beam goes round, a cone swings or one pulse comes after the other: whom it finds is told when it comes to him, so the slower, the later again.
    const float pace = valueOf(sheet, notches, "pace", 100.0f) / 100.0f;
    if (one.mode != "steady" && std::fabs(pace - 1.0f) > 0.01f)
    {
        const float usual = one.mode == "cone" ? 1.2f : one.mode == "pulse" ? 4.0f : 1.5708f * (std::max)(1.0f, (std::min)(3.0f, one.radius / 100.0f)), turn = usual / pace;
        lines.push_back(std::make_pair(std::string("radarSweepTime"), std::to_string((std::max)(0.4f, turn))));
        lines.push_back(std::make_pair(std::string("radarContactTime"), std::to_string((std::max)(1.5f, (std::min)(5.0f, turn)))));
    }
    const std::string says = contactSound(sheet);
    if (!says.empty())
        line("radarSound", says.c_str());
    for (const std::pair<std::string, std::string>& said : sheet.radar)
        if (!isSound(said.first))
            lines.push_back(said);
    return world::radar::beginMission(mission, lines);
}

void start(Flight& one, const std::string& craft)
{
    world::UAVVehicleManager* const all = world::uavVehicleManager;
    if (all && craft != "none" && (one.ofGame || !all->hasUAVVehicle(one.team)))
    {
        Vec3 there = one.at;
        if (!one.ofGame)
            all->createUAVVehicle(there, one.team, craft);
        if (all->hasUAVVehicle(one.team))
        {
            world::IObject* const made = all->getUAVVehicleForTeam(one.team);
            one.craft = made->getWeakPtr();
            one.hasCraft = true;
            one.high = (std::max)(10.0f, made->getAbsolutePosition().y - landAt(one.at.x, one.at.z));
        }
    }
}

// Shot down, or taken away with its trailer.
bool lost(const Flight& one)
{
    world::IObject* const craft = one.craft.get();
    if (one.hasCraft && !craft)
        return true;
    world::IArmorGLComp* const armour = craft ? static_cast<world::IArmorGLComp*>(craft->getArmorComponent()) : 0;
    return armour && (armour->isDestroyed() || (armour->getMaxHitPoints() > 0.0f && !(armour->getHitPoints() > 0.0f)));
}

void end(std::size_t at, const char* why)
{
    const Flight one = s_flights[at];
    s_flights.erase(s_flights.begin() + at);
    if (one.mission)
        world::radar::endMission(one.mission);
    if (one.ofGame && world::commanderToolsManager)
        world::commanderToolsManager->endUAV(one.team);
    if (one.zone.effect)
        gatherZones();
    if (tells())
        std::fprintf(stderr, "Command assets: side %d: what was over %.0f/%.0f is gone after %.1f s: %s\n", one.team, one.at.x, one.at.z, now() - one.since, why);
}

// The middle of it is at one.at now.
void moved(Flight& one)
{
    one.at.y = landAt(one.at.x, one.at.z);
    if (one.mission)
        world::radar::moveMission(one.mission, { one.at.x, one.at.y, one.at.z });
    one.zone.x = one.at.x;
    one.zone.y = one.at.y;
    one.zone.z = one.at.z;
}

void turned(Flight& one, float heading, float seconds)      // a cone looks there, a little later
{
    if (!one.mission || one.mode != "cone")
        return;
    const float by = std::remainder(heading - one.heading, 360.0f), most = 60.0f * seconds;
    one.heading = std::fmod(one.heading + (std::max)(-most, (std::min)(most, by)) + 360.0f, 360.0f);
    world::radar::turnMission(one.mission, one.heading);
}

void goOn(Flight& one, float seconds)
{
    one.drift = Vec3{ 0.0f, 0.0f, 0.0f };
    if (seconds <= 0.0f)
        return;
    one.flown += one.speed * seconds;
    const route::Stand now = route::after(one.line, one.end, one.flown);
    one.drift.x = (now.at.x - one.at.x) / seconds;
    one.drift.z = (now.at.z - one.at.z) / seconds;
    one.at.x = now.at.x;
    one.at.z = now.at.z;
    moved(one);
    turned(one, now.heading, seconds);
}

// It goes behind them, not with them: so nobody is given away by where the middle is, and the craft need not jump.
void goAlong(Flight& one, float seconds)
{
    one.drift = Vec3{ 0.0f, 0.0f, 0.0f };
    world::IPlayer* const head = one.squad > 0 ? headOf(one.team, one.squad) : 0;
    world::IObject* const body = head ? bodyOf(*head) : 0;
    if (!body || seconds <= 0.0f)
        return;
    const Vec3 to = body->getAbsolutePosition();
    float x = (to.x - one.at.x) * 0.6f, z = (to.z - one.at.z) * 0.6f;
    const float fast = std::hypot(x, z);
    if (fast > one.speed)
    {
        x *= one.speed / fast;
        z *= one.speed / fast;
    }
    one.drift.x = x;
    one.drift.z = z;
    one.at.x += x * seconds;
    one.at.z += z * seconds;
    moved(one);
    const Mat4& stands = body->getAbsoluteTransformation();         // it looks where the leader does
    turned(one, 57.2957795f * std::atan2(stands.m[8], stands.m[10]), seconds);
}

// A client that has no radar of ours marks by itself what is in his world: only the game's own word that the drone is gone keeps his map dark.
void followOthers(double time)
{
    if (time - s_told < 0.25 && time >= s_told)
        return;
    s_told = time;
    if (s_zones.empty() && s_dark.empty())
        return;
    const std::list<world::IPlayer*> all = world::playerManager->getPlayers();
    for (std::list<world::IPlayer*>::const_iterator it = all.begin(); it != all.end(); ++it)
    {
        world::IPlayer& player = **it;
        const int id = player.getId();
        if (player.getIsAIPlayer() || id == 255 || world::radar::delivered(id))
            continue;
        const bool dark = mapJammed(player), was = s_dark.count(id) != 0;
        Vec3 at = { 0.0f, 0.0f, 0.0f };
        const bool drone = world::commanderToolsManager && world::commanderToolsManager->getUAVActive(player.getTeam(), &at);
        if (dark && !was && drone)
        {
            game->sendGameEventIfPlaying(id, new PostRemoteEvent(ECHud, 82u, false, 0, 0u, 0.0f));
            s_dark[id] = true;
        }
        else if (!dark && was)
        {
            if (drone)
                game->sendGameEventIfPlaying(id, new PostRemoteEvent(ECHud, 40u, false, &at, 12u, 0.0f));
            s_dark.erase(id);
        }
    }
    for (std::map<int, bool>::iterator it = s_dark.begin(); it != s_dark.end();)
        if (!world::playerManager->getPlayerFromId(it->first))
            s_dark.erase(it++);
        else
            ++it;
}

// Through whose eyes he looks, or from where above.
bool cameraJammed(world::IPlayer& player)
{
    if (world::IPlayer* const mate = kits::lookedAt(player))
        return mapJammed(*mate);
    if (!player.getOverheadCameraTopDownView() || !squadManager)
        return false;
    world::IObject* const camera = static_cast<world::IObject*>(squads()->getCommanderCam(player.getTeam()));
    if (!camera)
        return false;
    const Vec3 at = camera->getAbsolutePosition();
    return jam::hides(s_zones, player.getTeam(), at.x, landAt(at.x, at.z), at.z, -1.0f, now());
}

} // anonymous namespace

world::IPlayer* headOf(int team, int squad)
{
    world::IPlayer* found = 0;
    if (!isTeam(team) || squad < 1 || squad > 9 || !world::playerManager)
        return 0;
    const std::list<world::IPlayer*>& mates = world::playerManager->getPlayersInSquad(team, squad);
    for (std::list<world::IPlayer*>::const_iterator it = mates.begin(); it != mates.end(); ++it)
        if ((*it)->getIsAlive() && (*it)->getVehicle() && !(*it)->getIsManDown() && (!found || (*it)->getIsSquadLeader()))
            found = *it;
    return found;
}

void logFlights(double time);

const char* takeOff(int team, int asset, const AssetSheet& sheet, const std::vector<int>& notches, const Vec3& at, int squad)
{
    if (!serverSide() || !isTeam(team))
        return "none";
    Flight one;
    one.team = team;
    one.asset = asset;
    one.squad = squad;
    one.group = sheet.group;
    one.needs = sheet.needs;
    one.at = Vec3{ at.x, landAt(at.x, at.z), at.z };
    one.radius = valueOf(sheet, notches, "radius", 100.0f);
    const float seconds = valueOf(sheet, notches, "duration", 30.0f);
    one.since = now();
    one.until = one.since + seconds;
    if (sheet.kind == KindJam)
    {
        jam::Zone& zone = one.zone;
        zone.id = ++s_number;
        zone.team = team;
        zone.effect = jam::effectOf(wordOf(sheet, notches, "effect", "both"));
        zone.who = jam::whoOf(wordOf(sheet, notches, "targets", "all"));
        zone.x = one.at.x;
        zone.y = one.at.y;
        zone.z = one.at.z;
        zone.radius = one.radius;
        zone.top = valueOf(sheet, notches, "top", 300.0f);
        zone.burn = valueOf(sheet, notches, "burn", 40.0f);
        zone.since = one.since;
        zone.until = one.until;
        zone.follows = squad;
        if (!zone.effect || !zone.who)
            return "object";
    }
    start(one, sheet.object[team - 1]);
    if (sheet.kind == KindRecon)
        looks(one, sheet, notches);
    sendAlong(one, sheet, notches);
    if (sheet.kind == KindRecon)
    {
        one.mission = observe(one, sheet, notches, seconds);
        if (!one.mission)
            return "object";
    }
    if (tells())
        std::fprintf(stderr, "Command assets: side %d: %s, %s over %.0f/%.0f, %.0f metres for %.0f s, squad %d, %s\n", team, sheet.id.c_str(),
                     one.zone.effect ? jam::effectName(one.zone.effect).c_str() : "looks", one.at.x, one.at.z, one.radius, seconds, squad, one.hasCraft ? "with a craft" : "without a craft");
    s_flights.push_back(one);
    if (one.zone.effect)
        gatherZones();
    return 0;
}

void droneFlies(int team, const Vec3& at, float seconds)
{
    if (!serverSide() || !isTeam(team) || seconds <= 0.0f)
        return;
    for (std::size_t i = s_flights.size(); i-- > 0;)
        if (s_flights[i].team == team && s_flights[i].ofGame)
        {
            if (s_flights[i].mission)
                world::radar::endMission(s_flights[i].mission);
            s_flights.erase(s_flights.begin() + i);
        }
    const AssetSheet& sheet = book().all()[AssetDrone];
    Flight one;
    one.team = team;
    one.asset = AssetDrone;
    one.ofGame = true;
    one.squad = chosenSquad(team);
    one.group = sheet.group;
    one.at = Vec3{ at.x, landAt(at.x, at.z), at.z };
    one.radius = lasting(team, AssetDrone, "radius", gameLogic->getUAVRadius());
    looks(one, sheet, chosen(team));
    sendAlong(one, sheet, chosen(team));
    one.plain = one.mode == "sweep" && std::fabs(one.radius - gameLogic->getUAVRadius()) < 1.0f && one.way.empty();
    one.since = now();
    one.until = one.since + seconds;
    start(one, std::string());
    if (wordOf(sheet, chosen(team), "measure", "radar") != "original")
        one.mission = observe(one, sheet, chosen(team), seconds);
    if (tells())
        std::fprintf(stderr, "Command assets: side %d: the drone over %.0f/%.0f, %.0f metres for %.0f s, squad %d, %s, %s\n", team, one.at.x, one.at.z, one.radius, seconds, one.squad,
                     one.mission ? "measured" : "as in the original", one.hasCraft ? "with a craft" : "without a craft");
    s_flights.push_back(one);
}

void scanFor(int team, int squad)
{
    world::IHeightmapCluster* const land = static_cast<world::IHeightmapCluster*>(world::heightmapCluster);
    if (!serverSide() || !isTeam(team) || squad <= 0 || !land)
        return;
    const float stays = (std::max)(1.0f, gameLogic->getSatelliteScanVisibleTime());
    world::radar::Mission mission;
    mission.team = team;
    mission.squad = squad;
    mission.at = { 0.0f, landAt(0.0f, 0.0f), 0.0f };
    mission.radius = 0.75f * static_cast<float>(land->getWorldSize());          // to its corners
    mission.height = 1000.0f;
    mission.until = WorldPref::getWorldTime() + stays + 0.5;
    std::vector<std::pair<std::string, std::string> > lines;
    lines.push_back(std::make_pair(std::string("radarShare"), std::string("squad")));
    lines.push_back(std::make_pair(std::string("radarMode"), std::string("Pulse")));
    lines.push_back(std::make_pair(std::string("radarSweepTime"), std::to_string(2.0f * stays + 5.0f)));         // one alone
    lines.push_back(std::make_pair(std::string("radarContactTime"), std::to_string(stays)));
    world::radar::beginMission(mission, lines);
}

void followFlights(double time)
{
    const float seconds = time > s_moved && time - s_moved < 1.0 ? static_cast<float>(time - s_moved) : 0.0f;
    s_moved = time;
    world::radar::Jams all;
    all.hides = &hides;
    all.deaf = &deaf;
    all.ghosts = &ghosts;
    world::radar::setJams(all);
    for (std::size_t i = 0; i < s_flights.size();)
    {
        Flight& one = s_flights[i];
        Vec3 at = { 0.0f, 0.0f, 0.0f };
        const char* const why = one.ofGame ? !world::commanderToolsManager || !world::commanderToolsManager->getUAVActive(one.team, &at) ? "its time is up" : 0 : time >= one.until ? "its time is up" : 0;
        const char* const other = why ? why : lost(one) ? "the craft is lost" : !one.ofGame && !postServesFor(one.team, one.needs) ? "its post is lost" : 0;
        if (other)
        {
            end(i, other);
            continue;
        }
        if (one.squad > 0)
            goAlong(one, seconds);
        else if (!one.way.empty())
            goOn(one, seconds);
        ++i;
    }
    if (!s_zones.empty())
        gatherZones();
    followOthers(time);
    logFlights(time);
    for (std::map<int, double>::iterator it = s_refused.begin(); it != s_refused.end();)
        if (time - it->second > 5.0 || time < it->second)
            s_refused.erase(it++);
        else
            ++it;
}

void flightsAnew()
{
    for (const Flight& one : s_flights)
        if (one.mission)
            world::radar::endMission(one.mission);
    s_flights.clear();
    s_zones.clear();
    s_refused.clear();
    s_dark.clear();
    s_warned.clear();
    s_moved = s_told = 0.0;
}

bool flies(int team)
{
    for (const Flight& one : s_flights)
        if (one.team == team && !one.ofGame && one.hasCraft)
            return true;
    return false;
}

bool driftOf(int team, const Vec3& craft, Vec3& drift)
{
    for (const Flight& one : s_flights)
        if (one.team == team && one.hasCraft && (one.squad > 0 || !one.way.empty()))
        {
            drift = one.drift;
            // Over a hill it climbs, and it keeps its height behind it.
            const float wanted = one.at.y + one.high - craft.y;
            drift.y = (std::max)(-6.0f, (std::min)(9.0f, wanted * 0.4f));
            return true;
        }
    return false;
}

float busyFor(int team, const std::string& group)
{
    const double time = now();
    float left = 0.0f;
    for (const Flight& one : s_flights)
        if (!group.empty() && one.team == team && one.group == group)
            left = (std::max)(left, (std::max)(0.5f, static_cast<float>(one.until - time)));
    return left;
}

// With OPENBF2_MENU_TRACE: how it is with each player and everything in the air, every two seconds.
void logFlights(double time)
{
    if (!tells() || s_flights.empty() || (time - s_logged < 2.0 && time >= s_logged))
        return;
    s_logged = time;
    std::vector<Sighting> seen;
    for (const Flight& one : s_flights)
    {
        world::IObject* const craft = one.craft.get();
        const Vec3 at = craft ? craft->getAbsolutePosition() : Vec3{ 0.0f, 0.0f, 0.0f };
        seen.clear();
        if (one.mission)
            droneSees(one.team, seen);
        std::fprintf(stderr, "Command flights: side %d %s, %.0f m about %.0f/%.0f, squad %d, craft at %.0f/%.0f/%.0f, %.1f s left, %d seen\n", one.team,
                     one.zone.effect ? jam::effectName(one.zone.effect).c_str() : "looks", one.radius, one.at.x, one.at.z, one.squad, at.x, at.y, at.z, one.until - time, static_cast<int>(seen.size()));
    }
    const std::list<world::IPlayer*>& all = world::playerManager->getPlayers();
    int dark = 0;
    for (std::list<world::IPlayer*>::const_iterator it = all.begin(); it != all.end(); ++it)
    {
        jam::Body body;
        const bool there = place(**it, body), jammed = mapJammed(**it);
        dark += jammed ? 1 : 0;
        if (!(*it)->getIsAIPlayer())
            std::fprintf(stderr, "Command flights: player %d of side %d at %.0f/%.0f%s%s%s%s\n", (*it)->getId(), (*it)->getTeam(), body.x, body.z, there ? "" : ", dead", jammed ? ", map jammed" : "",
                         world::radar::delivered((*it)->getId()) ? ", measured" : "", s_refused.count((*it)->getId()) ? ", lock refused" : "");
    }
    std::fprintf(stderr, "Command flights: %d players have a jammed map, %d were refused a target lately\n", dark, static_cast<int>(s_refused.size()));
}

// Retail plays this one for each soldier that the line of the drone goes over, on the map of everybody on that side (Bf2MenuMapNode::updateUavTarget).
std::string contactSound(const AssetSheet& sheet)
{
    std::string says = "HUD_Satellite_target";
    for (const std::pair<std::string, std::string>& line : sheet.radar)
        if (isSound(line.first))
            says = line.second;
    return says == "none" ? std::string() : says;
}

bool jams() { return !s_zones.empty(); }

bool mapJammed(world::IPlayer& player)
{
    jam::Body body;
    return !s_zones.empty() && place(player, body) && jam::mapJammed(s_zones, body, now());
}

bool hiddenFrom(int team, const Vec3& at)
{
    return !s_zones.empty() && jam::hides(s_zones, team, at.x, at.y, at.z, -1.0f, now());
}

bool measures(world::IPlayer& player)
{
    for (const Flight& one : s_flights)
        if (one.ofGame && one.mission && one.team == player.getTeam())
            return world::radar::delivered(player.getId());
    return false;
}

bool lockRefused(const Vec3& from, world::IObject* launcher, const world::IObject* by, world::IObject* targetRoot)
{
    if (s_zones.empty() || !targetRoot)
        return false;
    jam::Body shooter, target;
    shooter.x = from.x;
    shooter.y = from.y;
    shooter.z = from.z;
    world::IObject* const thing = const_cast<world::IObject*>(by);
    world::IObject* const root = launcher ? world::getRootParent(launcher) : thing ? world::getRootParent(thing) : 0;
    if (world::IProjectileObject* const shell = thing ? static_cast<world::IProjectileObject*>(thing->queryInterface(world::IID_IProjectileObject)) : 0)
        shooter.team = static_cast<world::GenericProjectile*>(shell)->getTeam();
    if (!shooter.team && root)
        if (world::IPlayerControlObject* const seat = static_cast<world::IPlayerControlObject*>(root->queryInterface(world::IID_IPlayerControlObject)))
            shooter.team = seat->getTeam();
    shooter.who = root ? whoIs(root) : jam::Ground;
    if (world::IPlayerControlObject* const seat = static_cast<world::IPlayerControlObject*>(targetRoot->queryInterface(world::IID_IPlayerControlObject)))
        target.team = seat->getTeam();
    target.who = whoIs(targetRoot);
    const Vec3 at = targetRoot->getAbsolutePosition();
    target.x = at.x;
    target.y = at.y;
    target.z = at.z;
    return isTeam(shooter.team) && jam::refuses(s_zones, shooter, target, now());
}

void lockWasRefused(const world::IObject* by)
{
    world::IObject* const thing = const_cast<world::IObject*>(by);
    if (!thing)
        return;
    world::IPlayer* player = 0;
    if (world::IWeaponObject* const weapon = static_cast<world::IWeaponObject*>(thing->queryInterface(world::IID_IWeaponObject)))
        player = weapon->getPlayer();
    else if (world::IProjectileObject* const shell = static_cast<world::IProjectileObject*>(thing->queryInterface(world::IID_IProjectileObject)))
        player = static_cast<world::GenericProjectile*>(shell)->getPlayer();
    if (player)
        s_refused[player->getId()] = now();
}

bool droneSees(int team, std::vector<Sighting>& all)
{
    bool measured = false;
    std::vector<world::radar::Seen> seen;
    std::map<unsigned int, world::radar::Seen> known;
    for (const Flight& one : s_flights)
        if (one.team == team && one.mission)
        {
            measured = measured || one.ofGame;
            world::radar::missionSees(one.mission, seen);
            for (const world::radar::Seen& it : seen)
                known.insert(std::make_pair(it.object, it));
        }
    if (known.empty())
        return measured;
    const std::list<world::IPlayer*>& enemies = world::playerManager->getPlayers(3 - team);
    for (std::list<world::IPlayer*>::const_iterator it = enemies.begin(); it != enemies.end(); ++it)
    {
        world::IObject* const root = (*it)->getIsManDown() ? 0 : bodyOf(**it);
        const std::map<unsigned int, world::radar::Seen>::const_iterator found = root ? known.find(root->getObjectId()) : known.end();
        if (found == known.end())
            continue;
        Sighting one;
        one.player = (*it)->getId();
        one.at = Vec3{ found->second.at.x, found->second.at.y, found->second.at.z };
        one.soldier = found->second.soldier;
        all.push_back(one);
    }
    return measured;
}

void decoysFor(int team, std::vector<Sighting>& all)
{
    std::vector<world::radar::Ghost> some;
    ghosts(team, some);
    for (const world::radar::Ghost& it : some)
    {
        Sighting one;
        one.player = -1000 - static_cast<int>(it.number % 1000000u);
        one.at = Vec3{ it.at.x, it.at.y, it.at.z };
        all.push_back(one);
    }
}

void tellFlights(world::IPlayer& player, State& state)
{
    const int team = player.getTeam();
    if (s_flights.empty() || !isTeam(team))
        return;
    const double time = now();
    state.measured = measures(player);
    for (Flight& one : s_flights)
        if (one.team == team && one.mission && !one.zone.effect)
        {
            unsigned int tick = 0;
            double period = 0.0;
            if (!one.beam.period && world::radar::missionBeam(one.mission, tick, period))        // once: it is told again only when it is another one
            {
                one.beam.id = kDroneZone - AssetDrone + one.asset;
                one.beam.tick = static_cast<int>(tick);
                one.beam.period = static_cast<int>(period * 1000.0 + 0.5);
            }
            if (one.beam.period > 0)
                state.beams.push_back(one.beam);
        }
    if (!s_zones.empty())
    {
        const std::map<int, double>::const_iterator refused = s_refused.find(player.getId());
        state.jam.map = mapJammed(player);
        state.jam.lock = refused != s_refused.end() && time - refused->second < 1.0;
        state.jam.camera = cameraJammed(player);
    }
    for (const Flight& one : s_flights)
    {
        const bool own = one.team == team;
        // The drone that stays where it is has always been on the map of its side. The other side knows where its maps are blind: all of it, for there is a hole in all of them.
        if (own ? one.plain && !one.squad : !jam::isKnown(one.zone) || time < one.zone.since)
            continue;
        ZoneState it;
        it.other = !own;
        it.id = own ? (one.zone.effect ? one.zone.id : kDroneZone - AssetDrone + one.asset) : one.zone.id;
        const float x = one.at.x, z = one.at.z, radius = one.radius;
        it.left = own ? (std::max)(0, static_cast<int>(std::ceil(one.until - time))) : 0;      // how long it lasts is for those who have sent it
        it.effect = one.zone.effect ? jam::effectName(one.zone.effect) : "look";
        if (own)
        {
            it.squad = one.squad;
            it.mode = one.zone.effect ? std::string() : one.mode;
            it.heading = static_cast<int>(one.heading / 5.0f + 0.5f) * 5 % 360;
            if (!one.way.empty())
            {
                it.way = one.way;
                it.end = one.end == route::Loop ? "loop" : one.end == route::Back ? "back" : "once";
            }
        }
        // In steps: a circle that creeps along is no news every time. Of its own its side is told where it goes as well, so that it does not come by leaps (ZoneMotion.h).
        it.flies = own && (!one.way.empty() || one.squad > 0);
        it.goesX = it.flies ? static_cast<int>(std::floor(one.drift.x * 2.0f + 0.5f)) * 5 : 0;
        it.goesZ = it.flies ? static_cast<int>(std::floor(one.drift.z * 2.0f + 0.5f)) * 5 : 0;
        const int step = it.flies ? 2 : 5;
        it.x = static_cast<int>(std::floor(x / step + 0.5f)) * step;
        it.z = static_cast<int>(std::floor(z / step + 0.5f)) * step;
        it.radius = static_cast<int>(radius + 0.5f);
        if (one.asset >= 0 && one.asset < static_cast<int>(book().all().size()))
            it.look = lookOf(book().all()[one.asset], !own);
        state.zones.push_back(it);
    }
}

void warned(world::IObject* vehicle)
{
    world::IObject* const root = vehicle ? world::getRootParent(vehicle) : 0;
    world::IPlayerControlObject* const seat = root ? static_cast<world::IPlayerControlObject*>(root->queryInterface(world::IID_IPlayerControlObject)) : 0;
    if (!seat || !serverSide())
        return;
    Warned one;
    world::IPlayer* const rides = seat->getOccupingPlayer();
    one.team = rides ? rides->getTeam() : seat->getTeam();
    one.threat.squad = rides ? rides->getSquadId() : 0;
    one.threat.at = root->getAbsolutePosition();
    if (world::IPhysicsNode* const node = static_cast<world::IPhysicsNode*>(world::object_detail::LayoutAccess::physicsNode(root)))
    {
        const Vec3 speed = node->getPositionalSpeed();
        one.threat.speed = std::sqrt(speed.x * speed.x + speed.y * speed.y + speed.z * speed.z);
    }
    one.threat.time = now();
    s_warned[root->getObjectId()] = one;
}

void threatsOf(int team, std::vector<Threat>& all)
{
    all.clear();
    const double time = now();
    for (std::map<unsigned int, Warned>::iterator it = s_warned.begin(); it != s_warned.end();)
        if (time - it->second.threat.time > 8.0 || time < it->second.threat.time)
            s_warned.erase(it++);
        else
        {
            if (it->second.team == team)
                all.push_back(it->second.threat);
            ++it;
        }
}

bool jamsFor(int team, double seconds)
{
    for (const jam::Zone& zone : s_zones)
        if (zone.team == team && now() - zone.since >= seconds)
            return true;
    return false;
}

} // namespace command
} // namespace hfe
} // namespace dice
