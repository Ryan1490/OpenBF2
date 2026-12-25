// [CHOSEN, not recovered] See SquadEngine.h and docs/squads.md.
#include "SquadEngine.h"
#include "SquadMarks.h"

#include "../../Core/EventManager.h"
#include "../../Core/IBase.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../Command/CommandServer.h"
#include "../Common/GameEvent.h"
#include "../GameClient/GameClient.h"
#include "../GameLogic/ActionBuffer.h"
#include "../GameLogic/SquadManager/ISquadInfo.h"
#include "../GameLogic/SquadManager/ISquadManager.h"
#include "../GameServer/GameServer.h"
#include "../GameServer/ServerSettings.h"
#include "../IGame.h"
#include "../IGameLogic.h"
#include "../Objects/IObject.h"
#include "../Objects/IPlayer.h"
#include "../Functions/FunctionEngine.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <list>
#include <map>
#include <set>

namespace dice {
namespace hfe {

extern IBase* squadManager;

namespace squads {

namespace {

struct Told { int team, squad; Lead lead; double at; };
struct Waited { Squad squad; double at; };
const double kWaits = 60.0;                     // seconds that a squad waits for a bot who cannot come yet

struct Server
{
    Leads               leads;
    Quiet               quiet;
    Removals            removals;
    std::map<int, Told> told;                   // to a player, and when
    std::set<int>       held;                   // new leaders whom the squad will be able to come in at
    std::map<int, Waited> waited;               // bots who have been called and lie there, or wait to come back
    Marks               marks;
    double              next = 0.0;
} s;

struct Here { Lead lead; double at = 0.0; } s_here;

double clock() { return g_system ? g_system->getExactTime() : 0.0; }
bool judges() { return gameLogic && gameLogic->isServer() && squadManager && world::playerManager; }
ISquadManager* manager() { return static_cast<ISquadManager*>(squadManager); }
world::IPlayer* playerOf(int id) { return id >= 0 ? world::playerManager->getPlayerFromId(id) : 0; }

Squad squadOf(const world::IPlayer& player)
{
    const Squad squad = { player.getTeam(), player.getSquadId() };
    return squad;
}

// Changes with every key, every button and every movement of his mouse or stick.
unsigned int handsOf(world::IPlayer& player)
{
    const ActionBuffer* const buffer = player.getActionBuffer();
    if (!buffer)
        return 0;
    const PlayerAction& now = buffer->m_current;
    unsigned int sum = 2166136261u;
    for (int axis = 0; axis < 6; ++axis)
        sum = (sum ^ static_cast<unsigned short>(now.m_axis[axis])) * 16777619u;
    sum = (sum ^ now.m_buttonMaskLow) * 16777619u;
    sum = (sum ^ now.m_buttonMaskHigh) * 16777619u;
    return (sum ^ now.m_flag) * 16777619u;
}

// Of the matches of this server. Without a line of the mod nobody is named and nobody replaced.
Rules rulesNow()
{
    Rules rules;
    rules.change = static_cast<int>(functions::number(functions::SquadsNameAgain));
    rules.spawn = static_cast<int>(functions::number(functions::SquadsSpawnAfter));
    rules.idle = static_cast<int>(functions::number(functions::SquadsIdleLeader));
    return rules;
}

Lead leadFor(world::IPlayer& player, double now)
{
    const Rules rules = rulesNow();
    Lead lead;
    lead.names = rules.change > 0;
    lead.marks = static_cast<int>(functions::number(functions::SquadsMarks));
    lead.speaks = lead.names || rules.idle > 0 || lead.marks > 0;
    lead.lies = serverSettings ? (std::max)(0, static_cast<int>(serverSettings->getManDownTime() + 0.5f)) : 0;
    const Squad squad = squadOf(player);
    if (squad.number && lead.marks > 0)
        for (const Marks::One& one : s.marks.all())
        {
            const world::IPlayer* const who = playerOf(one.mark.player);
            if (!who || who->getTeam() != squad.team || who->getSquadId() != squad.number || lead.seen.size() >= 16)
                continue;
            lead.seen.push_back(one.mark);
            lead.seen.back().age = static_cast<float>(now - one.at);
        }
    const int leader = squad.number ? manager()->getSquadLeader(squad.team, squad.number) : -1;
    world::IPlayer* const chief = playerOf(leader);
    if (!chief)
        return lead;
    lead.change = s.leads.untilChange(rules, now, squad, leader);
    lead.spawn = s.leads.untilSpawn(rules, now, squad, leader);
    lead.idle = chief != &player && !chief->getIsAIPlayer() && rules.idle > 0 && s.quiet.since(leader, now) >= rules.idle;
    return lead;
}

bool sameMarks(const Lead& a, const Lead& b)
{
    if (a.marks != b.marks || a.seen.size() != b.seen.size())
        return false;
    for (size_t i = 0; i < a.seen.size(); ++i)
        if (a.seen[i].id != b.seen[i].id)
            return false;
    return true;
}

int rest(int seconds, double since, double now) { return (std::max)(0, seconds - static_cast<int>(now - since)); }

// Only what he cannot count down himself.
void tell(world::IPlayer& player, double now)
{
    const Lead lead = leadFor(player, now);
    const std::map<int, Told>::iterator last = s.told.find(player.getId());
    if (last != s.told.end() && last->second.team == player.getTeam() && last->second.squad == player.getSquadId() && last->second.lead.speaks == lead.speaks && last->second.lead.names == lead.names
        && last->second.lead.idle == lead.idle && last->second.lead.lies == lead.lies && sameMarks(last->second.lead, lead) && std::abs(rest(last->second.lead.change, last->second.at, now) - lead.change) <= 1
        && std::abs(rest(last->second.lead.spawn, last->second.at, now) - lead.spawn) <= 1)
        return;
    const std::string text = write(lead);
    if (&player == world::playerManager->getLocalHumanPlayer())
    {
        s_here.lead = lead;
        s_here.at = now;
    }
    else
    {
        GameServer* const server = game ? static_cast<GameServer*>(static_cast<IGameServer*>(game->queryInterface(IID_IGameServer))) : 0;
        if (!server || !lead.speaks || !server->getClient(player.getId()) || !server->knowsKits(player.getId()))
            return;                             // a client that has not answered our blocks cannot read this one
        server->sendDataBlock(player.getId(), kStateBlock, text.data(), static_cast<unsigned int>(text.size()), true);
    }
    const Told told = { player.getTeam(), player.getSquadId(), lead, now };
    s.told[player.getId()] = told;
}

void judge(world::IPlayer& player, const Wish& wish)
{
    const Rules rules = rulesNow();
    if (wish.what == Wish::Point)
    {
        world::IObject* const body = judges() && functions::number(functions::SquadsMarks) > 0.0f && player.getSquadId() && player.getIsAlive() ? player.getVehicle() : 0;
        if (!body)
            return;
        const Vec3 at = body->getAbsolutePosition(), to = { wish.x, wish.y, wish.z };
        const float x = to.x - at.x, y = to.y - at.y, z = to.z - at.z;
        if (!(x * x + y * y + z * z < 1500.0f * 1500.0f) || !s.marks.add(player.getId(), wish.kind, to.x, to.y, to.z, clock()))
            return;
        command::pointedAt(player.getTeam(), player.getSquadId(), to, wish.kind);       // his bots look there
        s.next = 0.0;                           // his mates see it at once
        return;
    }
    if (!judges() || (wish.what == Wish::Take ? rules.idle : rules.change) <= 0 || player.getIsAIPlayer() || !player.getSquadId())
        return;
    const double now = clock();
    const Squad squad = squadOf(player);
    const int leader = manager()->getSquadLeader(squad.team, squad.number);
    Answer answer = Answer::NotMember;
    int next = player.getId();
    if (wish.what == Wish::Take)
        answer = s.leads.take(rules, now, squad, leader, next, true, s.quiet.since(leader, now));
    else if (world::IPlayer* const to = playerOf(wish.player))
    {
        next = wish.player;
        answer = s.leads.name(rules, now, squad, leader, player.getId(), next,
                              to->getTeam() == squad.team && to->getSquadId() == squad.number, to->getIsAIPlayer() && !command::serves());
    }
    if (answer == Answer::Yes)
        manager()->setSquadLeader(squad.team, squad.number, next, false);       // everybody in the squad hears of it (HUD 24)
}

// True: he is there, or will never be.
bool comes(world::IPlayer& bot, const Squad& squad)
{
    world::IPlayer* const chief = playerOf(manager()->getSquadLeader(squad.team, squad.number));
    world::IPlayer* const has = bot.getSquadId() ? playerOf(manager()->getSquadLeader(bot.getTeam(), bot.getSquadId())) : 0;
    Called called;
    called.mate = bot.getTeam() == squad.team;
    called.here = bot.getSquadId() == squad.number;
    called.commands = bot.getIsCommander();
    called.led = has && has != chief && !has->getIsAIPlayer();
    called.stands = bot.getIsAlive() && !bot.getIsManDown();
    const Call call = !chief || chief->getIsAIPlayer() ? Call::Never : callOf(called, world::playerManager->getNrOfPlayersInSquad(squad.team, squad.number));
    if (call == Call::Later)
        return false;
    if (call == Call::Now && manager()->addToSquad(squad.team, squad.number, bot.getId()))
        command::called(bot.getId());
    return true;
}

} // anonymous namespace

bool calls(int team, int number, int player)
{
    const Squad squad = { team, number };
    world::IPlayer* const bot = judges() && command::serves() ? playerOf(player) : 0;
    if (!bot || !bot->getIsAIPlayer() || !number)
        return false;
    s.waited.erase(player);
    if (!comes(*bot, squad))
    {
        const Waited waited = { squad, clock() };
        s.waited[player] = waited;
    }
    return true;
}

bool keepsOut(int team, int squad, world::IPlayer& player)
{
    const Squad here = { team, squad };
    if (!judges() || player.getIsAIPlayer() || !s.removals.has(here, player.getName()))
        return false;
    if (world::playerManager->getNrOfPlayersInSquad(team, squad) == 0)
    {
        s.removals.emptied(here);               // another squad by now
        return false;
    }
    int number = squad;
    if (&player == world::playerManager->getLocalHumanPlayer())
        eventManager->postEvent(ECHud, 12, &number, 0.0f);
    else
        game->sendGameEventIfConnected(player.getId(), new PostRemoteEvent(ECHud, 12, false, &number, 4, 0.0f));
    return true;
}

void removed(int team, int squad, int player)
{
    const Squad here = { team, squad };
    world::IPlayer* const who = judges() ? playerOf(player) : 0;
    if (who && !who->getIsAIPlayer())
        s.removals.add(here, who->getName());
}

void invited(int team, int squad, int player)
{
    const Squad here = { team, squad };
    if (world::IPlayer* const who = judges() ? playerOf(player) : 0)
        s.removals.forgive(here, who->getName());
}

bool holdsBack(world::IPlayer& leader)
{
    if (!judges() || s.leads.untilSpawn(rulesNow(), clock(), squadOf(leader), leader.getId()) == 0)
        return false;
    s.held.insert(leader.getId());
    return true;
}

void roundBegins()
{
    s.leads.clear();
    s.quiet.clear();                            // the load and the end of the last round are no idleness
    s.removals.clear();
    s.held.clear();
    s.told.clear();
    s.waited.clear();
    s.marks.clear();
}

void playerLeft(int player)
{
    s.leads.leaves(player);
    s.quiet.leaves(player);
    s.told.erase(player);
    s.held.erase(player);
    s.waited.erase(player);
    s.marks.leaves(player);
}

void step()
{
    const double now = clock();
    if (!judges() || (now < s.next && s.next - now < 1.0))
        return;
    s.next = now + 0.25;
    s.marks.step(now, functions::number(functions::SquadsMarks));
    std::set<Squad> there;
    for (const world::IPlayer* const player : world::playerManager->getPlayers())
        if (player && player->getSquadId())
            there.insert(squadOf(*player));
    s.leads.keepOnly(there);
    s.removals.keepOnly(there);
    for (std::map<int, Waited>::iterator at = s.waited.begin(); at != s.waited.end();)
    {
        world::IPlayer* const bot = playerOf(at->first);
        const bool over = !bot || !bot->getIsAIPlayer() || now - at->second.at > kWaits || now < at->second.at || comes(*bot, at->second.squad);
        at = over ? s.waited.erase(at) : std::next(at);
    }
    for (std::set<int>::iterator at = s.held.begin(); at != s.held.end();)
    {
        world::IPlayer* const leader = playerOf(*at);
        if (leader && leader->getIsSquadLeader() && s.leads.untilSpawn(rulesNow(), now, squadOf(*leader), *at) > 0)
        {
            ++at;
            continue;
        }
        at = s.held.erase(at);
        ISquadInfo* const squad = leader && leader->getIsSquadLeader() && leader->getIsAlive() ? manager()->getSquadInfo(leader->getTeam(), leader->getSquadId()) : 0;
        if (squad)
            squad->addSquadLeaderSpawnPoint(leader);
    }
    for (world::IPlayer* const player : world::playerManager->getPlayers())
    {
        if (!player || player->getIsAIPlayer())
            continue;
        s.quiet.sample(player->getId(), handsOf(*player), now);
        tell(*player, now);
    }
}

void wishReceived(world::IPlayer* player, const void* data, unsigned int size)
{
    Wish wish;
    if (player && data && size <= kWishBytes && read(std::string(static_cast<const char*>(data), size), wish))
        judge(*player, wish);
}

Lead lead()
{
    Lead now = s_here.lead;
    const double at = clock();
    now.change = rest(now.change, s_here.at, at);
    now.spawn = rest(now.spawn, s_here.at, at);
    for (Mark& mark : now.seen)
        mark.age += static_cast<float>((std::max)(0.0, at - s_here.at));
    return now;
}

void ask(const Wish& wish)
{
    world::IPlayer* const player = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    if (!player)
        return;
    if (judges())
    {
        judge(*player, wish);
        return;
    }
#if !DEDICATED                                  // a server has nobody to ask for, and GameClient.cpp is not in it
    GameClient* const client = game && s_here.lead.speaks ? static_cast<GameClient*>(static_cast<IGameClient*>(game->queryInterface(IID_IGameClient))) : 0;
    const std::string text = write(wish);
    if (client)
        client->sendBlock(kWishBlock, text.data(), static_cast<int>(text.size()));
#endif
}

void stateReceived(const void* data, unsigned int size)
{
    if (!data || judges() || !read(std::string(static_cast<const char*>(data), size), s_here.lead))
        return;
    s_here.at = clock();
}

void joins() { s_here = Here(); }

} // namespace squads
} // namespace hfe
} // namespace dice
