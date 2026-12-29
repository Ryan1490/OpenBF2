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
#include "../Functions/FunctionEngine.h"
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
    Chain  chains[kSquads + 1];             // what each squad does after what it does now
};

struct Server
{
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
    out << "plans 1";
    if (team == 1 || team == 2)
        if (player.getIsCommander() || player.getIsSquadLeader())
            for (int squad = 1; squad <= kSquads; ++squad)
                for (const Next& next : s.sides[team].chains[squad].waiting())
                    out << ' ' << squad << ',' << static_cast<int>(next.part.tool) << ',' << static_cast<int>(next.part.goal().x) << ',' << static_cast<int>(next.part.goal().z);
    out << '\n';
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
    std::istringstream chained(line.substr(6));
    chained >> word;                        // the version
    for (std::string one; chained >> one && now.then.size() < kSquads * kChain;)
    {
        std::replace(one.begin(), one.end(), ',', ' ');
        std::istringstream each(one);
        Part part;
        int tool = 0;
        Point goal;
        if (each >> part.squad >> tool >> goal.x >> goal.z && part.squad > 0 && part.squad <= kSquads && (tool == Arrow || tool == Position))
        {
            part.tool = static_cast<Tool>(tool);
            part.path.assign(1, goal);
            now.then.push_back(part);
        }
    }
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

// The control point that an order to that place is about, and where it stands; -1: none is near.
int flagAt(const Point& goal, Vec3& at, int& owner)
{
    int number = -1;
    float nearest = kFlagNear;
    const std::map<unsigned int, world::IObject*>* const points = gameLogic->getControlPointMap();
    for (const auto& each : points ? *points : std::map<unsigned int, world::IObject*>())
    {
        world::IControlPoint* const flag = each.second ? static_cast<world::IControlPoint*>(each.second->queryInterface(world::IID_IControlPoint)) : 0;
        const float away = flag ? flat(each.second->getAbsolutePosition(), goal.x, goal.z) : nearest;
        if (away >= nearest)
            continue;
        nearest = away;
        number = static_cast<int>(each.first);
        at = each.second->getAbsolutePosition();
        owner = flag->getTeam();
    }
    return number;
}

void order(int team, int squad, const Part& part)
{
    static_assert(sizeof(SquadOrder) >= 36, "the order of the game");
    const Point& goal = part.goal();
    SquadOrder one;
    std::memset(static_cast<void*>(&one), 0, sizeof one);
    one.orderId = part.tool == Position || part.tool == Watch ? 6 : 4;          // to defend, to go there
    one.points[0] = Vec3{ goal.x, 0.0f, goal.z };
    int owner = 0;
    if (flagAt(goal, one.points[0], owner) >= 0)
    {
        if (part.tool == Arrow)
            one.orderId = owner == team ? 6 : 5;            // to attack, or to help hold it
    }
    else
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
        command::SquadOrders lies;
        command::desk()->ordersOf(team, squad, lies);
        field.squads[squad].told = lies.byCommander;
        field.squads[squad].to.x = lies.commanderPlace.x;
        field.squads[squad].to.z = lies.commanderPlace.z;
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

// "then <squad> <tool> <x> <z> [<tool> <x> <z>]": an order for after the one that lies there, which is the second one; "then <squad>": nothing any more.
void chains(int team, const std::string& text)
{
    std::istringstream in(text);
    std::string what;
    Part next, lies;
    int tool = -1, before = -1;
    Point goal, at;
    in >> what >> next.squad;
    if (!in || next.squad < 1 || next.squad > kSquads)
        return;
    Chain& chain = s.sides[team].chains[next.squad];
    if (!(in >> tool >> goal.x >> goal.z))
    {
        chain.clear();
        return;
    }
    const auto good = [](int kind, const Point& place) {
        return (kind == Arrow || kind == Position) && std::fabs(place.x) <= kHalf && std::fabs(place.z) <= kHalf;       // NaN is refused by this, too
    };
    if (!good(tool, goal) || world::playerManager->getNrOfPlayersInSquad(team, next.squad) < 1)
        return;
    Vec3 pole;
    int owner = 0;
    Next one;
    one.part = next;
    one.part.tool = static_cast<Tool>(tool);
    one.part.path.assign(1, goal);
    one.flag = flagAt(goal, pole, owner);
    if (!chain.on() && in >> before >> at.x >> at.z && good(before, at))
    {
        Next now;
        now.part.squad = next.squad;
        now.part.tool = static_cast<Tool>(before);
        now.part.path.assign(1, at);
        now.flag = flagAt(at, pole, owner);
        chain.begins(now);
    }
    if (chain.on())
        chain.adds(one);
    else
    {
        chain.begins(one);
        order(team, next.squad, one.part);
    }
}

// What the commander says: "begin", "signal", "wrong" or "stop", and after "begin" the plan.
void word(world::IPlayer& player, const std::string& text)
{
    const int team = player.getTeam();
    if ((team != 1 && team != 2) || !player.getIsCommander() || !squads() || squads()->getCommander(team) != player.getId())
        return;
    const double now = clock();
    if (text.compare(0, 5, "then ") == 0)
    {
        if (isOn() && text.size() < 200)
            chains(team, text);
        s.looked = s.told = 0.0;
        return;
    }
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
        if (!isOn() || text.size() > kBytes || !read(text.substr(what.size() + 1 <= text.size() ? what.size() + 1 : text.size()), plan) || !fits(plan, kHalf, why))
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

bool isOn() { return functions::on(functions::CommandPlans); }

void step()
{
    if (!hosts() || !squads())
        return;
    if (!isOn())
    {
        for (Side& side : s.sides)
            side.runner.stop();
        return;
    }
    const double now = clock();
    if (now - s.looked >= kLook || now < s.looked)
    {
        s.looked = now;
        for (int team = 1; team <= 2; ++team)
        {
            Side& side = s.sides[team];
            const bool chained = std::any_of(side.chains + 1, side.chains + kSquads + 1, [](const Chain& chain) { return !chain.waiting().empty(); });
            if (!side.runner.there() && !chained)
            {
                side.signal = side.wrong = false;
                continue;
            }
            const Field field = fieldOf(team, now);
            for (int squad = 1; squad <= kSquads && chained; ++squad)
            {
                Chain& chain = side.chains[squad];
                if (world::playerManager->getNrOfPlayersInSquad(team, squad) < 1)
                    chain.clear();
                else if (const Next* const next = chain.look(field, squad))
                {
                    order(team, squad, next->part);
                    s.told = 0.0;
                    if (tells())
                        std::fprintf(stderr, "Plan: squad %d of side %d goes on to %.0f/%.0f\n", squad, team, next->part.goal().x, next->part.goal().z), std::fflush(stderr);
                }
            }
            if (!side.runner.there())
            {
                side.signal = side.wrong = false;
                continue;
            }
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

#if !DEDICATED
static void says(const std::string& text)
{
    world::IPlayer* const self = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    if (!self || !s_shown.served)
        return;
    if (hosts())
        word(*self, text);
    else if (game)
        static_cast<GameClient*>(game)->sendBlock(kBlock, text.data(), static_cast<int>(text.size()));
}
#endif

void then(const Part& next, const Part* now)
{
#if !DEDICATED
    std::ostringstream out;
    out << "then " << next.squad << ' ' << static_cast<int>(next.tool) << ' ' << next.goal().x << ' ' << next.goal().z;
    if (now)
        out << ' ' << static_cast<int>(now->tool) << ' ' << now->goal().x << ' ' << now->goal().z;
    says(out.str());
#else
    (void)next;
    (void)now;
#endif
}

void thenNothing(int squad)
{
#if !DEDICATED
    for (const Part& part : s_shown.then)
        if (part.squad == squad)
        {
            says("then " + std::to_string(squad));
            return;
        }
#else
    (void)squad;
#endif
}

void send(Word what, const Plan* plan)
{
#if !DEDICATED
    static const char* const kWords[] = { "begin", "signal", "wrong", "stop" };
    says(std::string(kWords[what]) + "\n" + (plan ? write(*plan) : std::string()));
#else
    (void)what;
    (void)plan;
#endif
}

} // namespace plan
} // namespace hfe
} // namespace dice
