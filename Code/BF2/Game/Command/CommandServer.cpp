// [CHOSEN, not recovered] docs/bot-commander.md. See CommandServer.h.

#include "CommandServer.h"
#include "PostFlags.h"

#include "AssetEngine.h"
#include "CommandEngine.h"
#include "DropVehicles.h"
#include "Flights.h"
#include "Landings.h"
#include "Scans.h"
#include "Ships.h"
#include "../Common/DataBlockManager.h"
#include "../Common/IClientConnection.h"
#include "../Functions/FunctionEngine.h"
#include "../GameLogic/CombatArea.h"
#include "../GameLogic/CombatAreaManager.h"
#include "../GameLogic/SquadManager/ISquadManager.h"
#include "../GameLogic/SquadManager/Squad.h"
#include "../GameLogic/SquadManager/SquadManager.h"
#include "../GameLogic/SquadManager/SquadOrder.h"
#include "../GameLogic/SquadManager/Team.h"
#include "../GameServer/GameServer.h"
#include "../GameServer/ServerSettings.h"
#include "../IGame.h"
#include "../IGameLogic.h"
#include "../MatchRulesEngine.h"
#include "../Main/Game.h"
#include "../Objects/Game/ArtilleryHandler.h"
#include "../Objects/Game/CommanderToolsManager.h"
#include "../Objects/Game/RemoteControlledObject.h"
#include "../Objects/Game/SupplyDropManager.h"
#include "../Objects/GameLogicComp/IArmorGLComp.h"
#include "../Objects/ControlPointTemplate.h"
#include "../Objects/IControlPoint.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/PlayerControlObjectTemplate.h"
#include "../Objects/RemoteControlledObjectTemplate.h"
#include "../../Core/Ids.h"
#include "../../Core/StringUtil.h"
#include "../../Core/System.h"
#include "../../IO/Network/NetworkManager.h"
#include "../../Physics/HeightmapCluster.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <list>
#include <map>

namespace dice {
namespace hfe {

extern IBase* squadManager;
namespace world { extern IBase* heightmapCluster; }

namespace command {

namespace {

const int kTeams = 2, kHost = 255;
const float kDropEvery = 59.900002f;        // seconds, of crates and of vehicles (SupplyDropManager, CommanderToolsManager)
const double kSends = 0.5;                  // seconds between two states to the same player

const float kTurnsBack = 20.0f;             // seconds until another landing, when there were enemies where the last one was wanted

struct Side
{
    bool had[kPosts];                       // it stood there at some time in this round
    std::set<int> others;                   // likewise of what the mod has given a post of its own: postNamed
    int vehicles;                           // that have been dropped, and when the last one was
    double vehicleAt;
    double droneUntil, scanUntil;           // when they are ready again, as far as time goes
    bool droneUp, scanUp;
    // the player at the post
    int player;
    double gesture;
    int holds;                              // the asset that he has in his hand, -1: none; heldUntil: his page says it again and again
    double heldUntil;
    bool ordered[10];
    SquadOrder orders[10];
    // how far he is from what stands of his
    ReachWatch watch;
    Reach reach;
    int reaching;                           // whose time runs
    bool close;                             // one stands, and the nearest is there:
    Vec3 closest;
    Side() { reset(); }
    void reset()
    {
        for (int i = 0; i < kPosts; ++i)
            had[i] = false;
        others.clear();
        for (int i = 0; i < 10; ++i)
            ordered[i] = false;
        vehicles = 0;
        droneUntil = scanUntil = gesture = heldUntil = -1.0e9;
        holds = -1;
        vehicleAt = 0.0;                    // as CommanderToolsManager: none in the first minute of the server
        droneUp = scanUp = false;
        player = -1;
        watch.clear();
        reach = AtPost;
        reaching = -1;
        close = false;
        closest.x = closest.y = closest.z = 0.0f;
    }
};

struct Reader                               // a player who can read what we send
{
    bool answers = false, told = false;     // he has spoken; he has got the first word
    bool book = false;                      // and has been told what the mod has written of the assets
    unsigned int rides = 0;                 // drops::stamp() of the vehicles that he has been told, and of which side; 0: none yet
    int  ridesOf = 0;
    int  stamp = 0;                         // of what he has been told: his side has other guns than the other one, or one more than before
    double sent = -1.0e9;
    std::string last;
    Allowance allowance;
    std::vector<Refusal> refusals;
};

bool s_serves = false, s_anew = true;       // the AI speaks; another round has begun
double s_last = 0.0, s_told = 0.0, s_followed = -1.0e9, s_reached = -1.0e9;
ReachRule s_reach;                                  // openbf2.command.range, linkRange
Side s_sides[kTeams];
std::map<int, Reader> s_readers;
std::deque<PlayerOrder> s_orders;
std::deque<Pointed> s_points;
std::set<int> s_kept;
std::map<int, std::string> s_wishes[kTeams];        // by squad: the vehicle that its leader would like
std::map<int, std::vector<int>> s_sets[kTeams];     // by squad * 100 + asset: its dials, as its leader would like to have it
// docs/squads.md, "What he asks for". What squads want of a commander who is a player, as far as the game itself has no request for it. A bot has a list of his own.
struct Want { int squad = 0, asset = 0; Vec3 at; double since = 0.0; };
std::vector<Want> s_wants[kTeams];
const double kWants = 60.0;                         // seconds: then nobody waits for it any more
TeamState s_states[kTeams];

ISquadManager* squads() { return static_cast<ISquadManager*>(squadManager); }
double now() { return g_system ? g_system->getExactTime() : 0.0; }
bool isTeam(int team) { return team == 1 || team == 2; }
world::IPlayer* playerOf(int id) { return id < 0 || !world::playerManager ? 0 : world::playerManager->getPlayerFromId(id); }

// docs/squads.md, "An order for one of them". What a leader has told one of his players alone; what he tells a bot is for the bots to know.
struct Personal { int leader = -1, team = 0, squad = 0, job = JobNone; Vec3 at = {0.0f, 0.0f, 0.0f}; double since = 0.0, there = -1.0; };
std::map<int, Personal> s_personal;

// It ends with the squad or the leader that it is of, five minutes later, or a moment after he has got where he was only to go.
void agePersonal(double time)
{
    for (std::map<int, Personal>::iterator it = s_personal.begin(); it != s_personal.end();)
    {
        Personal& one = it->second;
        world::IPlayer* const man = playerOf(it->first);
        world::IPlayer* const leader = playerOf(one.leader);
        bool over = !man || !leader || man->getTeam() != one.team || man->getSquadId() != one.squad || leader->getSquadId() != one.squad || leader->getTeam() != one.team
                 || !leader->getIsSquadLeader() || time - one.since > 300.0 || time < one.since;
        world::IObject* const body = !over && one.job == JobMove && man->getIsAlive() ? man->getVehicle() : 0;
        if (body)
        {
            const Vec3 at = body->getAbsolutePosition();
            if (std::hypot(at.x - one.at.x, at.z - one.at.z) > 20.0f)
                one.there = -1.0;
            else if (one.there < 0.0)
                one.there = time;
            over = one.there >= 0.0 && time - one.there > 4.0;
        }
        if (over)
            s_personal.erase(it++);
        else
            ++it;
    }
}

const char* tellAlone(world::IPlayer& leader, world::IPlayer& man, const Order& order)
{
    const int job = order.kind == OrderToBot ? order.job : order.stance == StanceFollow || order.stance == StanceRegroup ? static_cast<int>(JobFollow)
                  : order.stance == StanceHold ? static_cast<int>(JobHold) : static_cast<int>(JobNone);
    if (job == JobNone)
    {
        s_personal.erase(man.getId());
        return 0;
    }
    Personal one;
    one.leader = leader.getId();
    one.team = man.getTeam();
    one.squad = man.getSquadId();
    one.job = job;
    one.since = now();
    if (order.hasPlace)
        one.at = Vec3{order.x, order.y, order.z};
    else if (job == JobHold && man.getIsAlive() && man.getVehicle())
        one.at = man.getVehicle()->getAbsolutePosition();
    else if (job != JobFollow)
        return "place";
    s_personal[man.getId()] = one;
    return 0;
}
bool isPlayer(world::IPlayer* player) { return player && !player->getIsAIPlayer(); }
GameServer* server()
{
    return game ? static_cast<GameServer*>(static_cast<IGameServer*>(game->queryInterface(IID_IGameServer))) : 0;
}

world::IArmorGLComp* armourOf(world::IObject* object)
{
    world::IObject* const root = object ? world::getRootParent(object) : 0;
    return root ? static_cast<world::IArmorGLComp*>(root->getArmorComponent()) : 0;
}

typedef std::map<unsigned int, world::IObject*> Remotes;
const Remotes* remotes() { return gameLogic ? static_cast<const Remotes*>(gameLogic->getRemoteControlledObjectMap()) : 0; }

// 1 guns, 2 satellite, 3 UAV: RemoteControlledObjectTemplate::rcType.
int postOf(world::IObject* object)
{
    const int type = static_cast<const world::RemoteControlledObjectTemplate*>(object->getTemplate())->getRcType();
    return type == 1 ? PostGuns : type == 2 ? PostSatellite : type == 3 ? PostUav : -1;
}

// The templates that assets of the mod hang on, besides those of the three types of the game: post kPosts is the first of them.
std::vector<std::string> s_names;

// "satellite", "uav", "guns", else a template that something on the level carries; -1: nothing is needed.
int postNamed(const std::string& name)
{
    if (name.empty())
        return -1;
    const int known = numberOf(postName, kPosts, name);
    if (known >= 0)
        return known;
    for (std::size_t i = 0; i < s_names.size(); ++i)
        if (compareIgnoreCase(s_names[i], name) == 0)
            return kPosts + static_cast<int>(i);
    s_names.push_back(name);
    return kPosts + static_cast<int>(s_names.size()) - 1;
}

bool isPost(world::IObject* object, int post)
{
    return post < kPosts ? postOf(object) == post : compareIgnoreCase(object->getTemplate()->getName(), s_names[post - kPosts]) == 0;
}

bool isAnyPost(world::IObject* object)
{
    bool any = postOf(object) >= 0;
    for (std::size_t i = 0; !any && i < s_names.size(); ++i)
        any = isPost(object, kPosts + static_cast<int>(i));
    return any;
}

void lookAtPosts()
{
    const Remotes* const all = remotes();
    for (Remotes::const_iterator it = all ? all->begin() : Remotes::const_iterator(); all && it != all->end(); ++it)
    {
        const int post = postOf(it->second), team = static_cast<world::RemoteControlledObject*>(it->second)->getTeam();
        if (post >= 0 && isTeam(team))
            s_sides[team - 1].had[post] = true;
        for (std::size_t i = 0; isTeam(team) && i < s_names.size(); ++i)
            if (isPost(it->second, kPosts + static_cast<int>(i)))
                s_sides[team - 1].others.insert(kPosts + static_cast<int>(i));
    }
}

bool stands(int team, int post)
{
    const Remotes* const all = remotes();
    for (Remotes::const_iterator it = all ? all->begin() : Remotes::const_iterator(); all && it != all->end(); ++it)
    {
        if (!isPost(it->second, post) || static_cast<world::RemoteControlledObject*>(it->second)->getTeam() != team || !postServes(*it->second))
            continue;
        world::IArmorGLComp* const armour = armourOf(it->second);
        if (!armour || (!armour->isDestroyed() && armour->getHitPoints() > 0.0f))
            return true;
    }
    return false;
}

// What is still up of it stands at a flag that the side has lost (PostFlags.h).
bool isCut(int team, int post)
{
    const Remotes* const all = remotes();
    for (Remotes::const_iterator it = all ? all->begin() : Remotes::const_iterator(); all && it != all->end(); ++it)
    {
        if (!isPost(it->second, post) || static_cast<world::RemoteControlledObject*>(it->second)->getTeam() != team || postServes(*it->second))
            continue;
        world::IArmorGLComp* const armour = armourOf(it->second);
        if (!armour || (!armour->isDestroyed() && armour->getHitPoints() > 0.0f))
            return true;
    }
    return false;
}

// A bot at the post, or nobody: as if somebody stood beside what is still there.
void followReach(double time)
{
    const float post = static_cast<float>(functions::number(functions::CommandRange)), link = static_cast<float>(functions::number(functions::CommandLinkRange));
    if (post == s_reach.post && link == s_reach.link && time - s_reached < 0.5 && time >= s_reached)
        return;
    s_reach.post = post;
    s_reach.link = link;
    s_reached = time;
    const Remotes* const all = remotes();
    for (int team = 1; team <= kTeams; ++team)
    {
        Side& side = s_sides[team - 1];
        world::IPlayer* const commander = playerOf(squads()->getCommander(team));
        const bool person = isPlayer(commander);
        world::IObject* const body = person && commander->getIsAlive() && !commander->getIsManDown() ? commander->getVehicle() : 0;
        const Vec3 at = body ? world::getRootParent(body)->getAbsolutePosition() : side.closest;
        float metres = -1.0f;
        for (Remotes::const_iterator it = all ? all->begin() : Remotes::const_iterator(); s_reach.isOn() && all && it != all->end(); ++it)
        {
            if (!isAnyPost(it->second) || static_cast<world::RemoteControlledObject*>(it->second)->getTeam() != team || !postServes(*it->second))
                continue;
            world::IArmorGLComp* const armour = armourOf(it->second);
            if (armour && (armour->isDestroyed() || !(armour->getHitPoints() > 0.0f)))
                continue;
            const Vec3 stands = world::getRootParent(it->second)->getAbsolutePosition();
            const float away = std::sqrt((stands.x - at.x) * (stands.x - at.x) + (stands.z - at.z) * (stands.z - at.z));
            if (metres < 0.0f || away < metres)
            {
                metres = away;
                side.closest = stands;
            }
        }
        side.close = metres >= 0.0f;
        const int id = person ? commander->getId() : -1;
        if (id != side.reaching)
            side.watch.clear();
        side.reaching = id;
        const bool had = side.had[PostGuns] || side.had[PostSatellite] || side.had[PostUav];
        side.reach = side.watch.now(reachAt(s_reach, had, body || !person, person || metres < 0.0f ? metres : 0.0f), time);
    }
}

// Their timers do not say how much is left: that is counted from when they are seen to start.
void followTimers(int team, double time)
{
    const world::CommanderToolState* const tools =
        world::commanderToolsManager ? world::commanderToolsManager->getToolStateForTeam(team) : 0;
    if (!tools)
        return;
    Side& side = s_sides[team - 1];
    Vec3 at = {0.0f, 0.0f, 0.0f};
    const bool drone = tools->getUAVActive(&at), scan = tools->getScanActive();
    if (drone && !side.droneUp)
        side.droneUntil = time + waitOf(team, AssetDrone, gameLogic->getUAVActiveTime() + gameLogic->getUAVReloadTime());
    if (scan && !side.scanUp)
        side.scanUntil = time + waitOf(team, AssetScan, gameLogic->getSatelliteScanActiveTime() + gameLogic->getSatelliteScanReloadTime());
    side.droneUp = drone;
    side.scanUp = scan;
    if (tools->getDropVehicleCount() > side.vehicles)
        side.vehicleAt = time;
    side.vehicles = tools->getDropVehicleCount();
}

bool sameOrder(const SquadOrder& a, const SquadOrder& b)
{
    return a.orderId == b.orderId && a.targetNetId == b.targetNetId && std::fabs(a.points[0].x - b.points[0].x) < 0.01f
           && std::fabs(a.points[0].z - b.points[0].z) < 0.01f;
}

// Whether the player at the post does anything: an order that was not there, or his eyes on the map from above.
void followPlayer(int team, double time)
{
    Side& side = s_sides[team - 1];
    const int commander = squads()->getCommander(team);
    world::IPlayer* const player = playerOf(commander);
    if (commander != side.player)
    {
        side.player = commander;
        side.gesture = time;
    }
    if (!isPlayer(player))
        return;
    if (player->getOverheadCameraEnabled())
        side.gesture = time;
    for (int squad = 1; squad < 10; ++squad)
    {
        ISquadInfo* const info = squads()->getSquadInfo(team, squad);
        SquadOrder* const order = info ? info->getCommanderOrders() : 0;
        if (order && (!side.ordered[squad] || !sameOrder(*order, side.orders[squad])))
            side.gesture = time;
        side.ordered[squad] = order != 0;
        if (order)
            side.orders[squad] = *order;
    }
}

// A retail client never gets a block of ours: who has answered that of the kits (docs/kits.md) knows such things.
bool isOurs(int player) { return server() && server()->knowsKits(player); }

// His game shows what this server measures: it is this very program, or one that has answered here. radar::delivered says so only while something is measured already, and
// a scan would be refused for as long as no drone flies.
bool understands(int player)
{
    world::IPlayer* const here = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    const std::map<int, Reader>::const_iterator one = s_readers.find(player);
    return (here && here->getId() == player) || (one != s_readers.end() && one->second.answers);
}

void enqueue(int player, const std::string& text, unsigned int block = kStateBlock)
{
#if !DEDICATED
    if (player == kHost)
    {
        block == kBookBlock ? bookReceived(text) : block == drops::kRidesBlock ? drops::received(text) : received(text);       // the host reads it where it was written
        return;
    }
#endif
    GameServer* const host = server();
    IClientConnection* const connection = host ? host->getClient(player) : 0;
    if (connection && connection->getDataBlockManager())
        connection->getDataBlockManager()->enqueueDataBlock(block, text.data(), static_cast<int>(text.size()));
}

int inTens(float metres) { return static_cast<int>(metres / 10.0f + 0.5f) * 10; }

// The name of an asset between a client and the server.
std::string calledIn(int asset)
{
    return asset < kAssets ? std::string(assetName(asset)) : asset < static_cast<int>(book().all().size()) ? book().all()[asset].id : std::string();
}

State stateFor(world::IPlayer* player)
{
    State state;
    const int team = player->getTeam(), id = player->getId();
    if (!isTeam(team))
        return state;
    const TeamState& all = s_states[team - 1];
    const int commander = squads()->getCommander(team);
    const bool commands = commander == id, leads = player->getIsSquadLeader() && player->getSquadId() > 0;
    state.botCommands = commander >= 0 && !isPlayer(playerOf(commander));
    state.assist = s_serves ? all.assist : -1;
    const Side& own = s_sides[team - 1];
    if (commands && s_reach.isOn() && (own.had[PostGuns] || own.had[PostSatellite] || own.had[PostUav]))
    {
        state.reach.level = own.reach;
        state.reach.post = static_cast<int>(s_reach.post + 0.5f);
        state.reach.link = static_cast<int>(s_reach.touch() + 0.5f);
        state.reach.seconds = static_cast<int>(std::ceil(own.watch.left(now())));
        state.reach.stands = own.close;
        state.reach.x = static_cast<int>(std::floor(own.closest.x + 0.5f));
        state.reach.z = static_cast<int>(std::floor(own.closest.z + 0.5f));
    }
    for (std::map<int, Personal>::const_iterator it = s_personal.begin(); it != s_personal.end(); ++it)
        if (it->second.team == team && it->second.squad == player->getSquadId() && (it->first == id || it->second.leader == id))
        {
            PersonalState one;
            one.player = it->first;
            one.job = it->second.job;
            one.x = static_cast<int>(std::floor(it->second.at.x + 0.5f));
            one.z = static_cast<int>(std::floor(it->second.at.z + 0.5f));
            state.personal.push_back(one);
        }
    state.cameras = commands ? seesCameras(team) : squadSees(team);
    state.looks = !commands || functions::on(functions::CommandCameras);
    PostState posts[kPosts];
    const Remotes* const objects = remotes();
    for (int i = 0; i < kPosts; ++i)
    {
        posts[i].post = i;
        posts[i].health = 0;
    }
    float left[kPosts] = {0.0f, 0.0f, 0.0f}, most[kPosts] = {0.0f, 0.0f, 0.0f};
    for (Remotes::const_iterator it = objects ? objects->begin() : Remotes::const_iterator(); objects && it != objects->end(); ++it)
    {
        const int post = postOf(it->second);
        if (post < 0 || static_cast<world::RemoteControlledObject*>(it->second)->getTeam() != team)
            continue;
        world::IArmorGLComp* const armour = armourOf(it->second);
        const float health = armour ? std::max(armour->getHitPoints(), 0.0f) : 1.0f;
        left[post] += health;
        most[post] += armour ? armour->getMaxHitPoints() : 1.0f;
        ++posts[post].total;
        if (!postServes(*it->second))
        {
            ++posts[post].cut;
            if (posts[post].flag < 0)
                posts[post].flag = flagOfPost(*it->second);
            posts[post].back = std::max(posts[post].back, backOfPost(*it->second));
            continue;
        }
        posts[post].standing += !armour || (!armour->isDestroyed() && health > 0.0f) ? 1 : 0;
    }
    for (int i = 0; i < kPosts; ++i)
        if (s_sides[team - 1].had[i])
        {
            posts[i].health = most[i] > 0.0f ? static_cast<int>(std::ceil(left[i] / most[i] * 100.0f)) : 0;
            state.posts.push_back(posts[i]);
        }
    // A leader asks for them, and sees what is ready before he does: what a mod has added, of a commander who can use it.
    const std::map<int, Reader>::const_iterator chief = s_readers.find(commander);
    const bool added = commands || commander < 0 || state.botCommands || (chief != s_readers.end() && chief->second.answers);
    if (commands || leads)
    {
        for (int i = 0; i < kAssets; ++i)
        {
            AssetAnswer answer;
            desk()->assetOf(team, i, answer);
            if (std::string(answer.why) == "none")
                continue;
            TimerState timer;
            timer.asset = i;
            // The page counts down by itself: said again only when it starts, or is over.
            timer.left = answer.left > 0.0f ? static_cast<int>(std::ceil(answer.left)) : 0;
            timer.whole = static_cast<int>(answer.whole + 0.5f);
            state.timers.push_back(timer);
        }
        for (std::size_t i = 0; book().changes() && i < book().all().size(); ++i)
        {
            const AssetSheet& sheet = book().all()[i];
            if (i >= static_cast<std::size_t>(kAssets) && !added)
                break;
            AssetAnswer answer;
            desk()->assetOf(team, static_cast<int>(i), answer);
            if (std::string(answer.why) == "none")
                continue;
            OwnState one;
            one.asset = static_cast<int>(i);
            one.left = answer.left > 0.0f ? static_cast<int>(std::ceil(answer.left)) : 0;
            one.whole = static_cast<int>(answer.whole + 0.5f);
            one.charges = sheet.charges < 0.0f ? -1 : std::max(0, static_cast<int>(sheet.charges + 0.5f) - useOf(team, static_cast<int>(i)).used);
            one.why = answer.why;
            // Of vehicles only so many of a side may be there at once, those that have fallen before too: with one left of two, two that he asks for are one.
            const world::CommanderToolState* const fallen = i == AssetVehicle && world::commanderToolsManager && gameLogic ? world::commanderToolsManager->getToolStateForTeam(team) : 0;
            if (fallen && fallen->getDropVehicleCount() > 0)
            {
                const int rest = std::max(0, drops::most(team) - fallen->getDropVehicleCount());
                one.charges = one.charges < 0 ? rest : std::min(one.charges, rest);
            }
            state.owns.push_back(one);
        }
        for (std::map<int, std::string>::const_iterator it = s_wishes[team - 1].begin(); it != s_wishes[team - 1].end(); ++it)
        {
            WishState one;
            one.squad = it->first;
            one.vehicle = it->second;
            state.wishes.push_back(one);
        }
        for (std::map<int, std::vector<int>>::const_iterator it = s_sets[team - 1].begin(); commands && it != s_sets[team - 1].end(); ++it)
        {
            SetState one;
            one.squad = it->first / 100;
            one.what = calledIn(it->first % 100);
            one.notches = it->second;
            state.sets.push_back(one);
        }
        for (std::size_t i = 0; commands && i < s_wants[team - 1].size(); ++i)
        {
            const Want& want = s_wants[team - 1][i];
            WantState one;
            one.squad = want.squad;
            one.what = calledIn(want.asset);
            one.placed = want.asset != AssetScan;
            one.x = static_cast<int>(std::floor(want.at.x + 0.5f));
            one.z = static_cast<int>(std::floor(want.at.z + 0.5f));
            state.wants.push_back(one);
        }
    }
    if (commands || (leads && state.botCommands && s_serves))
    {
        state.squads = all.squads;
        state.advice = all.advice;
        state.repairs = all.repairs;
    }
    else if (player->getSquadId() > 0)          // what his own squad is at, whoever leads it
        for (std::size_t i = 0; i < all.squads.size(); ++i)
            if (all.squads[i].squad == player->getSquadId())
                state.squads.push_back(all.squads[i]);
    if ((commands || leads) && !drops::plain(team))
        for (int i = 0; i < static_cast<int>(drops::of(team).size()); ++i)
        {
            const drops::Answer answer = drops::answerOf(team, i);
            DropState one;
            one.place = i;
            one.left = answer.left > 0.0f ? static_cast<int>(std::ceil(answer.left)) : 0;
            one.whole = static_cast<int>(answer.whole + 0.5f);
            one.remain = answer.remain;
            one.there = drops::there(team, i);
            one.why = answer.why;
            state.drops.push_back(one);
        }
    for (std::size_t i = 0; i < state.squads.size(); ++i)
    {
        state.squads[i].metres = inTens(static_cast<float>(state.squads[i].metres));
        state.squads[i].seconds = inTens(static_cast<float>(state.squads[i].seconds));
    }
    for (std::size_t i = 0; leads && i < all.bots.size(); ++i)
    {
        world::IPlayer* const bot = playerOf(all.bots[i].player);
        if (bot && bot->getTeam() == team && bot->getSquadId() == player->getSquadId())
        {
            state.bots.push_back(all.bots[i]);
            state.bots.back().metres = inTens(static_cast<float>(state.bots.back().metres));
        }
    }
    const std::list<world::IPlayer*>& mates = world::playerManager->getPlayers(team);
    for (std::list<world::IPlayer*>::const_iterator it = mates.begin(); it != mates.end(); ++it)
        if ((*it)->getIsManDown() && (commands || (player->getSquadId() > 0 && (*it)->getSquadId() == player->getSquadId())))
        {
            DownState down;
            down.player = (*it)->getId();
            down.seconds = static_cast<int>(std::ceil(std::max((*it)->getManDownTimeLeft(), 0.0f)));
            state.downs.push_back(down);
        }
    tellFlights(*player, state);
    tellScans(*player, state);
    tellLandings(*player, state);
    tellShips(*player, state);
    return state;
}

// Without the countdowns: those alone are no news.
std::string newsOf(State state)
{
    for (std::size_t i = 0; i < state.timers.size(); ++i)
        state.timers[i].left = state.timers[i].left > 0 ? 1 : 0;
    for (std::size_t i = 0; i < state.owns.size(); ++i)
        state.owns[i].left = state.owns[i].left > 0 ? 1 : 0;
    for (std::size_t i = 0; i < state.drops.size(); ++i)
        state.drops[i].left = state.drops[i].left > 0 ? 1 : 0;
    for (std::size_t i = 0; i < state.downs.size(); ++i)
        state.downs[i].seconds = 0;
    for (std::size_t i = 0; i < state.advice.size(); ++i)
        state.advice[i].left = 0;
    for (std::size_t i = 0; i < state.squads.size(); ++i)
        state.squads[i].seconds = 0;
    for (std::size_t i = 0; i < state.zones.size(); ++i)
        state.zones[i].left = state.zones[i].left > 0 ? 1 : state.zones[i].left;
    for (std::size_t i = 0; i < state.landings.size(); ++i)
        state.landings[i].left = 1;
    for (std::size_t i = 0; i < state.ships.size(); ++i)
        state.ships[i].left = state.ships[i].angle = 0;             // a player reckons on by himself
    for (std::size_t i = 0; i < state.posts.size(); ++i)
        state.posts[i].back = state.posts[i].back > 0 ? 1 : 0;
    state.reach.seconds = state.reach.seconds > 0 ? 1 : 0;
    return write(state);
}

void tell(double time)
{
    if (time - s_told < 0.2 && time >= s_told)
        return;
    s_told = time;
    agePersonal(time);
    const std::list<world::IPlayer*> all = world::playerManager->getPlayers();
    for (std::list<world::IPlayer*>::const_iterator it = all.begin(); it != all.end(); ++it)
    {
        world::IPlayer* const player = *it;
        if (!isPlayer(player))
            continue;
        Reader& reader = s_readers[player->getId()];
#if !DEDICATED
        reader.answers = reader.answers || player->getId() == kHost;
#endif
        if (!reader.told && (reader.answers || isOurs(player->getId())))
        {
            // An older one of ours throws it away and never hears of it again.
            reader.told = true;
            State first;
            enqueue(player->getId(), write(first));
        }
        if (reader.answers && (!reader.book || reader.stamp != bookStamp(player->getTeam())))
        {
            reader.book = true;
            reader.stamp = bookStamp(player->getTeam());
            const std::string text = bookText(player->getTeam());
            if (!text.empty())
                enqueue(player->getId(), text, kBookBlock);
        }
        if (reader.answers && (reader.rides != drops::stamp() || reader.ridesOf != player->getTeam()))
        {
            const std::string text = drops::told(player->getTeam());
            if (!text.empty() || reader.ridesOf)                        // also that he is now where there is only the one of the original
                enqueue(player->getId(), text.empty() ? std::string("v 1\n") : text, drops::kRidesBlock);
            reader.ridesOf = reader.ridesOf || !text.empty() ? player->getTeam() : 0;
            reader.rides = drops::stamp();
        }
        if (!reader.answers || time - reader.sent < kSends)
            continue;
        State state = stateFor(player);
        const std::string news = newsOf(state);
        if (news == reader.last && reader.refusals.empty())
            continue;
        state.refusals.swap(reader.refusals);
        reader.last = news;
        reader.sent = time;
        enqueue(player->getId(), write(state));
    }
    for (std::map<int, Reader>::iterator it = s_readers.begin(); it != s_readers.end();)
        if (!playerOf(it->first))
            s_readers.erase(it++);
        else
            ++it;
}

// docs/command-assets.md: how it stands for what a mod has written of one.
AssetCase caseOf(int team, const AssetSheet& sheet)
{
    const Side& side = s_sides[team - 1];
    const int post = postNamed(sheet.needs);
    AssetCase now_;
    now_.now = now();
    now_.round = roundBegan();
    now_.team = team;
    now_.players = static_cast<int>(world::playerManager->getPlayers().size());
    now_.had = post < 0 || (post < kPosts ? side.had[post] : side.others.count(post) != 0);
    now_.stands = post < 0 || stands(team, post);
    now_.cut = !now_.stands && isCut(team, post);
    now_.inReach = sheet.from == FromAnywhere || side.reach == AtPost || (sheet.from == FromLink && side.reach == InTouch);
    now_.busyFor = busyFor(team, sheet.group);
    now_.busy = now_.busyFor > 0.0f;
    return now_;
}

class Desk : public IDesk
{
public:
    virtual void serve(bool on)
    {
        const double time = now();
        if (on != s_serves || time < s_last - 1.0)
        {
            for (int i = 0; i < kTeams; ++i)
                s_states[i] = TeamState();
            s_orders.clear();
            s_kept.clear();
            s_personal.clear();
        }
        s_serves = on;
        s_last = time;
    }

    virtual const std::vector<AssetSheet>& assets() { return book().all(); }

    virtual void assetOf(int team, int asset, AssetAnswer& answer)
    {
        answer = AssetAnswer();
        const std::vector<AssetSheet>& all = book().all();
        if (!isTeam(team) || asset < 0 || asset >= static_cast<int>(all.size()) || !world::playerManager)
            return;
        if (asset < kAssets)
            original(team, asset, answer);
        if (!book().changes())
            return;
        const AssetCase now_ = caseOf(team, all[asset]);
        answer = asset < kAssets ? limited(all[asset], useOf(team, asset), now_, answer) : command::judge(all[asset], useOf(team, asset), now_);
    }

    // Of one of the five, as the game counts it.
    void original(int team, int asset, AssetAnswer& answer)
    {
        const world::CommanderToolState* const tools =
            isTeam(team) && world::commanderToolsManager ? world::commanderToolsManager->getToolStateForTeam(team) : 0;
        if (!tools || !gameLogic)
            return;
        const Side& side = s_sides[team - 1];
        const double time = now();
        const int post = asset == AssetScan ? PostSatellite : asset == AssetDrone ? PostUav : asset == AssetArtillery ? PostGuns : -1;
        if (post >= 0 && !side.had[post])
            return;                         // "none"
        bool ready = true;
        if (asset == AssetScan || asset == AssetDrone)
        {
            const bool scan = asset == AssetScan;
            answer.whole = waitOf(team, asset, scan ? gameLogic->getSatelliteScanActiveTime() + gameLogic->getSatelliteScanReloadTime()
                                                    : gameLogic->getUAVActiveTime() + gameLogic->getUAVReloadTime());
            answer.left = static_cast<float>((scan ? side.scanUntil : side.droneUntil) - time);
            ready = scan ? tools->getScanIsReady() : tools->getUAVIsReady();
        }
        else if (asset == AssetArtillery)
        {
            world::ArtilleryHandler* const guns =
                world::artilleryManager ? world::artilleryManager->getHandler(static_cast<unsigned char>(team)) : 0;
            if (!guns)
                return;
            answer.whole = guns->getSecondsBetween();
            answer.left = guns->getSecondsLeft();
            ready = answer.left <= 0.0f;
        }
        else if (asset == AssetCrate)
        {
            if (!world::supplyDropManager)
                return;
            answer.whole = waitOf(team, AssetCrate, kDropEvery) * waitTimes(side.reach);
            answer.left = answer.whole - static_cast<float>(time - world::supplyDropManager->m_lastDropTimes[team - 1]);
            ready = answer.left <= 0.0f;
        }
        else
        {
            drops::Answer first;            // of the vehicles that can fall, the one that is ready, or will be next
            if (drops::nearest(team, first) < 0 || gameLogic->getNumDropVehiclesForTeam(team) <= 0)
                return;
            answer.whole = waitOf(team, AssetVehicle, kDropEvery) * waitTimes(side.reach);
            answer.left = answer.whole - static_cast<float>(time - side.vehicleAt);
            ready = answer.left <= 0.0f;
            if (tools->getDropVehicleCount() >= drops::most(team))
            {
                answer.why = drops::plain(team) ? "empty" : "there";
                return;
            }
            if (!first.ready)
            {
                answer.why = first.why;
                if (std::string(first.why) != "cooldown")
                    return;
                answer.whole = first.left > answer.left ? first.whole : answer.whole;
                answer.left = std::max(first.left, answer.left);
                ready = false;
            }
        }
        answer.left = std::max(answer.left, 0.0f);
        const bool lost = post >= 0 && !stands(team, post), away = !(book().changes() ? caseOf(team, book().all()[asset]).inReach : reaches(side.reach, asset));
        answer.ready = ready && !lost && !away;
        answer.why = lost ? isCut(team, post) ? "flag" : "destroyed" : away ? "far" : ready ? "" : "cooldown";
    }

    virtual void rides(int team, std::vector<Ride>& all)
    {
        all.clear();
        for (int i = 0; i < static_cast<int>(drops::of(team).size()); ++i)
        {
            const drops::Answer answer = drops::answerOf(team, i);
            Ride one;
            one.vehicle = drops::of(team)[i].vehicle;
            one.kind = matchrules::kindOfRide(one.vehicle, world::objectTemplateManager->getTemplate(one.vehicle));
            one.ready = answer.ready;
            one.remain = answer.remain;
            all.push_back(one);
        }
    }

    virtual std::string wishOf(int team, int squad)
    {
        if (!isTeam(team))
            return std::string();
        const std::map<int, std::string>::const_iterator found = s_wishes[team - 1].find(squad);
        return found == s_wishes[team - 1].end() ? std::string() : found->second;
    }

    virtual std::vector<int> setOf(int team, int squad, int asset)
    {
        if (!isTeam(team))
            return std::vector<int>();
        const std::map<int, std::vector<int>>::const_iterator found = s_sets[team - 1].find(squad * 100 + asset);
        return found == s_sets[team - 1].end() ? std::vector<int>() : found->second;
    }

    virtual bool asks(int team, int squad, int asset, const Vec3& at)
    {
        const int type = typeOf(asset);
        ISquadInfo* const info = squadManager && isTeam(team) && type >= 0 ? squads()->getSquadInfo(team, squad) : 0;
        if (!info || info->getIsAccepted(static_cast<SquadOrderType>(type), static_cast<OrderType>(2)))
            return false;
        SquadOrder order;
        std::memset(static_cast<void*>(&order), 0, sizeof order);
        order.orderId = type;
        order.points[0] = at;
        order.flag2C = true;                    // a place, and no object
        squads()->issueRequest(team, squad, order, false);
        return true;
    }

    virtual const char* useAsset(int team, int asset, const Vec3& place, const std::vector<int>& set, int squad, int heading, const std::vector<route::Place>& way, const std::string& pick)
    {
        const std::vector<int> notches = way.empty() && isTeam(team) && asset >= 0 && asset < static_cast<int>(book().all().size()) ? stillOf(book().all()[asset], set) : set;
        Vec3 at = place;
        if (way.size() > 1 && asset >= 0 && asset < static_cast<int>(book().all().size()))      // a loop begins behind its first corner
        {
            const std::vector<route::Place> line = route::legs(way, route::endOf(wordOf(book().all()[asset], notches, "path", "still")));
            at = Vec3{ line.front().x, place.y, line.front().z };
        }
        if (isTeam(team) && asset >= 0 && asset < static_cast<int>(book().all().size()) && book().all()[asset].safe > 0.0f && nearBase(3 - team, at, book().all()[asset].safe))
            return "base";                  // for a commander who is a bot as well
        if (isTeam(team) && asset >= kAssets && shipFlies(team, asset))
            return aimShip(team, asset, at, squads()->getCommander(team));
        AssetAnswer answer;
        assetOf(team, asset, answer);
        if (!answer.ready)
            return answer.why;
        if (asset == AssetVehicle && !pick.empty())
        {
            const drops::Answer one = drops::answerOf(team, drops::placeOf(drops::of(team), pick));
            if (!one.ready)
                return one.why;
        }
        drops::wants(team, asset == AssetVehicle ? pick : std::string());
        const AssetSheet& sheet = book().all()[asset];
        const bool flies = sheet.kind == KindRecon || sheet.kind == KindJam;
        choose(team, notches, sheet.follow > 0.0f && squad > 0 && squad < 10 ? squad : 0, heading, way);
        const char* const why = asset < kAssets ? useOriginal(team, asset, at, notches, squad) : sheet.kind == KindReinforce ? openLanding(team, sheet, notches, at, squad)
                              : sheet.kind == KindAircraft ? sendShip(team, asset, sheet, notches, at, squads()->getCommander(team))
                              : flies ? takeOff(team, asset, sheet, notches, at, chosenSquad(team)) : begin(team, sheet, notches, at, squads()->getCommander(team));
        if (!why && asset >= kAssets)
            used(team, asset, 60.0f);
        else if (why && std::string(why) == "enemies")
            bar(team, asset, kTurnsBack);       // nobody finds out where they are by asking for a landing here and there
        choose(team, std::vector<int>());       // it was for this one alone
        drops::wants(team, std::string());
        return why;
    }

    const char* useOriginal(int team, int asset, const Vec3& at, const std::vector<int>& notches, int squad)
    {
        world::CommanderToolState* const tools = world::commanderToolsManager->getToolStateForTeam(team);
        Vec2 on;
        on.x = at.x;
        on.y = at.z;
        if (asset == AssetScan)
        {
            // Whoever holds the post sees it on his map; without anybody there it is the side's all the same.
            const int commander = squads()->getCommander(team);
            // A player who hosts the game has no connection to be told by: for him it is -1, as from his own screen in retail.
            world::IPlayer* const who = playerOf(commander);
            const AssetSheet& sheet = book().all()[AssetScan];
            if (scanDiffers(sheet, notches))        // the server goes over the level itself: Scans.h
            {
                if (isPlayer(who) && !(understands(commander) && who->getIsAlive()))        // what is measured goes to whoever is in the game
                    return "dead";
                if (!world::commanderToolsManager->startScan(team, scanTakes(sheet, notches)))
                    return "cooldown";
                beginScan(team, sheet, notches, at, squad > 0 && squad < 10 ? squad : 0);
                return 0;
            }
            if (isPlayer(who))
                world::commanderToolsManager->handleSatelliteEvent(who == world::playerManager->getLocalHumanPlayer() ? -1 : commander);
            else
                world::commanderToolsManager->startScan(team);
            if (!tools->getScanActive())
                return "cooldown";
            if (squad > 0 && squad < 10)
                scanFor(team, squad);
            return 0;
        }
        if (asset == AssetDrone)
        {
            world::commanderToolsManager->handleUAVEvent(at, team);
            Vec3 where = {0.0f, 0.0f, 0.0f};
            return tools->getUAVActive(&where) ? 0 : "cooldown";
        }
        if (asset == AssetArtillery)
        {
            world::ArtilleryHandler* const guns = world::artilleryManager->getHandler(static_cast<unsigned char>(team));
            if (!guns->setTarget(on))
                return "range";
            guns->requestFire();
            return guns->getSecondsLeft() > 0.0f ? 0 : "cooldown";
        }
        if (asset == AssetCrate)
            return world::supplyDropManager->requestSupplyDrop(static_cast<unsigned char>(team), on) ? 0 : "cooldown";
        const int before = tools->getDropVehicleCount();
        world::commanderToolsManager->handleDropVehicleEvent(at, team);
        return tools->getDropVehicleCount() > before ? 0 : "cooldown";
    }

    virtual bool burns(unsigned int object)
    {
        world::IObject* const whole = world::objectManager ? world::objectManager->getObjectFromGrid(object) : 0;
        world::IArmorGLComp* const armor = whole ? static_cast<world::IArmorGLComp*>(whole->getArmorComponent()) : 0;
        return armor && armor->isCriticalDamaged();
    }

    virtual void installations(std::vector<Installation>& all)
    {
        all.clear();
        const Remotes* const objects = remotes();
        for (Remotes::const_iterator it = objects ? objects->begin() : Remotes::const_iterator(); objects && it != objects->end(); ++it)
        {
            Installation one;
            one.post = postOf(it->second);
            one.side = static_cast<world::RemoteControlledObject*>(it->second)->getTeam();
            if (one.post < 0 || !isTeam(one.side) || !postServes(*it->second))
                continue;
            world::IObject* const root = world::getRootParent(it->second);
            world::IArmorGLComp* const armour = armourOf(it->second);
            one.object = it->first;
            one.at = root->getAbsolutePosition();
            one.health = armour && armour->getMaxHitPoints() > 0.0f
                             ? std::max(armour->getHitPoints(), 0.0f) / armour->getMaxHitPoints() : 1.0f;
            one.destroyed = armour && (armour->isDestroyed() || !(armour->getHitPoints() > 0.0f));
            all.push_back(one);
        }
    }

    virtual void sightings(int team, std::vector<Sighting>& all)
    {
        all.clear();
        const world::CommanderToolState* const tools =
            isTeam(team) && world::commanderToolsManager ? world::commanderToolsManager->getToolStateForTeam(team) : 0;
        if (!tools)
            return;
        decoysFor(team, all);
        // docs/ability-radar.md: what the server has measured for that side, which is what its players see.
        const bool measured = droneSees(team, all);
        std::set<int> told;
        for (std::size_t i = 0; i < all.size(); ++i)
            told.insert(all[i].player);
        std::vector<Sighting> found;            // by a line that the server itself has sent over the level
        scanSees(team, found);
        for (std::size_t i = 0; i < found.size(); ++i)
            if (told.insert(found[i].player).second)
                all.push_back(found[i]);
        Vec3 drone = {0.0f, 0.0f, 0.0f};
        const bool sees = tools->getUAVActive(&drone) && !measured, scans = tools->getScanActive() && !scanMeasured(team);
        if (!sees && !scans)
            return;
        const std::list<world::IPlayer*>& enemies = world::playerManager->getPlayers(3 - team);
        for (std::list<world::IPlayer*>::const_iterator it = enemies.begin(); it != enemies.end(); ++it)
        {
            world::IPlayer* const enemy = *it;
            world::IObject* const vehicle = enemy->getIsAlive() && !enemy->getIsManDown() ? enemy->getVehicle() : 0;
            if (!vehicle)
                continue;
            Sighting one;
            one.at = world::getRootParent(vehicle)->getAbsolutePosition();
            if (told.count(enemy->getId()) || hiddenFrom(team, one.at))
                continue;
            const float x = one.at.x - drone.x, z = one.at.z - drone.z;
            one.wide = !(sees && x * x + z * z < gameLogic->getUAVRadius() * gameLogic->getUAVRadius());
            if (one.wide && !scans)
                continue;
            one.player = enemy->getId();
            one.soldier = vehicle->queryInterface(world::IID_ISoldier) != 0;
            all.push_back(one);
        }
    }

    virtual float scanSeconds() { return gameLogic ? gameLogic->getSatelliteScanVisibleTime() : 0.0f; }

    virtual int dropKind(int team, int asset)
    {
        const std::vector<AssetSheet>& all = book().all();
        const bool drops = isTeam(team) && asset >= 0 && asset < static_cast<int>(all.size()) && all[asset].kind == KindDrop;
        world::IObjectTemplate* const made = drops && world::objectTemplateManager ? world::objectTemplateManager->getTemplate(all[asset].object[team - 1]) : 0;
        if (made && made->getClassID() == world::CID_SupplyObjectTemplate)
            return DropSupplies;
        world::PlayerControlObjectTemplate* const rides = made ? static_cast<world::PlayerControlObjectTemplate*>(made->queryImplementation(world::CID_PlayerControlObjectTemplate)) : 0;
        return !rides ? DropOther : rides->getVehicleType() == 9 ? DropWeapon : DropRide;       // 9: a gun that stands somewhere (docs/ability-radar.md)
    }

    virtual int landingFor(int team, int squad) { return command::landingFor(team, squad); }
    virtual bool shipReaches(int team, int asset, Vec3& over, float& metres) { return command::shipReaches(team, asset, over, metres); }
    virtual void threats(int team, std::vector<Threat>& all) { threatsOf(team, all); }
    virtual bool isJammed(int team) { return isTeam(team) && jamsFor(3 - team, 10.0); }

    virtual int commanderOf(int team)
    {
        const int commander = squadManager && isTeam(team) ? squads()->getCommander(team) : -1;
        if (commander < 0 || playerOf(commander))
            return commander;
        squads()->setCommander(team, -1);   // a bot who has been taken out of the match to make room for a player
        return -1;
    }

    virtual bool isElecting(int team)
    {
        const Team* const one = squadManager && isTeam(team) ? static_cast<SquadManager*>(squads())->getTeam(team) : 0;
        return one && (one->m_commanderManager.m_proposedCommander >= 0 || !one->m_commanderManager.m_applicants.empty());
    }

    virtual bool takePost(int team, int player)
    {
        world::IPlayer* const bot = playerOf(player);
        if (!squadManager || !isTeam(team) || !bot || bot->getTeam() != team || squads()->getCommander(team) != -1)
            return false;
        squads()->setCommander(team, player);
        return squads()->getCommander(team) == player;
    }

    virtual void leavePost(int team)
    {
        if (squadManager && isTeam(team) && squads()->getCommander(team) >= 0 && !isPlayer(playerOf(squads()->getCommander(team))))
            squads()->setCommander(team, -1);
    }

    virtual bool holds(int team, int asset) { return isTeam(team) && asset >= 0 && s_sides[team - 1].holds == asset && now() < s_sides[team - 1].heldUntil; }
    virtual float quietFor(int team) { return isTeam(team) ? static_cast<float>(now() - s_sides[team - 1].gesture) : 0.0f; }

    virtual void ordersOf(int team, int squad, SquadOrders& orders)
    {
        orders = SquadOrders();
        ISquadInfo* const info = squadManager && isTeam(team) && squad > 0 && squad < 10 ? squads()->getSquadInfo(team, squad) : 0;
        if (!info)
            return;
        if (const SquadOrder* const order = info->getCommanderOrders())
        {
            orders.byCommander = true;
            orders.commanderOrder = order->orderId;
            orders.commanderPlace = order->points[0];
            orders.commanderTaken = order->flag2C;
        }
        if (const SquadOrder* const order = info->getSquadOrders())
        {
            orders.byLeader = true;
            orders.leaderOrder = order->orderId;
            orders.leaderPlace = order->points[0];
        }
    }

    virtual void clearCommanderOrder(int team, int squad)
    {
        if (squadManager && isTeam(team) && squad > 0)
            squads()->setIsAccepted(team, squad, false, static_cast<OrderType>(1), static_cast<SquadOrderType>(5), false);
    }

    virtual void clearLeaderOrder(int team, int squad)
    {
        if (squadManager && isTeam(team) && squad > 0)
            squads()->setIsAccepted(team, squad, false, static_cast<OrderType>(0), static_cast<SquadOrderType>(5), false);
    }

    virtual bool nextPoint(Pointed& pointed)
    {
        if (s_points.empty())
            return false;
        pointed = s_points.front();
        s_points.pop_front();
        return true;
    }

    virtual bool nextOrder(PlayerOrder& order)
    {
        if (s_orders.empty())
            return false;
        order = s_orders.front();
        s_orders.pop_front();
        return true;
    }

    virtual const char* order(int player, int team, const std::string& line)
    {
        Order one;
        const bool good = read(line, one);
        if (good && one.kind == OrderAsset && player >= 0)
        {
            const char* const no = ask(player, one);        // docs/command-assets.md: a player at the post needs no AI for that
            if (no)
                refuse(player, orderName(one.kind), no);
            return no;
        }
        if (good && one.kind == OrderWish && player >= 0)
        {
            const char* const no = wish(player, one);
            if (no)
                refuse(player, orderName(one.kind), no);
            return no;
        }
        if (good && one.kind == OrderDeny && player >= 0)
            return deny(player, one);
        if (good && one.kind == OrderSet && player >= 0)
            return set(player, one);            // without a word: what he asks for next is answered
        if (good && one.kind == OrderAsk && player >= 0)
        {
            const char* const no = want(player, one);       // a commander who is a player has it on his page, whether or not there is an AI
            if (no)
                refuse(player, refusedName(one).c_str(), no);
            if (no || !s_serves)
                return no;
        }
        if (!s_serves)
            return "nobody";                // it is the AI that listens
        const char* const why = !good ? "nonsense" : judge(player, team, one);
        if (why && player >= 0)
        {
            refuse(player, refusedName(one).c_str(), why);
            world::IPlayer* const who = playerOf(player);
            if (who && std::strcmp(why, "rate") != 0 && s_orders.size() < 200)
            {
                PlayerOrder told;           // for the log
                told.player = player;
                told.team = who->getTeam();
                told.order = one;
                told.refused = why;
                s_orders.push_back(told);
            }
        }
        return why;
    }

    virtual void refuse(int player, const char* what, const char* why)
    {
        std::vector<Refusal>& mine = s_readers[player].refusals;
        if (!playerOf(player) || mine.size() >= 8)
            return;
        Refusal one;
        one.what = what;
        one.why = why;
        mine.push_back(one);
    }

    virtual void answered(int team, int squad, int asset)
    {
        const int type = typeOf(asset);
        if (squadManager && isTeam(team) && squad > 0 && type >= 0)
            squads()->setIsAccepted(team, squad, false, static_cast<OrderType>(2), static_cast<SquadOrderType>(type), false);
        forget(team, squad, asset);
        s_sets[isTeam(team) ? team - 1 : 0].erase(squad * 100 + asset);
    }

    virtual bool isWanted(int team, int squad, int asset)
    {
        if (!squadManager || !isTeam(team))
            return false;
        const int type = typeOf(asset);
        ISquadInfo* const info = type >= 0 ? squads()->getSquadInfo(team, squad) : 0;
        if (type >= 0)
            return info && info->getIsAccepted(static_cast<SquadOrderType>(type), static_cast<OrderType>(2));
        for (const Want& one : s_wants[team - 1])
            if (one.squad == squad && one.asset == asset)
                return true;
        return false;
    }

    virtual int squadOf(int player)
    {
        world::IPlayer* const one = playerOf(player);
        return one ? one->getSquadId() : 0;
    }

    virtual bool isKept(int player) { return s_kept.count(player) != 0; }

    virtual void publish(int team, const TeamState& state)
    {
        if (isTeam(team))
            s_states[team - 1] = state;
    }

    virtual float roundLeft()
    {
        const int ends = gameLogic ? static_cast<int>(gameLogic->getNextStateChangeAtTick()) : 0;
        return ends > 0 && serverSettings && serverSettings->m_timeLimit > 0
                   ? std::max((ends - WorldPref::getTickCount()) / 30.0f, 0.0f) : 0.0f;
    }

private:
    static int typeOf(int asset) { return asset == AssetArtillery ? 0 : asset == AssetDrone ? 1 : asset == AssetVehicle ? 2 : asset == AssetCrate ? 3 : -1; }        // of the request of the game

    static void forget(int team, int squad, int asset)
    {
        if (!isTeam(team))
            return;
        std::vector<Want>& all = s_wants[team - 1];
        all.erase(std::remove_if(all.begin(), all.end(), [squad, asset](const Want& one) { return one.squad == squad && one.asset == asset; }), all.end());
    }

    // To the leader of a squad, if he is a player: what has become of what he has asked for.
    void tellLeader(int team, int squad, int asset, const char* why)
    {
        world::IPlayer* const leader = playerOf(squads()->getSquadLeader(team, squad));
        if (isPlayer(leader))
            refuse(leader->getId(), calledIn(asset).c_str(), why);
    }

    // docs/squads.md, "What he asks for". Of a commander who is a player, and for what the game itself has no request. 0: it is kept, or somebody else's to answer.
    const char* want(int player, const Order& order)
    {
        world::IPlayer* const who = playerOf(player);
        const int team = isPlayer(who) ? who->getTeam() : 0, his = isTeam(team) ? who->getSquadId() : 0;
        if (his <= 0 || !who->getIsSquadLeader() || !squadManager)
            return "rank";
        const int commander = squads()->getCommander(team), asset = order.own.empty() ? order.asset : book().indexOf(order.own);
        if (asset < 0)
            return "none";
        if (commander < 0)
            return "post";
        if (!isPlayer(playerOf(commander)) || typeOf(asset) >= 0)
            return 0;
        const std::map<int, Reader>::const_iterator reads = s_readers.find(commander);
        if (reads == s_readers.end() || !reads->second.answers)
            return "old";
        if (asset != AssetScan && (!order.hasPlace || !isInside(Vec3{ order.x, order.y, order.z })))
            return "place";
        if (!s_serves && !s_readers[player].allowance.spend(now()))
            return "rate";
        AssetAnswer answer;
        assetOf(team, asset, answer);
        for (const char* const never : { "none", "destroyed", "flag", "empty", "few" })
            if (std::strcmp(answer.why, never) == 0)
                return never;
        forget(team, his, asset);
        Want one;
        one.squad = his;
        one.asset = asset;
        one.at = Vec3{ order.x, order.y, order.z };
        one.since = now();
        s_wants[team - 1].push_back(one);
        return 0;
    }

    // The commander says no.
    const char* deny(int player, const Order& order)
    {
        world::IPlayer* const who = playerOf(player);
        const int team = isPlayer(who) ? who->getTeam() : 0, asset = order.own.empty() ? order.asset : book().indexOf(order.own);
        if (!isTeam(team) || !squadManager || squads()->getCommander(team) != player)
            return "rank";
        for (const Want& one : s_wants[team - 1])
            if (one.squad == order.who && one.asset == asset)
            {
                tellLeader(team, order.who, asset, "chief");
                forget(team, order.who, asset);
                s_sets[team - 1].erase(order.who * 100 + asset);
                return 0;
            }
        return "nobody";
    }

    // He has used it: whoever has asked for one there has it now.
    void grants(int team, int asset, const Vec3& at)
    {
        const int type = typeOf(asset);
        for (int squad = 1; type >= 0 && squad <= 9; ++squad)
        {
            ISquadInfo* const info = squads()->getSquadInfo(team, squad);
            const SquadOrder* const asked = info && info->getIsAccepted(static_cast<SquadOrderType>(type), static_cast<OrderType>(2)) ? info->getRequest(static_cast<SquadOrderType>(type)) : 0;
            if (!asked || std::hypot(asked->points[0].x - at.x, asked->points[0].z - at.z) >= 60.0f)
                continue;
            answered(team, squad, asset);
            tellLeader(team, squad, asset, "comes");
        }
        const std::vector<Want> all = s_wants[team - 1];
        for (const Want& one : all)
            if (one.asset == asset && (asset == AssetScan || std::hypot(one.at.x - at.x, one.at.z - at.z) < 60.0f))
            {
                if (asset == AssetScan)
                    scanFor(team, one.squad);
                forget(team, one.squad, asset);
                s_sets[team - 1].erase(one.squad * 100 + asset);
                tellLeader(team, one.squad, asset, "comes");
            }
    }

    // A commander wants to use one, from our page.
    const char* ask(int player, const Order& order)
    {
        world::IPlayer* const who = playerOf(player);
        const int team = isPlayer(who) ? who->getTeam() : 0;
        if (!isTeam(team) || !squadManager || squads()->getCommander(team) != player)
            return "rank";
        if (!s_readers[player].allowance.spend(now()))
            return "rate";
        const int asset = order.own.empty() ? order.asset : book().indexOf(order.own);
        if (asset < 0)
            return "none";
        const AssetSheet& sheet = book().all()[asset];
        Vec3 at = {order.x, order.y, order.z};
        if (order.follows > 0 && (sheet.kind == KindReinforce || sheet.kind == KindScan))        // for that squad
        {
            const ISquadInfo* const squad = squads()->getSquadInfo(team, order.follows);
            if (!squad || world::playerManager->getPlayersInSquad(team, order.follows).empty())
                return "nobody";
            if (!order.hasPlace && sheet.kind == KindReinforce)
                return "place";
        }
        else if (order.follows > 0)
        {
            if (!(sheet.follow > 0.0f))
                return "place";
            world::IPlayer* const head = headOf(team, order.follows);
            if (!head)
                return "nobody";
            at = world::getRootParent(head->getVehicle())->getAbsolutePosition();
        }
        else if (!order.hasPlace && asset != AssetScan)
            return "place";
        if (asset == AssetScan && scanMisses(sheet, order.notches, order.hasPlace, order.follows))
            return scanMisses(sheet, order.notches, order.hasPlace, order.follows);
        if (order.hasPlace && !(order.way.empty() ? isInside(at) : isOver(at.x, at.z)))
            return "place";
        if (!order.way.empty())
        {
            if (order.follows > 0 || !canRoute(sheet) || route::endOf(wordOf(sheet, order.notches, "path", "still")) == route::Still)
                return "place";
            for (const route::Place& one : order.way)
                if (!isOver(one.x, one.z))
                    return "place";
        }
        s_sides[team - 1].gesture = now();
        const char* const no = useAsset(team, asset, at, order.notches, order.follows, order.heading, order.way, order.pick);
        if (!no)
            grants(team, asset, at);
        return no;
    }

    // Which vehicle his squad would like: the request itself is that of the game, which knows one alone.
    static const char* wish(int player, const Order& order)
    {
        world::IPlayer* const who = playerOf(player);
        const int team = isPlayer(who) ? who->getTeam() : 0, his = isTeam(team) ? who->getSquadId() : 0;
        if (his <= 0 || !who->getIsSquadLeader())
            return "rank";
        if (!s_readers[player].allowance.spend(now()))
            return "rate";
        const int place = drops::placeOf(drops::of(team), order.pick);
        if (!order.pick.empty() && place < 0)
            return "none";
        if (order.pick.empty())
            s_wishes[team - 1].erase(his);
        else
            s_wishes[team - 1][his] = drops::of(team)[place].vehicle;
        return 0;
    }

    // How his squad would like to have what he is about to ask for. "-": as the commander likes.
    static const char* set(int player, const Order& order)
    {
        world::IPlayer* const who = playerOf(player);
        const int team = isPlayer(who) ? who->getTeam() : 0, his = isTeam(team) ? who->getSquadId() : 0;
        if (his <= 0 || !who->getIsSquadLeader())
            return "rank";
        if (!s_readers[player].allowance.spend(now()))
            return "rate";
        const int asset = order.own.empty() ? order.asset : book().indexOf(order.own);
        if (asset < 0 || asset >= static_cast<int>(book().all().size()))
            return "none";
        const std::vector<Dial>& dials = book().all()[asset].dials;
        bool good = order.notches.size() <= dials.size();
        for (std::size_t i = 0; good && i < order.notches.size(); ++i)
            good = order.notches[i] < (goes(dials[i]) ? static_cast<int>((dials[i].most - dials[i].least) / dials[i].step + 0.001f) + 1 : static_cast<int>(dials[i].notches.size()));
        if (order.notches.empty() || !good)
            s_sets[team - 1].erase(his * 100 + asset);
        else
            s_sets[team - 1][his * 100 + asset] = order.notches;
        return good ? 0 : "none";
    }

    // Over the land of the level: what flies may leave the combat area for a while.
    static bool isOver(float x, float z)
    {
        world::IHeightmapCluster* const land = static_cast<world::IHeightmapCluster*>(world::heightmapCluster);
        const float half = land ? 0.5f * static_cast<float>(land->getWorldSize()) : 0.0f;
        return half > 0.0f ? std::fabs(x) <= half && std::fabs(z) <= half : isInside(Vec3{ x, 0.0f, z });
    }

    // The bases that cannot be taken: nothing falls into them.
    static bool nearBase(int team, const Vec3& at, float metres)
    {
        const std::map<unsigned int, world::IObject*>* const all = gameLogic->getControlPointMap();
        for (std::map<unsigned int, world::IObject*>::const_iterator it = all ? all->begin() : std::map<unsigned int, world::IObject*>::const_iterator(); all && it != all->end(); ++it)
        {
            world::IControlPoint* const flag = it->second ? static_cast<world::IControlPoint*>(it->second->queryInterface(world::IID_IControlPoint)) : 0;
            if (!flag || flag->getTeam() != team || !static_cast<const world::ControlPointTemplate*>(it->second->getTemplate())->getUnableToChangeTeam())
                continue;
            const Vec3 there = it->second->getAbsolutePosition();
            if (std::hypot(there.x - at.x, there.z - at.z) < metres)
                return true;
        }
        return false;
    }

    // Whether he may, and what he means: 0 when it has been put with the others.
    const char* judge(int player, int team, Order order)
    {
        if (!s_serves || !squadManager)
            return "off";
        world::IPlayer* const who = playerOf(player);
        if (player >= 0)
        {
            // [TEMP] AI test aid, as in ServerGameLogic: with BF2_AI_SPAWN_WITHOUT_HUMAN=1 the console of a test server gives the orders of a bot who leads.
            static const bool bench = std::getenv("BF2_AI_SPAWN_WITHOUT_HUMAN") != 0;
            if ((!isPlayer(who) && !(bench && who)) || !isTeam(who->getTeam()))
                return "rank";
            if (!s_readers[player].allowance.spend(now()))
                return "rate";
            team = who->getTeam();
        }
        if (!isTeam(team))
            return "rank";
        PlayerOrder one;
        one.player = player;
        one.team = team;
        const bool commander = player < 0 || squads()->getCommander(team) == player;
        const int his = who ? who->getSquadId() : 0;
        const bool leader = who && who->getIsSquadLeader() && his > 0;
        if (order.kind == OrderToSquad)
        {
            if (order.who < 1 || order.who > 9 || !world::playerManager->getNrOfPlayersInSquad(team, order.who))
                return "nobody";
            if (!commander && !(leader && his == order.who))
                return "rank";
            one.squad = order.who;
            one.commands = commander;
        }
        else if (order.kind == OrderToBot || order.kind == OrderStance || order.kind == OrderRole || order.kind == OrderKeep)
        {
            if (player >= 0 && !leader)
                return "rank";
            world::IPlayer* const bot = playerOf(order.who);
            if (order.who != kEveryone && bot && !bot->getIsAIPlayer() && who && bot != who && bot->getTeam() == team && bot->getSquadId() == his
                && (order.kind == OrderToBot || order.kind == OrderStance))
            {
                const Vec3 at = {order.x, order.y, order.z};
                return order.hasPlace && !isInside(at) ? "place" : tellAlone(*who, *bot, order);
            }
            if (order.who != kEveryone && (!bot || !bot->getIsAIPlayer() || bot->getTeam() != team))
                return "nobody";
            if (player >= 0 && bot && bot->getSquadId() != his)
                return "rank";              // one of his own only
            one.squad = bot ? bot->getSquadId() : his;
            if (order.who == kEveryone && player < 0)
                return "nobody";            // whose, the console does not say
        }
        else if (order.kind == OrderAsk)
        {
            if (!leader)
                return "rank";              // for his squad, of his commander
            one.squad = his;
        }
        else if (!commander)
            return "rank";
        else
            one.commands = true;
        if (order.object >= 0)
        {
            // What moves may be somewhere his team does not know: only what is built there has a number that counts.
            world::IObject* const object = io::networkManager ? io::networkManager->getObject(static_cast<unsigned short>(order.object)) : 0;
            if (!object || !isInstallation(object))
                return "object";
            const Vec3 at = world::getRootParent(object)->getAbsolutePosition();
            order.x = at.x;
            order.y = at.y;
            order.z = at.z;
            order.hasPlace = true;
        }
        if (order.hasPlace)
        {
            const Vec3 at = {order.x, order.y, order.z};
            if (!isInside(at))
                return "place";
        }
        if (order.kind == OrderKeep)
        {
            const std::list<world::IPlayer*>& mates = world::playerManager->getPlayersInSquad(team, one.squad);
            for (std::list<world::IPlayer*>::const_iterator it = mates.begin(); it != mates.end(); ++it)
                if ((*it)->getIsAIPlayer() && (order.who == kEveryone || order.who == (*it)->getId()))
                {
                    if (order.yes)
                        s_kept.insert((*it)->getId());
                    else
                        s_kept.erase((*it)->getId());
                }
            return 0;
        }
        if (commander && player >= 0)
            s_sides[team - 1].gesture = now();
        if (order.kind == OrderHere)
        {
            if (commander && player >= 0)
            {
                s_sides[team - 1].holds = order.number - 1;
                s_sides[team - 1].heldUntil = now() + 12.0;
            }
            return 0;
        }
        if (s_orders.size() > 200)
            return "rate";
        one.order = order;
        s_orders.push_back(one);
        return 0;
    }

    static bool isInstallation(world::IObject* object)
    {
        world::IObject* const root = world::getRootParent(object);
        const Remotes* const all = remotes();
        for (Remotes::const_iterator it = all ? all->begin() : Remotes::const_iterator(); all && it != all->end(); ++it)
            if (postOf(it->second) >= 0 && world::getRootParent(it->second) == root)
                return true;
        return false;
    }
};

} // namespace

IDesk* desk()
{
    static Desk one;
    return &one;
}

void follow()
{
    const double time = now();
    if (!gameLogic || !gameLogic->isServer() || !squadManager || !world::playerManager)
        return;
    if (s_anew)
    {
        for (int i = 0; i < kTeams; ++i)
            s_sides[i].reset();
        if (time < s_followed || time - s_followed > 0.5)
            s_readers.clear();              // another level: a client forgets when it leaves one, and everybody hears the first word again
    }
    for (std::vector<Want>& all : s_wants)
        all.erase(std::remove_if(all.begin(), all.end(), [time](const Want& one) { return time - one.since > kWants || time < one.since; }), all.end());
    if (!s_anew && bookIsStale())           // a rule of the match has been changed under way
        readAgainAssets();
    if (s_anew)
    {
        for (int i = 0; i < kTeams; ++i)
            s_wishes[i].clear(), s_wants[i].clear(), s_sets[i].clear();
        s_names.clear();
        bookOfLevel();                      // docs/command-assets.md
        for (const AssetSheet& one : book().all())
            postNamed(one.needs);
        usesAnew(time);
        for (std::map<int, Reader>::iterator it = s_readers.begin(); it != s_readers.end(); ++it)
            it->second.book = false;
    }
    s_anew = false;
    s_followed = time;
    followFalling(time);
    followFlights(time);
    followScans(time);
    followLandings(time);
    followShips(time);
    lookAtPosts();
    followPosts(time);
    followReach(time);
    for (int team = 1; team <= kTeams; ++team)
    {
        followTimers(team, time);
        followPlayer(team, time);
    }
    tell(time);
}

bool isInside(const Vec3& at)
{
    CombatAreaManager* const areas = CombatAreaManager::getInstance();
    std::vector<CombatArea*> all;
    if (!areas)
        return true;
    areas->getAiCombatAreas(all);
    return all.empty() || areas->isAiPositionInside(at, all);
}

void roundBegins()
{
    postsAnew();
    s_anew = true;
}

void readAgainAssets()
{
    readBook();
    usesAnew(now());
    for (std::map<int, Reader>::iterator it = s_readers.begin(); it != s_readers.end(); ++it)
        it->second.book = false;
}

const ReachRule& reachRule() { return s_reach; }

bool mayUse(int team, int asset)
{
    if (isTeam(team) && book().changes())
    {
        AssetAnswer answer;
        desk()->assetOf(team, asset, answer);
        return answer.ready;
    }
    if (!s_reach.isOn() || !isTeam(team))
        return true;
    const Reach reach = s_sides[team - 1].reach;
    if (!reaches(reach, asset))
        return false;
    AssetAnswer answer;
    if (reach != AtPost)
        desk()->assetOf(team, asset, answer);
    return !(answer.left > 0.0f);           // the original waits only half as long for the next one
}

bool postServesFor(int team, const std::string& needs)
{
    const int post = postNamed(needs);
    return post < 0 || stands(team, post);
}

bool seesCameras(int team)
{
    const int how = static_cast<int>(functions::number(functions::CommandCameras));
    return how == 2 || (how == 1 && isTeam(team) && stands(team, PostSatellite) && reaches(s_sides[team - 1].reach, AssetScan));
}
// What a squad sees of itself hangs on the dish only where the commander has the cameras, and for him it does.
bool squadSees(int team) { return functions::number(functions::CommandCameras) != 1.0 || (isTeam(team) && stands(team, PostSatellite)); }

// Not for longer than the AI speaks: a level without it, or somebody else's server, is as in retail.

bool serves()
{
    const double since = now() - s_last;
    return s_serves && gameLogic && gameLogic->isServer() && since > -1.0 && since < 5.0;
}

bool makesRoom(int team, int squad, int player)
{
    if (!serves() || !isPlayer(playerOf(player)))
        return false;
    const std::list<world::IPlayer*> mates = world::playerManager->getPlayersInSquad(team, squad);
    world::IPlayer* goes = 0;
    for (std::list<world::IPlayer*>::const_iterator it = mates.begin(); it != mates.end(); ++it)
        if ((*it)->getIsAIPlayer() && !s_kept.count((*it)->getId()) && (!goes || goes->getIsSquadLeader()))
            goes = *it;
    if (!goes)
        return false;
    squads()->removeFromSquad(team, squad, goes->getId(), false);
    return true;
}

int leaderAmong(const std::set<int>& members, int first)
{
    if (serves())
        for (std::set<int>::const_iterator it = members.begin(); it != members.end(); ++it)
            if (isPlayer(playerOf(*it)))
                return *it;
    return first;
}

void hasJoined(int team, int squad, int player)
{
    if (serves() && squad > 0 && !isPlayer(playerOf(player)))
        s_kept.erase(player);               // whoever wanted him to stay was his leader somewhere else
}

void pointedAt(int team, int squad, const Vec3& at, int kind)
{
    if (s_points.size() < 32)
        s_points.push_back(Pointed{ team, squad, at, kind });
}

void called(int bot)
{
    if (serves())
        s_kept.insert(bot);
}

bool takesOver(int team, int player)
{
    world::IPlayer* const wants = playerOf(player);
    if (!serves() || !isTeam(team) || !isPlayer(wants) || wants->getTeam() != team)
        return false;
    const int commander = squads()->getCommander(team);
    if (commander < 0 || commander == player || isPlayer(playerOf(commander)))
        return false;
    // Whoever has been voted out waits as long as he would without a bot.
    if (wants->getCommanderReapplyWaitTime() > std::fabs(now() - wants->getLastTimeCommander()) / 60.0)
        return false;
    squads()->setCommander(team, -1);
    squads()->setCommander(team, player);
    return squads()->getCommander(team) == player;
}

bool endsVote(int caster, int target)
{
    world::IPlayer* const wants = playerOf(caster);
    world::IPlayer* const bot = playerOf(target);
    return serves() && isPlayer(wants) && bot && bot->getIsAIPlayer() && bot->getIsCommander() && takesOver(wants->getTeam(), caster);
}

void received(int connection, const unsigned char* data, unsigned int size)
{
    if (!data || size > kOrderBytes || !playerOf(connection))
        return;
    s_readers[connection].answers = true;
    const bool listens = serves();          // else it is as in retail, but for the assets of the mod
    std::istringstream in(std::string(reinterpret_cast<const char*>(data), size));
    std::string line;
    for (int lines = 0; lines < 32 && std::getline(in, line); ++lines)
        if (!line.empty() && line.compare(0, 5, "hello") != 0 && (listens || line.compare(0, 6, "asset ") == 0 || line.compare(0, 5, "wish ") == 0 || line.compare(0, 4, "set ") == 0))
            desk()->order(connection, 0, line);
}

} // namespace command
} // namespace hfe
} // namespace dice
