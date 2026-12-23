// [CHOSEN, not recovered] See PlanEngine.h.
#include "PlanEngine.h"

#include "../../Core/IBase.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../Command/CommandLink.h"
#include "../Command/CommandServer.h"
#if !DEDICATED
#include "../GameClient/GameClient.h"
#endif
#include "../GameLogic/SquadManager/ISquadManager.h"
#include "../GameLogic/SquadManager/SquadOrder.h"
#include "../GameServer/GameServer.h"
#include "../IGame.h"
#include "../IGameLogic.h"
#include "../Objects/IControlPoint.h"
#include "../Objects/IObject.h"
#include "../Objects/IPlayer.h"
#include "../Pages/PagesEngine.h"
#include "../../Physics/HeightmapCluster.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace dice {
namespace hfe {

extern IGame*      game;
extern IGameLogic* gameLogic;
extern IBase*      squadManager;
namespace world { extern IBase* heightmapCluster; }

namespace plan {

namespace {

const float  kHalf = 8192.0f;               // metres: no level reaches further from its middle
const double kLook = 0.2, kTell = 0.5;      // seconds between two looks at the match, and between two at what everybody may know
const float  kFlagNear = 45.0f;             // an arrow that ends at a flag is an attack on it
const double kAgain = 1.0;                  // between two words of one player

struct Side
{
    Runner runner;
    double since = 0.0;                     // when the step began
    bool   signal = false, wrong = false;
};

struct Server
{
    bool   on = true;
    Side   sides[3];
    double looked = 0.0, told = 0.0;
    std::map<int, std::string> said;        // to each player: what he knows
    std::map<int, double> heard;            // from each player
} s;

Shown s_shown;

double clock() { return g_system ? g_system->getWallClockTime() : 0.0; }
bool   hosts() { return gameLogic && gameLogic->isServer() && world::playerManager; }
ISquadManager* squads() { return static_cast<ISquadManager*>(squadManager); }
GameServer* serverOf() { return game ? static_cast<GameServer*>(static_cast<IGameServer*>(game->queryInterface(IID_IGameServer))) : 0; }
bool tells()
{
    static const bool s_tells = std::getenv("OPENBF2_MENU_TRACE") != 0;
    return s_tells;
}

bool isLocal(int player)
{
#if !DEDICATED
    world::IPlayer* const self = world::playerManager->getLocalHumanPlayer();
    return self && self->getId() == player;
#else
    (void)player;
    return false;
#endif
}

float flat(const Vec3& a, float x, float z) { return std::sqrt((a.x - x) * (a.x - x) + (a.z - z) * (a.z - z)); }

// What a player may know: "state <step> <seconds>", then the plan, or the one step of it that is on.
std::string dueTo(const world::IPlayer& player)
{
    const int team = player.getTeam();
    std::ostringstream out;
    out << "plans 1\n";
    if (team != 1 && team != 2)
        return out.str();
    const Side& side = s.sides[team];
    const int step = side.runner.step();
    const bool whole = player.getIsCommander() || player.getIsSquadLeader();
    if (!side.runner.there() || (!whole && step < 0))
        return out.str();
    Plan plan = side.runner.plan();
    if (!whole)
    {
        plan.steps = std::vector<Step>(1, plan.steps[step]);
        plan.instead = -1;
    }
    out << "state " << (whole ? step : 0) << ' ' << (whole ? 1 : 0) << '\n' << write(plan);
    return out.str();
}

void hear(const std::string& text, double since)
{
    std::istringstream in(text);
    std::string line, word;
    if (!std::getline(in, line) || line.compare(0, 6, "plans ") != 0)
        return;
    Shown now;
    now.served = true;
    now.number = s_shown.number + 1;
    if (std::getline(in, line))
    {
        std::istringstream words(line);
        int whole = 0;
        words >> word >> now.step >> whole;
        now.whole = whole != 0;
        std::string rest, each;
        while (std::getline(in, each))
            rest += each + "\n";
        if (word != "state" || !read(rest, now.plan) || now.step >= static_cast<int>(now.plan.steps.size()))
        {
            now.step = -1;
            now.plan = Plan();
        }
    }
    now.since = since;
    if (now.step == s_shown.step && now.whole == s_shown.whole && write(now.plan) == write(s_shown.plan))
        now.since = s_shown.since;
    s_shown = now;
}

void tellAll(double now)
{
    s.told = now;
    GameServer* const server = serverOf();
    for (world::IPlayer* const player : world::playerManager->getPlayers())
    {
        if (!player || player->getIsAIPlayer())
            continue;
        const int id = player->getId();
        const std::string due = dueTo(*player);
        std::string& said = s.said[id];
        if (due == said)
            continue;
        if (isLocal(id))
            hear(due, now);
        else if (server && server->getClient(id) && server->knowsKits(id))
            server->sendDataBlock(id, kBlock, due.data(), static_cast<unsigned int>(due.size()), true);
        else
            continue;                       // a client of the original game: it gets the orders, and nothing that it does not know
        said = due;
    }
}

void order(int team, int squad, const Part& part)
{
    static_assert(sizeof(SquadOrder) >= 36, "the order of the game");
    const Point& goal = part.goal();
    SquadOrder one;
    std::memset(static_cast<void*>(&one), 0, sizeof one);
    one.orderId = part.tool == Position || part.tool == Watch ? 6 : 4;          // to defend, to go there
    one.points[0] = Vec3{ goal.x, 0.0f, goal.z };
    const std::map<unsigned int, world::IObject*>* const points = gameLogic->getControlPointMap();
    float nearest = kFlagNear;
    for (const auto& each : points ? *points : std::map<unsigned int, world::IObject*>())
    {
        world::IControlPoint* const flag = each.second ? static_cast<world::IControlPoint*>(each.second->queryInterface(world::IID_IControlPoint)) : 0;
        const float away = flag ? flat(each.second->getAbsolutePosition(), goal.x, goal.z) : nearest;
        if (away >= nearest)
            continue;
        nearest = away;
        one.points[0] = each.second->getAbsolutePosition();
        if (part.tool == Arrow)
            one.orderId = flag->getTeam() == team ? 6 : 5;                      // to attack, or to help hold it
    }
    if (nearest == kFlagNear)
        if (world::IHeightmapCluster* const ground = static_cast<world::IHeightmapCluster*>(world::heightmapCluster))
            one.points[0].y = static_cast<float>(ground->getHeightInWorldCoords(goal.x, goal.z));
    squads()->issueCommanderOrder(team, squad, one, false);
}

void begins(int team, const Step& step)
{
    static const int kAssetOf[kTools] = { -1, -1, -1, -1, command::AssetArtillery, command::AssetCrate, command::AssetDrone, command::AssetVehicle };
    for (const Part& part : step.parts)
    {
        const Point& goal = part.goal();
        if (kAssetOf[part.tool] >= 0)       // when it is not ready the step goes on without it
        {
            const char* const why = command::desk()->useAsset(team, kAssetOf[part.tool], Vec3{ goal.x, 0.0f, goal.z });
            if (why && squads()->getCommander(team) >= 0)
                command::desk()->refuse(squads()->getCommander(team), "plan", why);
            if (tells())
                std::fprintf(stderr, "Plan: %s of side %d at %.0f/%.0f: %s\n", toolName(part.tool), team, goal.x, goal.z, why ? why : "on its way"), std::fflush(stderr);
            continue;
        }
        for (int squad = part.squad ? part.squad : 1; squad <= (part.squad ? part.squad : kSquads); ++squad)
            if (world::playerManager->getNrOfPlayersInSquad(team, squad) > 0)
                order(team, squad, part);
    }
}

Field fieldOf(int team, double now)
{
    Field field;
    field.time = now;
    field.team = team;
    field.signal = s.sides[team].signal;
    const std::map<unsigned int, world::IObject*>* const points = gameLogic->getControlPointMap();
    for (const auto& each : points ? *points : std::map<unsigned int, world::IObject*>())
        if (world::IControlPoint* const flag = each.second ? static_cast<world::IControlPoint*>(each.second->queryInterface(world::IID_IControlPoint)) : 0)
            field.flags[static_cast<int>(each.first)] = flag->getTeam();
    for (int squad = 1; squad <= kSquads; ++squad)
    {
        world::IPlayer* const leader = world::playerManager->getPlayerFromId(squads()->getSquadLeader(team, squad));
        world::IObject* const body = leader && leader->getIsAlive() && !leader->getIsManDown() ? leader->getVehicle() : 0;
        if (!body)
            continue;
        field.squads[squad].there = true;
        field.squads[squad].at.x = body->getAbsolutePosition().x;
        field.squads[squad].at.z = body->getAbsolutePosition().z;
    }
    std::vector<command::Sighting> seen;
    command::desk()->sightings(team, seen);
    for (const command::Sighting& one : seen)
    {
        Point at;
        at.x = one.at.x;
        at.z = one.at.z;
        field.spotted.push_back(at);
    }
    return field;
}

// What the commander says: "begin", "signal", "wrong" or "stop", and after "begin" the plan.
void word(world::IPlayer& player, const std::string& text)
{
    const int team = player.getTeam();
    if ((team != 1 && team != 2) || !player.getIsCommander() || !squads() || squads()->getCommander(team) != player.getId())
        return;
    const double now = clock();
    double& last = s.heard[player.getId()];
    if (now - last < kAgain && now >= last && last > 0.0)
        return;
    last = now;
    Side& side = s.sides[team];
    const std::string what = text.substr(0, text.find('\n'));
    if (what == "begin")
    {
        Plan plan;
        std::string why;
        if (!s.on || text.size() > kBytes || !read(text.substr(what.size() + 1 <= text.size() ? what.size() + 1 : text.size()), plan) || !fits(plan, kHalf, why))
        {
            command::desk()->refuse(player.getId(), "plan", "place");
            return;
        }
        side.runner.begin(plan);
        side.signal = true;
    }
    else if (what == "signal")
        side.signal = true;
    else if (what == "wrong")
        side.wrong = true;
    else if (what == "stop")
        side.runner.stop();
    s.looked = s.told = 0.0;
    if (tells())
        std::fprintf(stderr, "Plan: side %d says %s\n", team, what.c_str()), std::fflush(stderr);
}

} // anonymous namespace

bool isOn() { return s.on; }
void setOn(bool on)
{
    s.on = on;
    for (Side& side : s.sides)
        if (!on)
            side.runner.stop();
}

void step()
{
    if (!hosts() || !squads() || !pages::feature("battlePlan"))
        return;
    const double now = clock();
    if (now - s.looked >= kLook || now < s.looked)
    {
        s.looked = now;
        for (int team = 1; team <= 2; ++team)
        {
            Side& side = s.sides[team];
            if (!side.runner.there())
            {
                side.signal = side.wrong = false;
                continue;
            }
            const Field field = fieldOf(team, now);
            const bool other = side.wrong && side.runner.fails(field);
            const int next = other ? side.runner.step() : side.runner.look(field);
            side.signal = side.wrong = false;
            if (next < 0)
                continue;
            side.since = now;
            if (tells())
                std::fprintf(stderr, "Plan: step %d of side %d begins\n", next + 1, team), std::fflush(stderr);
            begins(team, side.runner.plan().steps[next]);
            s.told = 0.0;
        }
    }
    if (now - s.told >= kTell || now < s.told)
        tellAll(now);
}

void received(int connection, const unsigned char* data, unsigned int size)
{
    world::IPlayer* const player = hosts() && data ? world::playerManager->getPlayerFromId(connection) : 0;
    if (player && size <= kBytes + 16)
        word(*player, std::string(reinterpret_cast<const char*>(data), size));
}

void roundBegins()
{
    for (Side& side : s.sides)
        side = Side();
    s.looked = s.told = 0.0;
}

const Shown& shown() { return s_shown; }

void shownReceived(const unsigned char* data, unsigned int size)
{
    if (data && size <= 2 * kBytes)
        hear(std::string(reinterpret_cast<const char*>(data), size), clock());
}

void leaves()
{
    const unsigned int number = s_shown.number + 1;
    s_shown = Shown();
    s_shown.number = number;
    s.said.clear();
    s.heard.clear();
}

void send(Word what, const Plan* plan)
{
#if !DEDICATED
    static const char* const kWords[] = { "begin", "signal", "wrong", "stop" };
    const std::string text = std::string(kWords[what]) + "\n" + (plan ? write(*plan) : std::string());
    world::IPlayer* const self = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    if (!self || !s_shown.served)
        return;
    if (hosts())
        word(*self, text);
    else if (game)
        static_cast<GameClient*>(game)->sendBlock(kBlock, text.data(), static_cast<int>(text.size()));
#else
    (void)what;
    (void)plan;
#endif
}

} // namespace plan
} // namespace hfe
} // namespace dice
