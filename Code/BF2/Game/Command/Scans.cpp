// [CHOSEN, not recovered] docs/command-assets.md, "The scan". See Scans.h.

#include "Scans.h"

#include "AssetEngine.h"
#include "CommandDesk.h"
#include "CommandLink.h"
#include "Flights.h"
#include "ScanLine.h"
#include "../IGameLogic.h"
#include "../GameLogic/SquadManager/ISquadManager.h"
#include "../Objects/GameLogicComp/AbilityRadar.h"
#include "../Objects/IObject.h"
#include "../Objects/IPlayer.h"
#include "../../Core/System.h"
#include "../../Physics/HeightmapCluster.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace dice {
namespace hfe {

namespace world { extern IBase* heightmapCluster; }

namespace command {

namespace {

const int kAllSquads = -1;

struct Scan
{
    int          team = 0, squad = 0;       // who is told besides the commander: that squad, kAllSquads, 0 nobody
    bool         ofGame = false;            // the client of the commander goes over it by itself: he is told nothing
    unsigned int mission = 0;
    scan::Line   line;
    std::string  mode;
    float        x = 0.0f, z = 0.0f, half = 0.0f;
    std::vector<std::pair<std::string, std::string> > said;    // to the radar, but for whom it is
    BeamState    beam;                      // since when it goes, and for how long
    double       since = 0.0, over = 0.0, until = 0.0;      // over: its line is through; until: its marks are gone
};
std::vector<Scan> s_scans;

double now() { return g_system ? g_system->getExactTime() : 0.0; }
bool isTeam(int team) { return team == 1 || team == 2; }

double wholeLevel()
{
    world::IHeightmapCluster* const land = static_cast<world::IHeightmapCluster*>(world::heightmapCluster);
    return land ? static_cast<double>(land->getWorldSize()) : 0.0;
}

float paceOf(const AssetSheet& sheet, const std::vector<int>& notches) { return valueOf(sheet, notches, "pace", 100.0f); }
float usual(const AssetSheet& sheet, const std::vector<int>& notches) { return valueOf(sheet, notches, "duration", gameLogic ? gameLogic->getSatelliteScanActiveTime() : 11.0f); }

scan::Line lineFrom(const AssetSheet& sheet, const std::vector<int>& notches, const Vec3& at, float half)
{
    scan::Way way = scan::Pass;
    bool south = false;
    scan::wayOf(wordOf(sheet, notches, "mode", "pass"), way);
    scan::sideOf(wordOf(sheet, notches, "direction", "east"), south);
    return scan::lineOf(way, south, wholeLevel(), usual(sheet, notches), paceOf(sheet, notches), at.x, at.z, half);
}

// A line that goes slower has its marks for longer, as if all of it had been slowed down.
float staysOf(const AssetSheet* sheet, const std::vector<int>& notches)
{
    return (std::max)(1.0f, gameLogic->getSatelliteScanVisibleTime()) * (sheet ? (std::max)(1.0f, 100.0f / paceOf(*sheet, notches)) : 1.0f);
}

// How the radar looks for it: everybody on the level is in its circle, and the line says when he is found.
void readSheet(Scan& one, const AssetSheet* sheet, const std::vector<int>& notches)
{
    const auto line = [&one](const char* what, const std::string& value) { one.said.push_back(std::make_pair(std::string(what), value)); };
    line("radarSweepTime", std::to_string(one.line.takes));
    line("radarContactTime", std::to_string(staysOf(sheet, notches)));
    if (sheet && paceOf(*sheet, notches) > (sheet->lying >= 0.0f ? sheet->lying : 100.0f))
        line("radarDetectProne", "0");                      // so fast that whoever lies on the ground is missed
    const std::string says = sheet ? contactSound(*sheet) : std::string();
    if (!says.empty())
        line("radarSound", says);
    if (sheet)
        for (const std::pair<std::string, std::string>& said : sheet->radar)
            if (said.first != "radarSound" && said.first != "radarsound")
                one.said.push_back(said);
}

void setOut(Scan& one, float stays)
{
    const double whole = wholeLevel();
    world::radar::Mission mission;
    mission.team = one.team;
    mission.squad = one.squad > 0 ? one.squad : 0;
    mission.radius = static_cast<float>(0.75 * whole);      // to its corners
    mission.height = 1000.0f;
    mission.line = one.line;
    mission.until = WorldPref::getWorldTime() + one.line.takes + stays + 1.0;
    std::vector<std::pair<std::string, std::string> > lines(1, std::make_pair(std::string("radarShare"), std::string(one.squad == kAllSquads ? "team" : one.squad > 0 ? "squad" : "commander")));
    lines.insert(lines.end(), one.said.begin(), one.said.end());
    one.since = now();
    one.over = one.since + one.line.takes;
    one.until = one.over + stays;
    one.mission = world::radar::beginMission(mission, lines);
    s_scans.push_back(one);
    if (std::getenv("OPENBF2_MENU_TRACE"))
        std::fprintf(stderr, "Command scan: side %d, %s to the %s in %.1f s, marks for %.1f s, strip %.0f/%.0f half %.0f, for %s\n", one.team, one.mode.c_str(), one.line.south ? "south" : "east",
                     one.line.takes, stays, one.x, one.z, one.half, one.squad == kAllSquads ? "all" : one.squad > 0 ? ("squad " + std::to_string(one.squad)).c_str() : "the commander");
}

} // anonymous namespace

bool scanDiffers(const AssetSheet& sheet, const std::vector<int>& notches)
{
    return wordOf(sheet, notches, "mode", "pass") != "pass" || wordOf(sheet, notches, "direction", "east") != "east" || wordOf(sheet, notches, "share", "commander") != "commander"
        || std::fabs(paceOf(sheet, notches) - 100.0f) > 0.5f || (gameLogic && std::fabs(usual(sheet, notches) - gameLogic->getSatelliteScanActiveTime()) > 0.05f);
}

const char* scanMisses(const AssetSheet& sheet, const std::vector<int>& notches, bool hasPlace, int squad)
{
    return wordOf(sheet, notches, "mode", "pass") == "strip" && !hasPlace ? "place" : wordOf(sheet, notches, "share", "commander") == "squad" && squad <= 0 ? "nobody" : 0;
}

bool scanTellsHim(int player) { return world::radar::delivered(player); }

float scanTakes(const AssetSheet& sheet, const std::vector<int>& notches)
{
    return static_cast<float>(lineFrom(sheet, notches, Vec3{ 0.0f, 0.0f, 0.0f }, 0.0f).takes);
}

void beginScan(int team, const AssetSheet& sheet, const std::vector<int>& notches, const Vec3& at, int squad)
{
    if (!isTeam(team) || !gameLogic || !gameLogic->isServer())
        return;
    const std::string share = wordOf(sheet, notches, "share", "commander");
    Scan one;
    one.team = team;
    one.squad = share == "team" ? kAllSquads : share == "squad" || squad > 0 ? squad : 0;        // a squad that has asked for it is told in any case
    one.mode = wordOf(sheet, notches, "mode", "pass");
    if (one.mode == "strip")
    {
        one.x = at.x;
        one.z = at.z;
        one.half = valueOf(sheet, notches, "radius", 150.0f);
    }
    one.line = lineFrom(sheet, notches, at, one.half);
    if (!one.line.on)
        return;
    readSheet(one, &sheet, notches);
    setOut(one, staysOf(&sheet, notches));
}

void scanFor(int team, int squad)
{
    if (!isTeam(team) || squad <= 0 || !gameLogic || !gameLogic->isServer())
        return;
    for (const Scan& other : s_scans)
        if (other.team == team && !other.ofGame && now() - other.since < 0.5)
        {
            if (other.squad == squad || other.squad == kAllSquads)
                return;                     // it is told already
            Scan same = other;              // the same one for that squad as well
            same.squad = squad;
            same.ofGame = true;
            same.beam = BeamState();
            setOut(same, static_cast<float>(other.until - other.over));
            return;
        }
    Scan one;
    one.team = team;
    one.squad = squad;
    one.ofGame = true;
    one.mode = "pass";
    one.line = scan::lineOf(scan::Pass, false, wholeLevel(), gameLogic->getSatelliteScanActiveTime(), 100.0, 0.0, 0.0, 0.0);
    if (!one.line.on)
        return;
    readSheet(one, 0, std::vector<int>());
    setOut(one, staysOf(0, std::vector<int>()));
}

void followScans(double time)
{
    for (std::size_t i = 0; i < s_scans.size();)
    {
        if (time < s_scans[i].until && time >= s_scans[i].since)
        {
            ++i;
            continue;
        }
        if (s_scans[i].mission)
            world::radar::endMission(s_scans[i].mission);
        s_scans.erase(s_scans.begin() + i);
    }
}

void scansAnew()
{
    for (const Scan& one : s_scans)
        if (one.mission)
            world::radar::endMission(one.mission);
    s_scans.clear();
}

bool scanMeasured(int team)
{
    for (const Scan& one : s_scans)
        if (one.team == team && !one.ofGame)
            return true;
    return false;
}

void scanSees(int team, std::vector<Sighting>& all)
{
    std::vector<world::radar::Seen> seen;
    for (const Scan& one : s_scans)
        if (one.team == team && !one.ofGame && one.mission)
        {
            world::radar::missionSees(one.mission, seen);
            const std::list<world::IPlayer*>& enemies = world::playerManager->getPlayers(3 - team);
            for (std::list<world::IPlayer*>::const_iterator it = enemies.begin(); it != enemies.end(); ++it)
            {
                world::IObject* const body = (*it)->getIsAlive() && !(*it)->getIsManDown() ? (*it)->getVehicle() : 0;
                world::IObject* const root = body ? world::getRootParent(body) : 0;
                for (std::size_t i = 0; root && i < seen.size(); ++i)
                    if (seen[i].object == static_cast<unsigned int>(root->getObjectId()))
                    {
                        Sighting mark;
                        mark.player = (*it)->getId();
                        mark.at = Vec3{ seen[i].at.x, seen[i].at.y, seen[i].at.z };
                        mark.soldier = seen[i].soldier;
                        mark.wide = true;
                        all.push_back(mark);
                        break;
                    }
            }
        }
}

void tellScans(world::IPlayer& player, State& state)
{
    const double time = now();
    for (Scan& one : s_scans)
    {
        const bool chief = player.getIsCommander(), told = one.squad == kAllSquads || (one.squad > 0 && player.getSquadId() == one.squad);
        if (one.team != player.getTeam() || time >= one.over || (chief ? one.ofGame : !told))
            continue;
        unsigned int tick = 0;
        double period = 0.0;
        if (!one.beam.period && world::radar::missionBeam(one.mission, tick, period))
        {
            one.beam.id = kScanZone;
            one.beam.tick = static_cast<int>(tick);
            one.beam.period = static_cast<int>(period * 1000.0 + 0.5);
        }
        if (one.beam.period <= 0)
            continue;
        ZoneState it;
        it.id = kScanZone;
        it.effect = "scan";
        it.mode = one.mode;
        it.heading = one.line.south ? 180 : 90;
        it.x = static_cast<int>(std::floor(one.x + 0.5f));
        it.z = static_cast<int>(std::floor(one.z + 0.5f));
        it.radius = (std::max)(1, static_cast<int>(one.half + 0.5f));       // a zone without one is none
        it.left = (std::max)(1, static_cast<int>(std::ceil(one.over - time)));
        state.zones.push_back(it);
        state.beams.push_back(one.beam);
        break;                              // one of them at a time
    }
}

} // namespace command
} // namespace hfe
} // namespace dice
