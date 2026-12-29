// [CHOSEN, not recovered] docs/bot-commander.md

#include "CommanderBrain.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <set>

#include "BrainLog.h"
#include "BrainSettings.h"
#include "BrainWorld.h"
#include "CrewBrain.h"
#include "MeshNavigator.h"
#include "Objectives.h"
#include "SoldierBrain.h"
#include "SquadBrain.h"
#include "WorkBrain.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/BotSquad.h"
#include "../AIBot/CommunicationAgent.h"
#include "../AIBot/SquadCoordinator.h"
#include "../AIBot/SquadManager.h"
#include "../AIBot/SquadMember.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/Information.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/IBotManager.h"
#include "../Main/InformationManager.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/AIPlayerFactory.h"
#include "../../../AIInterface/BFKnowledge/BFCommander.h"
#include "../../../AIInterface/BFKnowledge/BFGame.h"
#include "../../../AIInterface/BFKnowledge/BFSquad.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../../Game/Command/CommandDesk.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

const int kInstallations = 10000;           // a goal from there on is one, by its number on the server
const int kPersonal = 200000;               // the keys of one bot, as in SquadBrain.cpp
const double kEvery = 0.5;                  // seconds between two looks at everything
const double kShown = 20.0;                 // seconds the end of a mission stays on the pages

struct Slot
{
    Told told;
    std::string target;                     // its name
    int side = 0, squad = 0;                // 1..9, 0 for a bot on his own at the post
    int bot = -1;                           // a player's number, -1: the whole squad
    int by = -1;                            // the player who gave it
    Outcome outcome = OutcomeGoing;
    std::string why;
    bool refused = false;
    double since = 0.0, endedAt = -1.0;
    double menAt = 0.0, nearerAt = 0.0, thereAt = -1.0, enemyAt = -1000.0, contactAt = -1000.0;
    float metres = 0.0f, least = 1e9f, speed = 4.0f;
    int noWay = 0;
    double noWayAt = -1000.0;
    bool wasOurs = false, gone = false, whole = false, noTool = false;
    Vec3 following = {0.0f, 0.0f, 0.0f};    // MissionFollow: where he was when the place was last set
    int leader = -1;                        // MissionFollow: whom
    double until = 0.0;                     // of a regroup, 0 = no end
    bool everybody = false;                 // of a bot: his leader has told all of them, not him alone
    unsigned int vehicle = kNobody, vehicleId = 0;      // the one that he is to get into, or that they are after: its handle, and the object that it was then
    double knownAt = 0.0;                   // MissionHunt: when his side last had it in sight
    double freeAt = 0.0;                    // MissionBoard: when there last was a seat for him
    bool lost = false;                      // it is out of sight for good, or somebody else has it
    bool over() const { return outcome == OutcomeDone || outcome == OutcomeAbandoned; }
};

struct Echo { bool any = false; int id = 0; Vec3 at = {0.0f, 0.0f, 0.0f}; };        // the last order seen with the server

struct Known { Vec3 at; double time; bool soldier; };       // an enemy, where he was then

struct Request
{
    int squad = 0, asset = 0;
    Vec3 at = {0.0f, 0.0f, 0.0f};
    bool player = false;                    // by the leader who is one
    bool shown = false;                     // it stands on the map of the player who commands
    bool promised = false;                  // it was not ready: he gets it as soon as it is
    double since = 0.0, answerAt = 0.0;
};

struct Advice { int number = 0; JobFacts job; int squad = 0; std::string target, why; double until = 0.0; };

struct Shown { int squad = 0, asset = 0; double since = 0.0; };         // a request of a bot to the player who commands

struct Leader { int player = -1; double seen = -1000.0; bool away = false; };

struct Called { double time = -1000.0; Vec3 at = {0.0f, 0.0f, 0.0f}; };          // when a leader has told all of his bots to be with him or the like, and where that was

struct Asked                                // an order in the making
{
    MissionKind kind = MissionNone;
    int goal = -1;
    Vec3 at = {0.0f, 0.0f, 0.0f};
    float radius = 10.0f;
    unsigned int object = kNobody;
    std::string target;
    std::string why;
    int leader = -1;
    double seconds = 0.0;
    unsigned int vehicle = kNobody, vehicleId = 0;
    double knownAt = 0.0;
};

// An order that lies with a squad led by a player. Only his yes makes it what his bots do.
struct Offer
{
    bool open = false, human = false;       // he has not answered yet; it is that of a player at the post
    Asked asked;
    JobFacts job;
    int id = 0;                             // of the shipped order, and where it points
    Vec3 at = {0.0f, 0.0f, 0.0f};
    double since = 0.0, next = -1.0;        // no other one before
};

struct Side
{
    int number = 1;
    double nextThink = 0.0, nextAssets = 0.0, nextSights = 0.0, nextMuster = 0.0;
    std::map<int, Known> seen;              // by player: what the drone and the scan have shown
    std::vector<Barred> barred;
    std::vector<Request> requests;
    std::vector<Shown> shown;
    std::map<std::pair<int, int>, double> asked;        // by squad and asset: when it last did
    std::vector<Advice> advice;
    std::map<unsigned int, double> broken;  // their installations that a squad of ours has destroyed: when
    std::map<int, Echo> commanderEcho, leaderEcho;      // by squad
    std::map<int, Leader> leaders;          // of those led by a player
    std::map<int, Offer> offers;            // to them, by squad
    std::map<int, double> noTeller;         // by squad: since when nobody of flesh has ordered it
    std::map<int, Called> called;           // by squad
    int post = -1;                          // the bot who has it, by his number as a player
    double freeSince = -1.0;
    int first = -1;                         // the installation a player wants repaired first (command::Post)
    double firstUntil = 0.0;
    std::map<unsigned int, double> later;   // by installation of ours: nobody is sent there alone until then
    bool wantsWrench = false;               // something is broken, and nobody has one
    int player = -1;                        // the one at the post
    bool had = false, lost = false;         // it had a satellite or a UAV trailer; it has neither now
    double said = -1000.0;
    struct Used { double at[command::kMostAssets]; Used() { for (int i = 0; i < command::kMostAssets; ++i) at[i] = -1000.0; } double& operator[](int i) { return at[i]; } };
    Used lastUse;                           // by asset
    double readyFrom[command::kMostAssets] = {};        // by asset: since when it is ready; 0: it is not
    bool his[command::kMostAssets] = {};    // it is kept for the player at the post
    Vec3 struck = {0.0f, 0.0f, 0.0f};       // where shells come down, or have just done so
    double struckAt = -1000.0, jammedAt = -1000.0;
};

std::map<int, Slot> slots;                  // by squadKey, or kPersonal and the number of the bot
Side sides[2];
std::map<int, int> roles;                   // by player: a kit
std::map<int, int> stances;                 // by player: command::Stance
double lastTime = 0.0, nextLook = 0.0;
int lastMission = 0, lastAdvice = 0;
bool served = false;

// Those of the game, then those that the mod or the engine has added (docs/command-assets.md).
const std::string& calledAsset(int asset) { return desk()->assets()[asset].id; }

IBFCommander* engine() { return static_cast<IBFCommander*>(CommonSingletonServer::m_iBFCommander); }
IAIPlayerFactory* players() { return static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory); }
Bot* botOf(int player) { return player < 0 || !IBotManager::instance ? 0 : IBotManager::instance->getBotFromPlayerId(player); }
int keyOfBot(Bot* bot) { return kPersonal + static_cast<int>(bot->getBotId()); }
int keyOfSquad(int side, int squad) { return side * 1000 + squad - 1; }     // squadKey(): the coordinators count from 0

Information* infoOf(IAIPlayer* player, int side)
{
    IAIObject* const vehicle = player && player->getIsAlive() ? player->getCurrentVehicle() : 0;
    return vehicle ? informationManager->getInformation(vehicle->getInformation(side)) : 0;
}

bool isUp(IAIPlayer* player) { return player && player->getIsAlive() && !player->isManDown(); }

float groundAt(float x, float z)
{
    return static_cast<const IAITerrain*>(CommonSingletonServer::m_iaiTerrain)->getTerrainAltitude(x, z);
}

const char* sideWord(int side, int whose) { return side == whose ? "our" : "their"; }

const char* kindName(MissionKind kind)
{
    static const char* const names[] = {"nothing", "takes", "holds", "destroys", "repairs", "rides to", "follows", "goes to", "covers", "gets into", "hunts"};
    return kind >= MissionNone && kind <= MissionHunt ? names[kind] : "?";
}

command::Job jobOf(const Told& told)
{
    switch (told.mission.kind)
    {
    case MissionTake: return told.goal >= 0 ? command::JobTake : command::JobMove;
    case MissionHold: return command::JobHold;
    case MissionDestroy: return command::JobDestroy;
    case MissionRepair: return command::JobRepair;
    case MissionTransport: return command::JobTransport;
    case MissionFollow: return command::JobFollow;
    case MissionRush: return command::JobMove;
    case MissionWatch: return command::JobCover;
    case MissionBoard: return command::JobBoard;
    case MissionHunt: return command::JobDestroy;
    default: return command::JobNone;
    }
}

command::Progress progressOf(const Slot& slot)
{
    if (slot.refused)
        return command::ProgressRefused;
    return slot.outcome == OutcomeEngaged ? command::ProgressEngaged : slot.outcome == OutcomeDone ? command::ProgressDone
           : slot.outcome == OutcomeAbandoned ? command::ProgressAbandoned : command::ProgressGoing;
}

std::string who(const Slot& slot)
{
    char text[64];
    if (slot.bot >= 0)
        std::snprintf(text, sizeof(text), "side %d: bot %d of squad %d", slot.side, slot.bot, slot.squad);
    else
        std::snprintf(text, sizeof(text), "side %d: squad %d", slot.side, slot.squad);
    return text;
}

// ---- who there is

struct Squad
{
    SquadFacts facts;
    SquadCoordinator* all = 0;
    int number = 0;                         // 1..9
    int bots = 0, humans = 0;               // members
    bool led = false;                       // by a player
    BotMain* some = 0;                      // one of its bots, alive if there is one
    float health = 1.0f;                    // of the worst
};

std::vector<Squad> squadsOf(int side)
{
    std::vector<Squad> found;
    const int count = static_cast<IAIGame*>(CommonSingletonServer::m_iaiGame)->getMaxNumberOfSquads() - 1;
    for (int i = 1; i <= count; ++i)
    {
        SquadCoordinator* const all = SquadManager::m_instance->getSquadFromId(i, side);
        if (!all || all->getNumberOfSquadMembers() < 1)
            continue;
        Squad one;
        one.all = all;
        one.number = i;
        one.facts.key = keyOfSquad(side, i);
        std::vector<Vec3> places;
        bool rides = false;
        for (int m = 0; m < all->getNumberOfSquadMembers(); ++m)
        {
            SquadMember* const member = all->getSquadMember(m);
            IAIPlayer* const player = member ? member->getPlayer() : 0;
            if (!player)
                continue;
            BotMain* const bot = member->isBot() ? static_cast<BotMain*>(member->getBot()) : 0;
            one.bots += bot ? 1 : 0;
            one.humans += bot ? 0 : 1;
            if (bot && isOnHisOwn(bot))
                continue;                   // he does something else
            if (!one.some && bot)
                one.some = bot;
            Information* const info = isUp(player) ? infoOf(player, side) : 0;
            if (!info)
                continue;
            if (bot && (!one.some || !isUp(one.some->getPlayer())))
                one.some = bot;
            ++one.facts.men;
            places.push_back(info->getPosition());
            rides = rides || !info->isOfType(ITSoldier);
            if (info->getPhysical())
                one.health = std::min(one.health, static_cast<float>(info->getPhysical()->getHealth()));
            one.facts.charge = one.facts.charge || (bot && hasTool(bot, MissionDestroy));
            one.facts.wrench = one.facts.wrench || (bot && hasTool(bot, MissionRepair));
        }
        if (!one.bots && !one.humans)
            continue;
        // Where most of them are.
        std::size_t best = 0, most = 0;
        for (std::size_t a = 0; a < places.size(); ++a)
        {
            std::size_t near = 0;
            for (std::size_t b = 0; b < places.size(); ++b)
                near += flat(places[a], places[b]) < 60.0f ? 1 : 0;
            if (near > most)
            {
                most = near;
                best = a;
            }
        }
        if (!places.empty())
            one.facts.at = places[best];
        one.facts.speed = rides ? 11.0f : 4.0f;
        const std::map<int, Leader>::const_iterator leader = sides[side - 1].leaders.find(i);
        SquadMember* const leads = all->getSquadLeaderIndex() >= 0 && all->getSquadLeaderIndex() < all->getNumberOfSquadMembers()
                                       ? all->getSquadLeader() : 0;
        one.led = leads && !leads->isBot() && !(leader != sides[side - 1].leaders.end() && leader->second.away);
        const std::map<int, Slot>::const_iterator slot = slots.find(one.facts.key);
        if (slot != slots.end() && !slot->second.over())
        {
            one.facts.kind = slot->second.told.mission.kind;
            one.facts.goal = slot->second.told.goal >= 0 ? slot->second.told.goal
                             : slot->second.told.mission.object != kNobody ? kInstallations + static_cast<int>(slot->second.told.mission.object) : -1;
            const SquadPlan* const plan = missionPlan(one.facts.key);
            one.facts.busy = plan && plan->members > 0 && (plan->mode == SquadCapture || plan->mode == SquadBounds || plan->mode == SquadGather);
        }
        found.push_back(one);
    }
    return found;
}

// Everything his side knows of the enemy: what a soldier has seen, what the drone and the scan have shown.
void knownTo(Side& side, double time, double age, std::vector<Known>& all)
{
    all.clear();
    std::vector<Contact> told;
    teamContacts(side.number, age, told);
    for (std::size_t i = 0; i < told.size(); ++i)
    {
        const Known one = {told[i].place, told[i].time, told[i].soldier};
        all.push_back(one);
    }
    for (std::map<int, Known>::const_iterator it = side.seen.begin(); it != side.seen.end(); ++it)
    {
        if (time - it->second.time > age)
            continue;
        bool twice = false;                 // seen by somebody too, or another one in the same vehicle
        for (std::size_t i = told.size(); i < all.size() && !twice; ++i)
            twice = !all[i].soldier && !it->second.soldier && flat(all[i].at, it->second.at) < 4.0f;
        for (std::size_t i = 0; i < told.size() && !twice; ++i)
            twice = flat(told[i].place, it->second.at) < 10.0f;
        if (!twice)
            all.push_back(it->second);
    }
}

int countNear(const std::vector<Known>& all, const Vec3& at, float metres)
{
    int count = 0;
    for (std::size_t i = 0; i < all.size(); ++i)
        count += flat(all[i].at, at) < metres ? 1 : 0;
    return count;
}

// ---- installations

std::vector<command::Installation> posts;   // of both sides, as they are now

const command::Installation* postOf(unsigned int object)
{
    for (std::size_t i = 0; i < posts.size(); ++i)
        if (posts[i].object == object)
            return &posts[i];
    return 0;
}

std::string nameOfPost(const command::Installation& post, int side)
{
    std::string name = sideWord(side, post.side);
    name += "_";
    name += command::postName(post.post);
    return name;
}

// ---- giving an order

int nearestObjective(const Vec3& at, float metres, int side, int ours)      // ours: 1 yes, 0 no, -1 either
{
    const std::vector<Objective>& all = objectives();
    int best = -1;
    float least = metres;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        if (all[i].action != ObjectiveTake || !isOpen(all[i]) || (ours >= 0 && isOurs(all[i], side) != (ours == 1)))
            continue;
        const float away = std::min(flat(all[i].place, at), flat(orderPlace(all[i], 0, side), at));
        if (away < std::max(least, all[i].radius))
        {
            least = away;
            best = static_cast<int>(i);
        }
    }
    return best;
}

// Tells everybody of the side, as the shipped commander does it.
// The shipped order, for everybody of that squad to see and for its leader to answer.
void order(Side& side, int squad, MissionKind kind, const Vec3& at)
{
    if (kind == MissionTake)
        engine()->giveAttackOrder(at, squad, side.number, 0);
    else if (kind == MissionHold)
        engine()->giveDefendOrder(at, squad, side.number, 0);
    else
        engine()->giveMoveOrder(at, squad, side.number, 0);
    Echo& mine = side.commanderEcho[squad];
    command::SquadOrders lies;
    desk()->ordersOf(side.number, squad, lies);
    mine.any = lies.byCommander;
    mine.id = lies.commanderOrder;
    mine.at = lies.commanderPlace;
}

// One of them says over the radio that he has understood, or that it cannot be done: to his squad, or to the commander.
void says(Bot* bot, bool yes, bool toCommander)
{
    if (bot && isUp(bot->getPlayer()) && bot->getCommunicationAgent())
        bot->getCommunicationAgent()->enqueueRadioMessage(static_cast<AIRadioMessageType>(yes ? 6 : 7), static_cast<AIRadioChannelType>(toCommander ? 4 : 3), 3,
                                                          toCommander ? 1.5f : 0.8f, 0);
}

// The one who answers for all of them: the bot who leads, else the first who is up.
Bot* speakerOf(int side, int squad)
{
    SquadCoordinator* const all = SquadManager::m_instance->getSquadFromId(squad, side);
    Bot* first = 0;
    for (int m = 0; all && m < all->getNumberOfSquadMembers(); ++m)
    {
        SquadMember* const member = all->getSquadMember(m);
        if (!member || !member->isBot() || !isUp(member->getPlayer()))
            continue;
        if (member->isSquadLeader())
            return member->getBot();
        first = first ? first : member->getBot();
    }
    return first;
}

// The bot who leads takes the order of a player at the post, or not: that one sees and hears it, as in the original.
void answersCommander(int side, int squad, MissionKind kind, bool yes)
{
    Bot* const bot = speakerOf(side, squad);
    IBFSquad* const game = static_cast<IBFSquad*>(CommonSingletonServer::m_iBFSquad);
    if (!bot || !game)
        return;
    says(bot, yes, true);
    if (!yes)
        return;                             // it stays on his map: he decides
    if (kind == MissionTake)
        game->acceptCommanderAttackOrder(squad, bot->getPlayer());
    else if (kind == MissionHold)
        game->acceptCommanderDefendOrder(squad, bot->getPlayer());
    else
        game->acceptCommanderMoveOrder(squad, bot->getPlayer());
}

void echo(Slot& slot)
{
    Side& side = sides[slot.side - 1];
    SquadCoordinator* const all = SquadManager::m_instance->getSquadFromId(slot.squad, slot.side);
    if (!all)
        return;
    all->unAssignSquad();                   // it takes an order only when it has none
    Vec3 at = slot.told.mission.place;
    if (side.player >= 0 && !botOf(side.player))
    {
        // An order in the name of the player at the post would make his own voice give it: the squad alone is told.
        if (!advanced(LayerSquad))
            all->requestMission(slot.told.mission.kind == MissionTake ? BotSquad::OrderAttack : slot.told.mission.kind == MissionHold
                                    ? BotSquad::OrderDefend : BotSquad::OrderMove, at, 0, true);
        return;
    }
    order(side, slot.squad, slot.told.mission.kind, at);
}

void close(Slot& slot, Outcome outcome, const char* why, double time)
{
    slot.outcome = outcome;
    slot.why = why;
    slot.endedAt = time;
    say(LogCommander, "%s: %s: %s %s, %s after %.0f s, %d m from it%s%s", who(slot).c_str(),
        outcome == OutcomeDone ? "reports done" : slot.why == "free" ? "is told to stop" : "gives up", kindName(slot.told.mission.kind), slot.target.c_str(), why, time - slot.since,
        static_cast<int>(slot.metres), slot.told.rank > RankBrain ? "; ordered by " : "", slot.told.rank > RankBrain ? rankName(slot.told.rank) : "");
    Side& side = sides[slot.side - 1];
    if (slot.bot >= 0)
    {
        if (slot.told.rank == RankBrain && slot.told.mission.object != kNobody)
            side.later[slot.told.mission.object] = time + (outcome == OutcomeDone ? 0.0 : 60.0);
        return;
    }
    if (outcome == OutcomeAbandoned && slot.told.rank == RankBrain && slot.why != "lost")
    {
        const Barred barred = {keyOfSquad(slot.side, slot.squad), slot.told.mission.kind,
                               slot.told.goal >= 0 ? slot.told.goal : kInstallations + static_cast<int>(slot.told.mission.object),
                               time + (slot.why == "place" ? 180.0 : 60.0)};
        side.barred.push_back(barred);
    }
    // What a player has told them and cannot be done, he hears.
    if (outcome == OutcomeAbandoned && slot.told.rank > RankBrain && (slot.why == "place" || slot.why == "tool" || slot.why == "stuck"))
        says(slot.bot >= 0 ? botOf(slot.bot) : speakerOf(slot.side, slot.squad), false, slot.told.rank == RankCommander);
    side.nextThink = std::min(side.nextThink, time + 0.6);          // they do not stand about until the next plan
    if (outcome == OutcomeDone && slot.told.mission.kind == MissionDestroy)
        side.broken[slot.told.mission.object] = time;
    // The order is taken off their maps, unless a player has given another one since.
    command::SquadOrders lies;
    desk()->ordersOf(slot.side, slot.squad, lies);
    const Echo& mine = side.commanderEcho[slot.squad];
    if (lies.byCommander && mine.any && lies.commanderOrder == mine.id && flat(lies.commanderPlace, mine.at) < 1.0f)
    {
        desk()->clearCommanderOrder(slot.side, slot.squad);
        side.commanderEcho[slot.squad] = Echo();
    }
    if (SquadCoordinator* const all = SquadManager::m_instance->getSquadFromId(slot.squad, slot.side))
        all->unAssignSquad();
}

Asked askFor(int side, MissionKind kind, int goal)          // a goal as in JobFacts
{
    Asked asked;
    asked.kind = kind;
    if (goal >= kInstallations)
    {
        const command::Installation* const post = postOf(static_cast<unsigned int>(goal - kInstallations));
        if (!post)
        {
            asked.kind = MissionNone;
            return asked;
        }
        asked.object = post->object;
        asked.at = post->at;
        asked.radius = kind == MissionHold ? 25.0f : 14.0f;
        asked.target = nameOfPost(*post, side);
        return asked;
    }
    const Objective* const aim = objective(goal);
    if (!aim)
    {
        asked.kind = MissionNone;
        return asked;
    }
    asked.goal = goal;
    asked.at = orderPlace(*aim, 0, side);
    asked.radius = aim->radius;
    asked.target = aim->name;
    return asked;
}

// `squad` 1..9, or `bot`: a player's number. The answer is "" or why not.
const char* give(int side, int squad, int bot, int rank, int by, const Asked& asked, double time)
{
    Bot* const one = bot >= 0 ? botOf(bot) : 0;
    const int key = one ? keyOfBot(one) : keyOfSquad(side, squad);
    Slot& slot = slots[key];
    if (slot.since > 0.0 && !outranks(rank, slot.told.rank, slot.over()))
        return "rank";
    const bool replaces = slot.since > 0.0 && !slot.over();
    if (replaces)
        say(LogCommander, "%s: %s %s is called off after %.0f s", who(slot).c_str(), kindName(slot.told.mission.kind), slot.target.c_str(), time - slot.since);
    Slot next;
    next.side = side;
    next.squad = squad;
    next.bot = bot;
    next.by = by;
    next.told.rank = rank;
    next.told.goal = asked.goal;
    next.told.mission.id = ++lastMission;
    next.told.mission.kind = asked.kind;
    next.told.mission.place = asked.at;
    next.told.mission.radius = asked.radius;
    next.told.mission.object = asked.object;
    next.told.mission.fromPlayer = rank > RankBrain;
    next.told.mission.since = time;
    next.target = asked.target;
    next.vehicle = asked.vehicle;
    next.vehicleId = asked.vehicleId;
    next.knownAt = asked.knownAt;
    next.since = next.menAt = next.nearerAt = next.freeAt = time;
    next.leader = asked.leader;
    next.until = asked.seconds > 0.0 ? time + asked.seconds : 0.0;
    const Objective* const aim = objective(asked.goal);
    next.wasOurs = aim && isOurs(*aim, side);
    slot = next;
    say(LogCommander, "%s: %s %s at %.0f/%.0f, order %d of %s: %s", who(slot).c_str(), kindName(asked.kind), asked.target.c_str(), asked.at.x, asked.at.z,
        slot.told.mission.id, rankName(rank), asked.why.empty() ? "as told" : asked.why.c_str());
    if (rank == RankBrain && bot < 0 && squad > 0)
        echo(slot);
    return "";
}

void callOff(int key, const char* why, double time)
{
    const std::map<int, Slot>::iterator slot = slots.find(key);
    if (slot == slots.end() || slot->second.over())
        return;
    close(slot->second, OutcomeAbandoned, why, time);
}

// ---- the vehicles of theirs

struct Prey { unsigned int handle = kNobody, object = 0; Vec3 at = {0.0f, 0.0f, 0.0f}; double time = 0.0; };

Information* wholeOf(Information* one, int side)
{
    return !one || one->isOfType(ITSoldier) || one->isPrimary() ? one : informationManager->getInformation(one->getPrimaryObject(side));
}

void addPrey(Information* one, int side, const Vec3& at, double time, std::vector<Prey>& all)
{
    Information* const whole = wholeOf(one, side);
    if (!whole || whole->isOfType(ITSoldier) || whole->isOfType(ITAir) || !whole->getMobile() || isGone(whole))     // after an aircraft nobody runs
        return;
    Prey prey;
    prey.handle = whole->getHandle();
    prey.object = whole->getObjectId();
    prey.at = at;
    prey.time = time;
    all.push_back(prey);
}

// Those that his side knows of: one of them has seen it, or the drone or the scan has shown it.
void preysOf(const Side& side, double age, double time, std::vector<Prey>& all)
{
    std::vector<Contact> told;
    teamContacts(side.number, age, told);
    for (std::size_t i = 0; i < told.size(); ++i)
        if (!told[i].soldier && told[i].handle != kNobody)
            addPrey(informationManager->getInformation(told[i].handle), side.number, told[i].place, told[i].time, all);
    for (std::map<int, Known>::const_iterator it = side.seen.begin(); it != side.seen.end(); ++it)
    {
        IAIPlayer* const player = !it->second.soldier && time - it->second.time <= age ? players()->getPlayerFromId(it->first) : 0;
        if (player && player->getIsAlive())
            addPrey(infoOf(player, side.number), side.number, it->second.at, it->second.time, all);
    }
}

// What stands where a leader points, and what he has before his eyes: that is looked at here, and not on his computer.
void addPointedAt(const Side& side, int leader, const Vec3& at, double time, std::vector<Prey>& all)
{
    IAIPlayer* const he = players()->getPlayerFromId(leader);
    Information* const own = isUp(he) ? infoOf(he, side.number) : 0;
    const std::vector<IAIPlayer*>& everybody = players()->getAllPlayers();
    for (std::size_t i = 0; own && i < everybody.size(); ++i)
    {
        IAIPlayer* const player = everybody[i];
        if (!player || !player->getIsAlive() || player->getSide() == side.number)
            continue;
        Information* const whole = wholeOf(infoOf(player, side.number), side.number);
        if (!whole || whole->isOfType(ITSoldier) || flat(whole->getPosition(), at) > tuning().Orders_rideReach || flat(whole->getPosition(), own->getPosition()) > 400.0f
            || !clearLine(above(own->getPosition(), own->isOfType(ITSoldier) ? 0.6f : 2.0f), above(whole->getPosition(), 1.2f), own->getAIObject(), whole->getAIObject()))
            continue;
        addPrey(whole, side.number, whole->getPosition(), time, all);
    }
}

// ---- following them

// The vehicle that he has been sent into: whether he sits in it, and whether there still is a seat for him.
void noteRide(Slot& slot, Bot* bot, Information* info, double time)
{
    if (slot.told.mission.kind != MissionBoard)
        return;
    Information* const ride = informationManager->getInformation(slot.vehicle);
    const bool stands = ride && ride->getObjectId() == slot.vehicleId && !isGone(ride);
    if (stands)
        slot.told.mission.place = ride->getPosition();
    Information* const sits = stands ? wholeOf(info, slot.side) : 0;
    unsigned int seat = kNobody;
    Vec3 at = {0.0f, 0.0f, 0.0f};
    if (sits && sits->getHandle() == slot.vehicle)
    {
        slot.freeAt = time;
        if (slot.thereAt < 0.0)
        {
            slot.thereAt = time;
            say(LogCommander, "%s: sits in %s after %.0f s", who(slot).c_str(), ride->getName().c_str(), time - slot.since);
        }
    }
    else if (stands && bot && seatIn(static_cast<BotMain*>(bot), slot.vehicle, seat, at))
        slot.freeAt = time;
    slot.gone = !stands;
    slot.lost = time - slot.freeAt > 4.0;
}

// The one that they are after: where it was last seen. That it is destroyed they know when they had it in sight, or stand near it.
void noteHunt(Slot& slot, double time)
{
    if (slot.told.mission.kind != MissionHunt)
        return;
    std::vector<Prey> all;
    const double known = tuning().Orders_huntKnown;
    preysOf(sides[slot.side - 1], known, time, all);
    for (std::size_t i = 0; i < all.size(); ++i)
        if (all[i].handle == slot.vehicle && all[i].object == slot.vehicleId && all[i].time > slot.knownAt)
        {
            slot.knownAt = all[i].time;
            slot.told.mission.place = all[i].at;
        }
    Information* const one = informationManager->getInformation(slot.vehicle);
    if ((!one || one->getObjectId() != slot.vehicleId || isGone(one)) && (time - slot.knownAt < 12.0 || slot.metres < 80.0f))
        slot.gone = true;
    slot.lost = !slot.gone && time - slot.knownAt > known;
}

void noteTools(Slot& slot, const std::vector<Squad>& squads, double time)
{
    if (slot.told.mission.kind != MissionDestroy && slot.told.mission.kind != MissionRepair)
        return;
    const command::Installation* const post = postOf(slot.told.mission.object);
    if (!post)
    {
        slot.gone = slot.told.mission.kind == MissionDestroy;
        slot.noWay = slot.gone ? slot.noWay : 9;
        return;
    }
    // Whether it works is seen by whoever stands before it; ours, by the commander.
    if (slot.told.mission.kind == MissionDestroy)
        slot.gone = slot.gone || (post->destroyed && slot.metres < 60.0f);
    else
        slot.whole = !post->destroyed && post->health >= 0.98f;
    bool any = false;
    if (slot.bot >= 0)
        any = hasTool(botOf(slot.bot), slot.told.mission.kind);
    for (std::size_t i = 0; i < squads.size() && slot.bot < 0; ++i)
        if (squads[i].number == slot.squad)
            any = slot.told.mission.kind == MissionDestroy ? squads[i].facts.charge : squads[i].facts.wrench;
    // One of them comes back with the kit for it when he dies (roleOf): they get some time for that.
    slot.noTool = !any && time - slot.since > (slot.told.rank > RankBrain ? 150.0 : 75.0);
}

void look(Slot& slot, const std::vector<Squad>& squads, const std::vector<Known>& enemies, double time)
{
    std::vector<Vec3> men;
    float speed = 4.0f;
    BotMain* some = 0;
    noteHunt(slot, time);
    if (slot.bot >= 0)
    {
        Bot* const bot = botOf(slot.bot);
        Information* const info = bot && isUp(bot->getPlayer()) ? infoOf(bot->getPlayer(), slot.side) : 0;
        if (!bot || bot->getSide() != slot.side || bot->isDeactivated())
        {
            slot.outcome = OutcomeAbandoned;
            slot.why = "nobody";
            slot.endedAt = time;
            return;
        }
        noteRide(slot, bot, info, time);
        if (info)
        {
            men.push_back(info->getPosition());
            speed = info->isOfType(ITSoldier) ? 4.0f : 11.0f;
            some = static_cast<BotMain*>(bot);
        }
    }
    else if (SquadCoordinator* const all = SquadManager::m_instance->getSquadFromId(slot.squad, slot.side))
        for (int m = 0; m < all->getNumberOfSquadMembers(); ++m)
        {
            SquadMember* const member = all->getSquadMember(m);
            IAIPlayer* const player = member ? member->getPlayer() : 0;
            Information* const info = isUp(player) && !(member->isBot() && isOnHisOwn(member->getBot())) ? infoOf(player, slot.side) : 0;
            if (!info)
                continue;
            men.push_back(info->getPosition());
            speed = info->isOfType(ITSoldier) ? speed : 11.0f;
            if (member->isBot())
                some = static_cast<BotMain*>(member->getBot());
        }
    Mission& mission = slot.told.mission;
    if (mission.kind == MissionFollow || slot.leader >= 0)
    {
        // Where he is now, as his own side knows it.
        IAIPlayer* const leader = players()->getPlayerFromId(slot.leader);
        Information* const info = isUp(leader) ? infoOf(leader, slot.side) : 0;
        if (info)
        {
            const Vec3 at = above(info->getPosition(), info->isOfType(ITSoldier) ? -kOrigin : 0.0f);
            if (flat(at, slot.following) > 7.0f)
                mission.place = slot.following = at;
        }
    }
    const Objective* const aim = objective(slot.told.goal);
    if (aim)
        mission.place = orderPlace(*aim, 0, slot.side);
    MissionFacts facts;
    facts.kind = mission.kind;
    facts.rank = slot.told.rank;
    facts.flag = aim && aim->action == ObjectiveTake;
    facts.ours = aim && isOurs(*aim, slot.side);
    facts.changed = facts.ours != slot.wasOurs;
    facts.men = static_cast<int>(men.size());
    if (!men.empty())
        slot.menAt = time;
    facts.without = time - slot.menAt;
    float least = 1e9f;
    for (std::size_t i = 0; i < men.size(); ++i)
        least = std::min(least, flat(men[i], mission.place));
    if (!men.empty())
        slot.metres = least;
    slot.speed = speed;
    facts.metres = slot.metres;
    facts.radius = mission.radius;
    bool contact = false;
    std::vector<Contact> known;
    if (some)
        contactsOf(some, selfOf(some) ? selfOf(some)->getPosition() : mission.place, known, 8.0, 80.0f, 1);
    contact = !known.empty();
    if (contact || countNear(enemies, mission.place, 70.0f) > 0)
        slot.enemyAt = time;
    // A glimpse of somebody does not make it another sentence every second.
    if (contact)
        slot.contactAt = time;
    facts.contact = time - slot.contactAt < 8.0;
    facts.quiet = time - std::max(slot.enemyAt, slot.since);
    facts.since = time - slot.since;
    if (slot.metres < slot.least - 5.0f || contact || men.empty())
    {
        slot.least = std::min(slot.least, slot.metres);
        slot.nearerAt = time;
    }
    facts.still = time - slot.nearerAt;
    const float reach = std::max(mission.radius, mission.kind == MissionHold ? tuning().Squad_holdRadius : mission.kind == MissionWatch ? tuning().Orders_coverFar : 12.0f);
    if (slot.thereAt < 0.0 && !men.empty() && slot.metres < reach && mission.kind != MissionBoard)
    {
        slot.thereAt = time;
        say(LogCommander, "%s: is there, %s %s, after %.0f s", who(slot).c_str(), kindName(mission.kind), slot.target.c_str(), time - slot.since);
    }
    facts.there = slot.thereAt < 0.0 ? -1.0 : time - slot.thereAt;
    noteTools(slot, squads, time);
    facts.gone = slot.gone;
    facts.lost = slot.lost;
    facts.clears = tuning().Orders_clearHolds;
    facts.stays = tuning().Orders_goStays;
    facts.whole = slot.whole;
    facts.noWay = slot.noWay >= 3;
    facts.noTool = slot.noTool;
    facts.along = slot.leader >= 0;
    facts.longest = tuning().Command_longest;
    facts.holds = slot.told.rank > RankBrain ? tuning().Command_holds * 1.5f : tuning().Command_holds;
    Ending ending = judge(facts);
    if (slot.until > 0.0 && ending.outcome <= OutcomeEngaged && (time > slot.until || facts.there >= 1.0))
        ending = Ending{OutcomeDone, facts.there >= 0.0 ? "there" : "time"};
    // A place he is told to keep by his leader is kept until he hears otherwise, and so is the post.
    if ((slot.told.rank == RankStance || slot.squad == 0) && (mission.kind == MissionHold || mission.kind == MissionWatch) && ending.outcome == OutcomeDone && !slot.until)
        ending = Ending{facts.contact ? OutcomeEngaged : OutcomeGoing, ""};
    if (ending.outcome > OutcomeEngaged)
    {
        close(slot, ending.outcome, ending.why, time);
        if (slot.bot >= 0 && slot.told.rank == RankStance)
            stances.erase(slot.bot);        // regrouped: he does as before
        return;
    }
    if (ending.outcome != slot.outcome)
        say(LogCommander, "%s: %s, %s %s, %.0f m to go", who(slot).c_str(), ending.outcome == OutcomeEngaged ? "in contact" : "goes on",
            kindName(mission.kind), slot.target.c_str(), slot.metres);
    slot.outcome = ending.outcome;
}

// ---- what players say

// SquadOrder::orderId. `leader`: a player who says it to his own squad (docs/squads.md, "Orders"); -1: it comes from above.
Asked fromOrder(int side, int order, const Vec3& at, int leader = -1)
{
    const bool leads = leader >= 0;
    Asked asked;
    char place[48];
    std::snprintf(place, sizeof(place), "%.0f/%.0f", at.x, at.z);
    asked.at = at;
    asked.radius = 12.0f;
    asked.target = place;
    asked.why = "";
    int goal = -1;
    if (order == 5 || order == 10)
    {
        goal = nearestObjective(at, order == 10 ? 90.0f : 45.0f, side, 0);
        asked.kind = MissionTake;
        asked.radius = tuning().Orders_clears;
    }
    else if (order == 7 || order == 8)
    {
        // What stands closest to it, of ours to repair, of theirs to destroy.
        const command::Installation* best = 0;
        for (std::size_t i = 0; i < posts.size(); ++i)
            if ((posts[i].side == side) == (order == 7) && flat(posts[i].at, at) < 40.0f && (!best || flat(posts[i].at, at) < flat(best->at, at)))
                best = &posts[i];
        if (best)
            return askFor(side, order == 7 ? MissionRepair : MissionDestroy, kInstallations + static_cast<int>(best->object));
        std::vector<Prey> preys;
        if (leads && order == 8)
        {
            preysOf(sides[side - 1], tuning().Orders_huntKnown, now(), preys);
            addPointedAt(sides[side - 1], leader, at, now(), preys);
        }
        const Prey* prey = 0;
        for (std::size_t i = 0; i < preys.size(); ++i)
            if (flat(preys[i].at, at) < tuning().Orders_huntReach && (!prey || flat(preys[i].at, at) < flat(prey->at, at)))
                prey = &preys[i];
        if (prey)
        {
            asked.kind = MissionHunt;
            asked.at = prey->at;
            asked.vehicle = prey->handle;
            asked.vehicleId = prey->object;
            asked.knownAt = prey->time;
            asked.target = "their_vehicle";
            return asked;
        }
        asked.kind = order == 7 ? MissionHold : MissionTake;
        asked.radius = order == 7 ? asked.radius : tuning().Orders_clears;
    }
    else
    {
        goal = order == 6 ? nearestObjective(at, 45.0f, side, 1) : -1;
        asked.kind = !leads || goal >= 0 ? MissionHold : order == 6 ? MissionWatch : MissionRush;
    }
    if (goal >= 0)
    {
        const Asked flag = askFor(side, asked.kind, goal);
        return flag;
    }
    const int near = nearestObjective(at, 120.0f, side, -1);    // a place without a name is called after the flag beside it
    if (near >= 0)
        asked.target = "near_" + objectives()[near].name;
    return asked;
}

bool isNew(Echo& echo, bool any, int id, const Vec3& at)
{
    const bool other = any && (!echo.any || echo.id != id || flat(echo.at, at) > 1.0f);
    echo.any = any;
    echo.id = id;
    echo.at = at;
    return other;
}

bool isPlayerAt(const Side& side) { return side.player >= 0 && !botOf(side.player); }

// The last word of a leader counts. His squad is sent somewhere: what he has told all of them before is over, but not whom he has posted somewhere alone.
void endStances(int side, int squad, double time)
{
    for (std::map<int, Slot>::iterator it = slots.begin(); it != slots.end(); ++it)
        if (it->second.bot >= 0 && it->second.everybody && it->second.side == side && it->second.squad == squad && !it->second.over())
        {
            stances.erase(it->second.bot);
            close(it->second, OutcomeAbandoned, "free", time);
        }
}

// And the other way round: all of them are to follow him, to gather or to stay where they are, so nobody is under way to where he had sent them.
void endSquadOrder(int side, int squad, double time)
{
    const std::map<int, Slot>::iterator slot = slots.find(keyOfSquad(side, squad));
    if (slot != slots.end() && !slot->second.over() && slot->second.told.rank == RankLeader)
        close(slot->second, OutcomeAbandoned, "free", time);
    // It goes from their maps as well, so that the same place counts as a new order the next time.
    command::SquadOrders lies;
    desk()->ordersOf(side, squad, lies);
    if (lies.byLeader)
        desk()->clearLeaderOrder(side, squad);
}

// With "follow me" and the like goes one of the game's own orders, for the players of his squad (OrderWheel.cpp). It may come after the other one, and is no order for
// the bots, who have been told.
bool goesWithCall(const Side& side, int squad, const command::SquadOrders& lies, double time)
{
    const std::map<int, Called>::const_iterator call = side.called.find(squad);
    return call != side.called.end() && time - call->second.time < 2.0 && (lies.leaderOrder == 4 || lies.leaderOrder == 6) && flat(call->second.at, lies.leaderPlace) < 12.0f;
}

// The shipped orders of a player, from the map or the radio: they lie with the squad on the server.
void hearOrders(Side& side, const std::vector<Squad>& squads, double time)
{
    for (std::size_t i = 0; i < squads.size(); ++i)
    {
        const Squad& squad = squads[i];
        command::SquadOrders lies;
        desk()->ordersOf(side.number, squad.number, lies);
        const bool commander = isNew(side.commanderEcho[squad.number], lies.byCommander, lies.commanderOrder, lies.commanderPlace);
        const bool leader = isNew(side.leaderEcho[squad.number], lies.byLeader, lies.leaderOrder, lies.leaderPlace);
        if (squad.led && commander && isPlayerAt(side))
        {
            // From one player to another: the bots wait for what their leader says to it.
            Offer& offer = side.offers[squad.number];
            offer.open = offer.human = true;
            offer.asked = fromOrder(side.number, lies.commanderOrder, lies.commanderPlace);
            offer.id = lies.commanderOrder;
            offer.at = lies.commanderPlace;
            offer.since = time;
        }
        if (!squad.bots)
            continue;
        if (squad.led)
        {
            if (leader && goesWithCall(side, squad.number, lies, time))
                desk()->clearLeaderOrder(side.number, squad.number);
            else if (leader)
            {
                endStances(side.number, squad.number, time);
                // His yes to what his commander wants is an order of his as well, and means what that one has meant.
                const std::map<int, Offer>::const_iterator offer = side.offers.find(squad.number);
                const bool taken = offer != side.offers.end() && offer->second.human && offer->second.id == lies.leaderOrder && flat(offer->second.at, lies.leaderPlace) < 1.0f;
                give(side.number, squad.number, -1, RankLeader, side.leaders[squad.number].player,
                     taken ? offer->second.asked : fromOrder(side.number, lies.leaderOrder, lies.leaderPlace, side.leaders[squad.number].player), time);
                says(speakerOf(side.number, squad.number), true, false);
            }
        }
        else if (commander && isPlayerAt(side))
        {
            const Asked asked = fromOrder(side.number, lies.commanderOrder, lies.commanderPlace);
            const char* const why = give(side.number, squad.number, -1, RankCommander, side.player, asked, time);
            answersCommander(side.number, squad.number, asked.kind, !*why);
            side.noTeller[squad.number] = time;
        }
    }
}

// What the players who lead a squad say to the order that lies with it.
void hearReplies(Side& side, const std::vector<Squad>& squads, double time)
{
    for (std::map<int, Offer>::iterator it = side.offers.begin(); it != side.offers.end(); ++it)
    {
        Offer& offer = it->second;
        if (!offer.open)
            continue;
        const int number = it->first;
        const Squad* squad = 0;
        for (std::size_t i = 0; i < squads.size(); ++i)
            squad = squads[i].number == number && squads[i].led ? &squads[i] : squad;
        if (!squad)
        {
            offer.open = false;             // he is gone, or leads no more: they are told like the others
            continue;
        }
        command::SquadOrders lies;
        desk()->ordersOf(side.number, number, lies);
        OfferFacts facts;
        facts.lies = lies.byCommander && lies.commanderOrder == offer.id && flat(lies.commanderPlace, offer.at) < 1.0f;
        // HudQuestionManager: a yes makes it the order of the leader to his squad, and takes that of the commander away.
        facts.taken = lies.commanderTaken || (!facts.lies && lies.byLeader && lies.leaderOrder == offer.id && flat(lies.leaderPlace, offer.at) < 1.0f);
        facts.since = time - offer.since;
        facts.longest = offer.human ? 0.0 : tuning().Command_offers;
        const Reply reply = replyOf(facts);
        if (reply == ReplyWaits)
            continue;
        offer.open = false;
        offer.next = time + offerRest(reply);
        const int leader = side.leaders[number].player;
        say(LogCommander, "side %d: squad %d: player %d %s the order: %s %s", side.number, number, leader,
            reply == ReplyTaken ? "takes" : reply == ReplyDeclined ? "turns down" : "does not answer", kindName(offer.asked.kind), offer.asked.target.c_str());
        const std::map<int, Slot>::const_iterator runs = slots.find(keyOfSquad(side.number, number));
        const bool his = runs != slots.end() && !runs->second.over() && runs->second.told.rank == RankLeader && runs->second.told.goal == offer.asked.goal;
        if (reply == ReplyTaken && his)
            continue;                       // hearOrders() has heard him say so
        if (reply == ReplyTaken)
        {
            endStances(side.number, number, time);
            offer.asked.why = "that of his commander, and he has said yes";
            give(side.number, number, -1, RankLeader, leader, offer.asked, time);
        }
        else if (!offer.human)
        {
            const Barred barred = {keyOfSquad(side.number, number), offer.job.kind, offer.job.goal, time + (reply == ReplyDeclined ? 180.0 : 90.0)};
            side.barred.push_back(barred);
            if (reply == ReplyNone)
                desk()->clearCommanderOrder(side.number, number);
        }
    }
}

int stanceOf(int player)
{
    const std::map<int, int>::const_iterator it = stances.find(player);
    return it == stances.end() ? static_cast<int>(command::StanceFree) : it->second;
}

const char* takeStance(int side, int squad, int bot, int leader, int stance, double time)
{
    Bot* const one = botOf(bot);
    if (!one)
        return "nobody";
    stances[bot] = stance;
    if (stance == command::StanceFree)
    {
        stances.erase(bot);
        callOff(keyOfBot(one), "free", time);
        return "";
    }
    Asked asked;
    asked.at = one->getPlayer() && selfOf(one) ? standsAt(selfOf(one)) : asked.at;
    asked.radius = 6.0f;
    asked.target = "his_leader";
    asked.leader = leader;
    if (stance == command::StanceHold)
    {
        asked.kind = MissionHold;
        asked.target = "his_place";
        asked.leader = -1;
        asked.radius = 10.0f;
    }
    else if (stance == command::StanceRegroup)
    {
        asked.kind = MissionTransport;
        asked.seconds = 60.0;
        asked.radius = 12.0f;
    }
    else
    {
        asked.kind = MissionFollow;
        asked.radius = stance == command::StanceMount ? 4.0f : 8.0f;
    }
    if (asked.leader < 0 && stance != command::StanceHold)
        return "nobody";
    asked.why = std::string("stance ") + command::stanceName(stance);
    return give(side, squad, bot, RankStance, leader, asked, time);
}

// Into an empty vehicle that their leader has pointed at: as many as it has seats for, the nearest first, and one seat is for him when he stands beside it. The
// others are to be with him. 0: nothing stands there that they could take.
const char* boards(Side& side, const command::PlayerOrder& said, const Vec3& at, int leader, double time)
{
    Vec3 where = at;
    int seats = 0;
    std::vector<std::pair<float, Bot*> > bots;
    SquadCoordinator* const all = said.squad > 0 ? SquadManager::m_instance->getSquadFromId(said.squad, said.team) : 0;
    const unsigned int ride = all ? emptyRide(said.team, at, tuning().Orders_rideReach, where, seats) : kNobody;
    Information* const whole = ride == kNobody ? 0 : informationManager->getInformation(ride);
    if (!whole)
        return 0;
    for (int m = 0; m < all->getNumberOfSquadMembers(); ++m)
    {
        SquadMember* const member = all->getSquadMember(m);
        if (!member->isBot() || (said.order.who != command::kEveryone && member->getPlayerId() != said.order.who))
            continue;
        Information* const own = isUp(member->getPlayer()) ? infoOf(member->getPlayer(), said.team) : 0;
        const float away = !own ? 1e6f : flat(own->getPosition(), where) + (own->isOfType(ITSoldier) ? 0.0f : 500.0f);          // who rides in something else comes last
        bots.push_back(std::make_pair(away, member->getBot()));
    }
    if (bots.empty())
        return "nobody";
    IAIPlayer* const he = players()->getPlayerFromId(leader);
    Information* const his = isUp(he) ? infoOf(he, said.team) : 0;
    if (his && his->isOfType(ITSoldier) && seats > 1 && flat(his->getPosition(), where) < 40.0f)
        --seats;
    std::sort(bots.begin(), bots.end(), [](const std::pair<float, Bot*>& a, const std::pair<float, Bot*>& b) { return a.first < b.first; });
    const char* why = "";
    for (std::size_t i = 0; i < bots.size(); ++i)
    {
        const int player = bots[i].second->getPlayerId();
        if (static_cast<int>(i) >= seats)
        {
            takeStance(said.team, said.squad, player, leader, command::StanceMount, time);
            continue;
        }
        Asked asked;
        asked.kind = MissionBoard;
        asked.at = where;
        asked.radius = 6.0f;
        asked.vehicle = ride;
        asked.vehicleId = whole->getObjectId();
        asked.target = "a_vehicle";
        asked.why = "their leader has pointed at " + whole->getName();
        stances[player] = command::StanceMount;
        freesFrom(static_cast<BotMain*>(bots[i].second), "his leader sends him into another one");
        why = give(said.team, said.squad, player, RankStance, leader, asked, time);
    }
    for (std::size_t i = 0; i < bots.size(); ++i)
    {
        const std::map<int, Slot>::iterator slot = slots.find(keyOfBot(bots[i].second));
        if (slot != slots.end())
            slot->second.everybody = said.order.who == command::kEveryone;
    }
    if (said.order.who == command::kEveryone)
    {
        endSquadOrder(said.team, said.squad, time);
        Called& call = side.called[said.squad];
        call.time = time;
        call.at = where;
    }
    says(bots[0].second, !*why, false);
    return why;
}

// For the console, which is nobody: the leader of the squad.
int leaderFor(const command::PlayerOrder& said)
{
    SquadCoordinator* const all = said.player >= 0 || said.squad < 1 ? 0 : SquadManager::m_instance->getSquadFromId(said.squad, said.team);
    return all && all->getSquadLeaderIndex() >= 0 && all->getSquadLeaderIndex() < all->getNumberOfSquadMembers()
               ? all->getSquadLeader()->getPlayerId() : said.player;
}

const char* obey(const command::PlayerOrder& said, double time)
{
    Side& side = sides[said.team - 1];
    const int leader = leaderFor(said);
    const command::Order& order = said.order;
    const Vec3 at = {order.x, order.y, order.z};
    static const int ids[command::kJobs] = {0, 4, 5, 6, 8, 7, 4, 4, 6, 4};  // command::Job to SquadOrder::orderId
    if (order.kind == command::OrderToSquad)
    {
        if (order.job == command::JobNone)
        {
            callOff(keyOfSquad(said.team, said.squad), "free", time);
            return "";
        }
        if (!order.hasPlace)
            return "place";
        Asked asked = fromOrder(said.team, ids[order.job], at, said.commands ? -1 : said.player);
        if ((order.job == command::JobDestroy || order.job == command::JobRepair) && asked.object == kNobody && asked.kind != MissionHunt)
            return "object";
        side.noTeller[said.squad] = time;
        if (!said.commands)
            endStances(said.team, said.squad, time);
        const char* const no = give(said.team, said.squad, -1, said.commands ? RankCommander : RankLeader, said.player, asked, time);
        if (said.commands)
            answersCommander(said.team, said.squad, asked.kind, !*no);
        else
            says(speakerOf(said.team, said.squad), !*no, false);
        return no;
    }
    if (order.kind == command::OrderToBot)
    {
        Bot* const bot = botOf(order.who);
        if (!bot || isPosted(bot))
            return "nobody";
        if (order.job == command::JobNone)
        {
            stances.erase(order.who);
            callOff(keyOfBot(bot), "free", time);
            return "";
        }
        if (order.job == command::JobFollow || order.job == command::JobTransport)
        {
            const char* const no = takeStance(said.team, said.squad, order.who, leader,
                                              order.job == command::JobFollow ? command::StanceFollow : command::StanceMount, time);
            says(bot, !*no, false);
            return no;
        }
        if (!order.hasPlace)
            return "place";
        Asked asked = fromOrder(said.team, ids[order.job], at, leader);
        if ((order.job == command::JobDestroy || order.job == command::JobRepair) && asked.object == kNobody && asked.kind != MissionHunt)
            return "object";
        stances.erase(order.who);
        const char* const no = give(said.team, said.squad, order.who, RankStance, said.player, asked, time);
        says(bot, !*no, false);
        return no;
    }
    if (order.kind == command::OrderStance && order.stance == command::StanceMount && order.hasPlace)
        if (const char* const why = boards(side, said, at, leader, time))
            return why;                     // else into what he sits in
    if (order.kind == command::OrderStance || order.kind == command::OrderRole)
    {
        SquadCoordinator* const all = said.squad > 0 ? SquadManager::m_instance->getSquadFromId(said.squad, said.team) : 0;
        const char* why = "nobody";
        for (int m = 0; all && m < all->getNumberOfSquadMembers(); ++m)
        {
            SquadMember* const member = all->getSquadMember(m);
            if (!member->isBot() || (order.who != command::kEveryone && member->getPlayerId() != order.who))
                continue;
            if (order.kind == command::OrderRole)
            {
                if (order.role < 0)
                    roles.erase(member->getPlayerId());
                else
                    roles[member->getPlayerId()] = order.role;
                say(LogCommander, "side %d: bot %d comes back with kit %d", said.team, member->getPlayerId(), order.role);
                why = "";
            }
            else
            {
                why = takeStance(said.team, said.squad, member->getPlayerId(), leader, order.stance, time);
                const std::map<int, Slot>::iterator his = slots.find(keyOfBot(member->getBot()));
                if (!*why && his != slots.end())
                    his->second.everybody = order.who == command::kEveryone;
            }
        }
        if (order.kind == command::OrderStance && !*why)
            says(order.who == command::kEveryone ? speakerOf(said.team, said.squad) : botOf(order.who), true, false);
        if (order.kind == command::OrderStance && order.who == command::kEveryone && !*why && order.stance != command::StanceFree)
        {
            endSquadOrder(said.team, said.squad, time);
            IAIPlayer* const he = players()->getPlayerFromId(leader);
            Information* const his = he ? infoOf(he, said.team) : 0;
            Called& call = side.called[said.squad];
            call.time = his || order.hasPlace ? time : -1000.0;
            call.at = order.hasPlace || !his ? at : his->getPosition();
        }
        return why;
    }
    if (order.kind == command::OrderAsk)
    {
        Request request;
        request.asset = order.asset;
        for (int i = 0; !order.own.empty() && i < static_cast<int>(desk()->assets().size()); ++i)
            request.asset = desk()->assets()[i].id == order.own ? i : request.asset;
        if (request.asset < 0)
            return "none";
        request.squad = said.squad;
        request.at = at;
        request.player = true;
        request.since = time;
        request.answerAt = time + 1.5;
        side.requests.push_back(request);
        return "";
    }
    if (order.kind == command::OrderFirst)
    {
        side.first = order.post;
        side.firstUntil = time + 180.0;
        side.nextThink = 0.0;
        return "";
    }
    if (order.kind == command::OrderAdvice)
    {
        for (std::size_t i = 0; i < side.advice.size(); ++i)
        {
            if (side.advice[i].number != order.number)
                continue;
            const Advice advice = side.advice[i];
            side.advice.erase(side.advice.begin() + i);
            say(LogCommander, "side %d: advice %d %s", said.team, advice.number, order.yes ? "is taken" : "is turned down");
            if (!order.yes)
            {
                const Barred barred = {keyOfSquad(said.team, advice.squad), advice.job.kind, advice.job.goal, time + 120.0};
                side.barred.push_back(barred);
                return "";
            }
            Asked asked = askFor(said.team, advice.job.kind, advice.job.goal);
            asked.why = "his advice, " + advice.why;
            side.noTeller[advice.squad] = time;
            const char* const why = asked.kind == MissionNone ? "place" : give(said.team, advice.squad, -1, RankCommander, said.player, asked, time);
            if (!*why)
                echo(slots[keyOfSquad(said.team, advice.squad)]);
            return why;
        }
        return "nobody";
    }
    if (order.kind == command::OrderAsset)
    {
        int asset = order.asset;                // docs/command-assets.md: one of the mod has a name
        for (int i = 0; !order.own.empty() && i < static_cast<int>(desk()->assets().size()); ++i)
            asset = desk()->assets()[i].id == order.own ? i : asset;
        const char* const why = asset < 0 ? "none" : !order.way.empty() && !command::canRoute(desk()->assets()[asset]) ? "place"
                              : desk()->useAsset(said.team, asset, at, order.notches, order.follows, order.heading, order.way, order.pick);
        say(LogCommander, "side %d: a player wants %s at %.0f/%.0f: %s", said.team, asset < 0 ? order.own.c_str() : calledAsset(asset).c_str(), at.x, at.z, why ? why : "on its way");
        if (!why && (asset == command::AssetArtillery || desk()->assets()[asset].kind == command::KindStrike))
            SquadManager::m_instance->incomingArtillery(at, said.team);
        return why ? why : "";
    }
    return "nonsense";
}

void hearLines(double time)
{
    // docs/squads.md, "Marks": his mates look there, as if they had heard something.
    command::Pointed pointed;
    for (int i = 0; i < 16 && desk()->nextPoint(pointed); ++i)
    {
        Vec3 at = pointed.at;
        at.y += kOrigin;
        tellSquad(keyOfSquad(pointed.team, pointed.squad), at, true);
        say(LogCommander, "side %d: squad %d is shown a place at %.0f/%.0f%s", pointed.team, pointed.squad, at.x, at.z, pointed.kind == 1 ? ", danger" : "");
    }
    command::PlayerOrder said;
    for (int i = 0; i < 40 && desk()->nextOrder(said); ++i)
    {
        const char* const why = said.refused ? said.refused : obey(said, time);
        if (*why && said.refused)
            say(LogCommander, "side %d: player %d: '%s' is refused: %s", said.team, said.player, command::write(said.order).c_str(), why);
        else if (*why)
        {
            say(LogCommander, "side %d: player %d: '%s' is refused: %s", said.team, said.player, command::write(said.order).c_str(), why);
            desk()->refuse(said.player, command::refusedName(said.order).c_str(), why);
        }
        else
            say(LogCommander, "side %d: player %d says '%s'", said.team, said.player, command::write(said.order).c_str());
    }
}

// ---- the post

int menOf(int side)
{
    int count = 0;
    const std::vector<IAIPlayer*>& all = players()->getAllPlayers();
    for (std::size_t i = 0; i < all.size(); ++i)
        count += all[i] && all[i]->getSide() == side ? 1 : 0;
    return count;
}

// Somebody who leads nobody, from the squad that can best do without him, on foot and not far from there. Who is dead comes back
// to life there (spawnsAt).
int spare(const std::vector<Squad>& squads, const Vec3& there)
{
    int best = -1;
    float most = -1e9f;
    for (std::size_t i = 0; i < squads.size(); ++i)
    {
        const Squad& squad = squads[i];
        for (int m = 0; m < squad.all->getNumberOfSquadMembers(); ++m)
        {
            SquadMember* const member = squad.all->getSquadMember(m);
            const bool up = isUp(member->getPlayer());
            Information* const info = up && member->isBot() ? selfOf(member->getBot()) : 0;
            const float worth = squad.bots * 4.0f + (squad.humans ? 0.0f : 2.0f) - (info ? flat(info->getPosition(), there) : 60.0f) / 40.0f
                                - (info && !info->isOfType(ITSoldier) ? 30.0f : 0.0f);
            if (!member->isBot() || member->isSquadLeader() || desk()->isKept(member->getPlayerId()) || isOnHisOwn(member->getBot())
                || static_cast<BotMain*>(member->getBot())->isDeactivated() || worth <= most)
                continue;
            most = worth;
            best = member->getPlayerId();
        }
    }
    return best;
}

// Where the commander stands: at an installation that lets him see, else at his guns, else in his base; not where they fight.
bool placeOfPost(const Side& side, const std::vector<Known>& enemies, Vec3& at, std::string& name)
{
    const std::vector<Objective>& all = objectives();
    float least = 1e9f;
    const std::string stands = name;
    const auto offer = [&](const Vec3& there, const std::string& called, float cost)
    {
        cost += 3.0f * countNear(enemies, there, 70.0f) - (called == stands ? 4.0f : 0.0f);
        for (std::size_t i = 0; i < all.size(); ++i)
            if (all[i].action == ObjectiveTake && isOpen(all[i]) && flat(orderPlace(all[i], 0, side.number), there) < 90.0f)
                cost += isOurs(all[i], side.number) ? 2.0f : 8.0f;
        if (cost >= least)
            return;
        least = cost;
        at = there;
        name = called;
    };
    for (std::size_t p = 0; p < posts.size(); ++p)
        if (posts[p].side == side.number && !posts[p].destroyed)
            offer(posts[p].at, nameOfPost(posts[p], side.number), posts[p].post == command::PostSatellite ? 0.0f : posts[p].post == command::PostUav ? 1.0f : 2.0f);
    for (std::size_t i = 0; i < all.size(); ++i)
        if (all[i].action == ObjectiveTake && isOurs(all[i], side.number))
            offer(orderPlace(all[i], 0, side.number), all[i].name, isOpen(all[i]) ? 8.0f : 3.0f);
    return least < 1e9f;
}

void keepPost(Side& side, const std::vector<Squad>& squads, const std::vector<Known>& enemies, double time)
{
    const int now = desk()->commanderOf(side.number);
    if (side.post >= 0 && now != side.post)
    {
        // Relieved: by a player, or by the round that is over.
        say(LogCommander, "side %d: bot %d leaves the post%s", side.number, side.post, now >= 0 ? ", a player has it" : "");
        if (Bot* const bot = botOf(side.post))
            slots.erase(keyOfBot(bot));
        side.post = -1;                     // before the next line: he is one of the others again
        SquadManager::m_instance->leaveStaff(side.number);
        side.freeSince = time;
    }
    if (now != side.player)
    {
        side.player = now;
        side.freeSince = now < 0 ? time : -1.0;
        if (now >= 0 && !botOf(now))
            say(LogCommander, "side %d: player %d takes the post; the AI %s", side.number, now,
                tuning().Command_assist < 1.0f ? "says nothing" : tuning().Command_assist < 2.0f ? "proposes" : tuning().Command_assist < 3.0f
                    ? "fills in what he leaves" : "decides");
    }
    Bot* const holder = botOf(now);
    if (holder && static_cast<BotMain*>(holder)->isDeactivated())
    {
        desk()->leavePost(side.number);     // seen as relieved the next time
        return;
    }
    PostFacts facts;
    facts.wanted = tuning().Command_seat > 0.0f;
    facts.taken = now >= 0;
    facts.byPlayer = isPlayerAt(side);
    facts.electing = desk()->isElecting(side.number);
    if (side.freeSince < 0.0 && now < 0)
        side.freeSince = time;
    facts.free = now < 0 ? time - side.freeSince : 0.0;
    facts.wait = tuning().Command_wait;
    facts.men = menOf(side.number);
    facts.least = static_cast<int>(tuning().Command_seatFrom);
    const PostWord word = postWord(facts);
    if (word == PostLeave)
        desk()->leavePost(side.number);
    if (word != PostTake)
        return;
    Asked asked;
    asked.kind = MissionHold;
    asked.radius = 14.0f;
    const bool place = placeOfPost(side, enemies, asked.at, asked.target);
    const int bot = spare(squads, asked.at);
    side.freeSince = time;                  // whatever comes of it, not again at once
    if (bot < 0 || !desk()->takePost(side.number, bot))
    {
        say(LogCommander, "side %d: nobody can take the post", side.number);
        return;
    }
    SquadManager::m_instance->joinStaff(bot, side.number);
    side.post = side.player = bot;
    if (!place)
    {
        Information* const info = selfOf(botOf(bot));
        asked.at = info ? info->getPosition() : asked.at;
        asked.target = "where_he_is";
    }
    asked.why = "he takes the post of commander";
    give(side.number, 0, bot, RankBrain, -1, asked, time);
}

// The commander moves on when the place he stands at is gone, or fought over.
void movePost(Side& side, const std::vector<Known>& enemies, double time)
{
    Bot* const bot = botOf(side.post);
    if (!bot)
        return;
    const std::map<int, Slot>::iterator slot = slots.find(keyOfBot(bot));
    Asked asked;
    asked.kind = MissionHold;
    asked.radius = 14.0f;
    asked.why = "the post";
    if (slot != slots.end())
        asked.target = slot->second.target;
    if (!placeOfPost(side, enemies, asked.at, asked.target))
        return;
    if (slot == slots.end() || slot->second.over() || slot->second.target != asked.target)
        give(side.number, 0, side.post, RankBrain, -1, asked, time);
}

// ---- who has no squad on the server, or another one than the AI thinks

void musterSquads(Side& side)
{
    const int count = IBotManager::instance->getBotCount();
    for (int i = 0; i < count; ++i)
    {
        Bot* const bot = IBotManager::instance->getBot(i);
        if (!bot || static_cast<BotMain*>(bot)->isDeactivated() || bot->getSide() != side.number || !isUp(bot->getPlayer())
            || bot->getPlayerId() == desk()->commanderOf(side.number))
            continue;
        if (SquadManager::m_instance->settle(bot->getPlayerId(), side.number, desk()->squadOf(bot->getPlayerId())))
            say(LogCommander, "side %d: bot %d had no squad, joins squad %d", side.number, bot->getPlayerId(), desk()->squadOf(bot->getPlayerId()));
    }
}

void lookAtLeaders(Side& side, double time)
{
    const int count = static_cast<IAIGame*>(CommonSingletonServer::m_iaiGame)->getMaxNumberOfSquads() - 1;
    for (int i = 1; i <= count; ++i)
    {
        SquadCoordinator* const all = SquadManager::m_instance->getSquadFromId(i, side.number);
        SquadMember* const leads = all && all->getSquadLeaderIndex() >= 0 && all->getSquadLeaderIndex() < all->getNumberOfSquadMembers()
                                       ? all->getSquadLeader() : 0;
        if (!leads || leads->isBot())
        {
            side.leaders.erase(i);
            continue;
        }
        Leader& leader = side.leaders[i];
        if (leader.player != leads->getPlayerId())
        {
            leader = Leader();
            leader.player = leads->getPlayerId();
            leader.seen = time;
            // What the commander had told them before he came is put to him anew.
            const std::map<int, Slot>::const_iterator runs = slots.find(keyOfSquad(side.number, i));
            if (runs != slots.end() && !runs->second.over() && runs->second.told.rank < RankLeader)
                callOff(keyOfSquad(side.number, i), "leader", time);
            side.offers.erase(i);
        }
        if (isUp(leads->getPlayer()))
            leader.seen = time;
        const bool away = isAway(time - leader.seen, tuning().Command_leader);
        if (away == leader.away)
            continue;
        leader.away = away;
        const std::map<int, Slot>::const_iterator told = slots.find(keyOfSquad(side.number, i));
        say(LogCommander, "side %d: squad %d: its leader, player %d, %s", side.number, i, leader.player,
            away ? "has been gone for a while: the bots go on by themselves" : "is back: they are his again");
        if (!away && told != slots.end() && told->second.told.rank < RankLeader)
            callOff(keyOfSquad(side.number, i), "leader", time);
    }
}

// ---- assets

void sight(Side& side, const std::vector<Squad>& squads, double time)
{
    std::vector<command::Sighting> all;
    desk()->sightings(side.number, all);
    int wide = 0, told = 0;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        const command::Sighting& one = all[i];
        std::map<int, Known>::iterator known = side.seen.find(one.player);
        const bool again = known != side.seen.end() && time - known->second.time < 6.0;
        const Known now = {one.at, time, one.soldier};
        side.seen[one.player] = now;
        wide += one.wide ? 1 : 0;
        // What the drone sees is on everybody's map. What only he sees he tells the nearest squad, once.
        for (std::size_t s = 0; s < squads.size(); ++s)
            if (squads[s].facts.men > 0 && flat(squads[s].facts.at, one.at) < (one.wide ? 110.0f : 150.0f) && (!one.wide || !again))
            {
                tellSquad(squads[s].facts.key, one.at, one.soldier);
                ++told;
            }
    }
    if (!all.empty() && sayDue(0xC0110000u + side.number, 8.0))
        say(LogCommander, "side %d: %d enemies in sight from above, %d of them only by the scan; %d told to a squad nearby", side.number,
            static_cast<int>(all.size()), wide, told);
    for (std::map<int, Known>::iterator it = side.seen.begin(); it != side.seen.end();)
        if (time - it->second.time > 60.0)
            side.seen.erase(it++);
        else
            ++it;
}

// Metres from there to the nearest of ours, now or when the shells come down.
float nearestFriend(int side, const Vec3& at, float seconds)
{
    float least = 1e6f;
    const std::vector<IAIPlayer*>& all = players()->getAllPlayers();
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        IAIPlayer* const player = all[i];
        if (!player || player->getSide() != side || !player->getIsAlive())
            continue;
        Information* const info = infoOf(player, side);
        if (!info || (info->isOfType(ITAir) && info->getPosition().y > at.y + 40.0f))
            continue;
        const Vec3 here = info->getPosition();
        const Vec3 speed = info->getMobile() ? info->getMobile()->getSpeed() : Vec3{0.0f, 0.0f, 0.0f};
        least = std::min(least, beside(at, here, ahead(here, speed, seconds)));
    }
    return least;
}

struct Strike { Vec3 at; float worth; StrikeFacts facts; std::string on; };

StrikeFacts strikeAt(int side, const Vec3& at, const std::vector<Known>& enemies, bool asked, double time)
{
    StrikeFacts facts;
    float ages = 0.0f;
    int count = 0;
    for (std::size_t i = 0; i < enemies.size(); ++i)
    {
        if (flat(enemies[i].at, at) > tuning().Command_blast)
            continue;
        (enemies[i].soldier ? facts.men : facts.vehicles) += 1;
        facts.spread = std::max(facts.spread, flat(enemies[i].at, at));
        ages += static_cast<float>(time - enemies[i].time);
        ++count;
    }
    facts.age = count ? ages / count : 0.0f;
    const std::vector<Objective>& all = objectives();
    for (std::size_t i = 0; i < all.size() && !facts.held; ++i)
        if (isOpen(all[i]) && all[i].action == ObjectiveTake && !isOurs(all[i], side) && flat(all[i].place, at) < all[i].radius + 25.0f)
            facts.held = facts.men;
    // From the first moment of a round everybody of theirs stands where he has come in, which is worth more than any fight.
    float nearest = tuning().Command_spares;
    for (std::size_t i = 0; i < all.size(); ++i)
        if (all[i].action == ObjectiveTake && flat(all[i].place, at) < nearest)
        {
            nearest = flat(all[i].place, at);
            facts.spared = all[i].home == 3 - side && isOurs(all[i], 3 - side);
        }
    facts.asked = asked;
    facts.friendly = nearestFriend(side, at, tuning().Command_flight);
    // Nor on those who will have got there meanwhile.
    for (std::map<int, Slot>::const_iterator it = slots.begin(); it != slots.end(); ++it)
        if (it->second.side == side && !it->second.over() && flat(it->second.told.mission.place, at) < tuning().Command_safe + 15.0f
            && it->second.metres - tuning().Command_safe < it->second.speed * tuning().Command_flight * 0.6f)
            facts.friendly = std::min(facts.friendly, std::min(it->second.metres, tuning().Command_safe - 1.0f));
    return facts;
}

Strike bestStrike(int side, const std::vector<Known>& enemies, double time)
{
    Strike best = {{0.0f, 0.0f, 0.0f}, 0.0f, StrikeFacts(), ""};
    StrikeRules rules;
    rules.safe = tuning().Command_safe;
    rules.least = tuning().Command_strike;
    for (std::size_t i = 0; i < enemies.size(); ++i)
    {
        const StrikeFacts facts = strikeAt(side, enemies[i].at, enemies, false, time);
        const Side& own = sides[side == 2];
        const float worth = strikeWorth(facts, rules) * (time - own.struckAt < 180.0 && flat(own.struck, enemies[i].at) < 90.0f ? tuning().Command_again : 1.0f);
        if (worth <= best.worth)
            continue;
        best.at = enemies[i].at;
        best.worth = worth;
        best.facts = facts;
    }
    const std::vector<Objective>& all = objectives();
    for (std::size_t i = 0; i < all.size(); ++i)
        if (flat(all[i].place, best.at) < 80.0f)
            best.on = all[i].name;
    return best;
}

// What the two of them have sent into the air, and where.
struct Sent { int side; Vec3 at; double time; };
std::vector<Sent> sent;

// The other side has a drone over that place, or has just sent one. Both would look at the same fight at the same moment: whoever comes second takes another
// one, or waits until the sky is free.
bool flownOver(int side, const Vec3& at, double time)
{
    for (std::size_t i = sent.size(); i-- > 0;)
        if (time < sent[i].time || time - sent[i].time > 34.0)
            sent.erase(sent.begin() + i);
        else if (sent[i].side != side && flat(sent[i].at, at) < 220.0f)
            return true;
    return false;
}

bool use(Side& side, int asset, const Vec3& at, const char* why, double time, const std::vector<int>& notches = std::vector<int>(), int squad = 0,
         const std::vector<command::route::Place>& way = std::vector<command::route::Place>(), const std::string& pick = std::string())
{
    const char* const no = desk()->useAsset(side.number, asset, at, notches, squad, -1, way, pick);
    say(LogCommander, "side %d: %s%s%s at %.0f/%.0f, %s: %s", side.number, calledAsset(asset).c_str(), pick.empty() ? "" : " ", pick.c_str(), at.x, at.z, why, no ? no : "on its way");
    if (no)
        return false;
    side.lastUse[asset] = time;
    const int kind = desk()->assets()[asset].kind;
    if (kind == command::KindDrone || kind == command::KindRecon || kind == command::KindJam)
    {
        const Sent one = { side.number, at, time };
        sent.push_back(one);
    }
    if (asset == command::AssetArtillery || desk()->assets()[asset].kind == command::KindStrike)
    {
        SquadManager::m_instance->incomingArtillery(at, side.number);
        side.struck = at;
        side.struckAt = time;
    }
    return true;
}

// No two waits for his next salvo are alike: from 0.8 to 1.5 times Command.guns.
bool gunsRest(Side& side, int asset, double time)
{
    const float pace = tuning().Command_guns;
    return pace < 0.0f || time - side.lastUse[asset] < pace * (0.8f + 0.7f * chance(static_cast<unsigned int>(side.number), static_cast<unsigned int>(side.lastUse[asset] + 2000.0), 91));
}

bool isReadyNow(int side, int asset, const char** why = 0)
{
    command::AssetAnswer answer;
    desk()->assetOf(side, asset, answer);
    if (why)
        *why = answer.why;
    return answer.ready;
}

// It is not ready, and a player who leads a squad gets it as soon as it is; or what is ready would keep it from him.
bool isPromised(const Side& side, int asset)
{
    const std::vector<command::AssetSheet>& all = desk()->assets();
    const auto groupOf = [&all](int i) { return i >= 0 && i < static_cast<int>(all.size()) ? all[i].group : std::string(); };
    for (std::size_t i = 0; i < side.requests.size(); ++i)
        if (side.requests[i].promised && takesFrom(asset, groupOf(asset), side.requests[i].asset, groupOf(side.requests[i].asset)))
            return true;
    return false;
}

// Likewise, for what he does of his own accord: not while it is kept for the player at the post, or promised to one who leads a squad.
bool isReady(int side, int asset, const char** why = 0)
{
    return isReadyNow(side, asset, why) && !(asset < command::kMostAssets && sides[side - 1].his[asset]) && !isPromised(sides[side - 1], asset);
}

void keepForPlayer(Side& side, Say word, double time)
{
    for (int i = 0; i < command::kMostAssets && i < static_cast<int>(desk()->assets().size()); ++i)
    {
        const bool ready = isReadyNow(side.number, i);
        side.readyFrom[i] = !ready ? 0.0 : side.readyFrom[i] > 0.0 ? side.readyFrom[i] : time;
        side.his[i] = isHis(word, ready, side.readyFrom[i], time, tuning().Command_leaves) || (word == SayFills && desk()->holds(side.number, i));
    }
}

bool openSky(const Vec3& at) { return clearLine(above(at, 2.5f), above(at, 120.0f)); }

// What of the mod does the same, and can be had now: another strike, another crate, another vehicle. -1: nothing.
int likeIt(int side, int asset)
{
    const std::vector<command::AssetSheet>& all = desk()->assets();
    for (int i = command::kAssets; i < static_cast<int>(all.size()); ++i)
    {
        const int drop = all[i].kind == command::KindDrop ? desk()->dropKind(side, i) : -1;
        const bool same = asset == command::AssetArtillery ? all[i].kind == command::KindStrike
                        : asset == command::AssetCrate ? drop == command::DropSupplies : asset == command::AssetVehicle && drop == command::DropRide;
        if (same && isReadyNow(side, i))
            return i;
    }
    return -1;
}

// Its dials with one of them at that number, or as near as it goes, and the others as they stand.
std::vector<int> dialed(const command::AssetSheet& sheet, const char* name, float number)
{
    std::vector<int> all;
    for (std::size_t i = 0; i < sheet.dials.size(); ++i)
    {
        const command::Dial& dial = sheet.dials[i];
        const float to = std::max(dial.least, std::min(dial.most, number));
        all.push_back(dial.name == name && command::goes(dial) ? static_cast<int>((to - dial.least) / dial.step + 0.5f) : dial.start);
    }
    return all;
}

// Likewise with one of them at that word. Where there is none it is as the mod has written it.
std::vector<int> worded(const command::AssetSheet& sheet, const char* name, const std::string& word)
{
    std::vector<int> all;
    for (std::size_t i = 0; i < sheet.dials.size(); ++i)
    {
        int at = sheet.dials[i].start;
        for (std::size_t j = 0; sheet.dials[i].name == name && j < sheet.dials[i].notches.size(); ++j)
            at = sheet.dials[i].notches[j].name == word ? static_cast<int>(j) : at;
        all.push_back(at);
    }
    return all;
}

// What a dial of that name stands at by itself, else what is written, else `otherwise`.
float stands(const command::AssetSheet& sheet, const char* name, float written, float otherwise)
{
    for (std::size_t i = 0; i < sheet.dials.size(); ++i)
        if (sheet.dials[i].name == name && command::goes(sheet.dials[i]))
        {
            const float number = sheet.dials[i].start < 0 ? sheet.dials[i].own : sheet.dials[i].least + sheet.dials[i].step * static_cast<float>(sheet.dials[i].start);
            return number > 0.0f ? number : otherwise;
        }
    return written > 0.0f ? written : otherwise;
}

// The notches that make it do that: "blind", "shield" ... False: it cannot.
bool notchesFor(const command::AssetSheet& sheet, const std::string& effect, std::vector<int>& notches)
{
    notches.clear();
    bool found = false, has = false;
    for (std::size_t i = 0; i < sheet.dials.size(); ++i)
    {
        int at = sheet.dials[i].start;
        for (std::size_t j = 0; sheet.dials[i].name == "effect" && j < sheet.dials[i].notches.size(); ++j)
            if (sheet.dials[i].notches[j].name == effect)
            {
                at = static_cast<int>(j);
                found = true;
            }
        has = has || sheet.dials[i].name == "effect";
        notches.push_back(at);
    }
    return has ? found : sheet.effect == effect || ((sheet.effect.empty() || sheet.effect == "both") && (effect == "blind" || effect == "shield"));
}

// Which of the vehicles that can fall it is to be: the one that the squad has asked for, if it is there, else the one that serves it best. Empty: there is one at the most.
std::string rideFor(Side& side, const Request& request, const std::vector<Known>& enemies)
{
    std::vector<command::Ride> all;
    desk()->rides(side.number, all);
    if (all.size() < 2)
        return std::string();
    const std::string wish = request.player ? desk()->wishOf(side.number, request.squad) : std::string();
    FallFacts facts;
    for (std::size_t i = 0; i < enemies.size(); ++i)
        facts.armour += !enemies[i].soldier && flat(enemies[i].at, request.at) < 300.0f ? 1 : 0;
    const std::vector<Squad> squads = squadsOf(side.number);
    for (std::size_t i = 0; i < squads.size(); ++i)
        if (squads[i].number == request.squad)
            facts.men = std::max(1, squads[i].facts.men);
    std::string best;
    float most = -1000.0f;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        if (!all[i].ready)
            continue;
        if (!wish.empty() && command::drops::alike(all[i].vehicle, wish))
            return all[i].vehicle;
        const float worth = fallWorth(all[i].kind, all[i].remain, facts);
        if (worth > most)
        {
            most = worth;
            best = all[i].vehicle;
        }
    }
    return best;
}

// The leader who is a player reads what has become of what he asked for: a word of the refusals, "soon" or "comes".
void tellLeader(const Side& side, int squad, int asset, const char* why)
{
    const std::map<int, Leader>::const_iterator leader = side.leaders.find(squad);
    if (leader != side.leaders.end() && leader->second.player >= 0 && !botOf(leader->second.player))
        desk()->refuse(leader->second.player, calledAsset(asset).c_str(), why);
}

void deny(int side, int squad, int asset, const char* why)
{
    if (squad <= 0)
        return;
    tellLeader(sides[side - 1], squad, asset, why);
    const bool never = std::string(why) == "none" || std::string(why) == "destroyed" || std::string(why) == "flag";
    if (asset == command::AssetArtillery && never)
        engine()->ArtilleryUnavailable(side, squad);
    else if (asset == command::AssetArtillery)
        engine()->denyArtilleryRequest(side, squad);
    else if (asset == command::AssetDrone)
        engine()->denyUavRequest(side, squad);
    else if (asset == command::AssetCrate)
        engine()->denySupplyRequest(side, squad);
    else if (asset == command::AssetVehicle)
        engine()->denyVehicleDropRequest(side, squad);
    else
        desk()->answered(side, squad, asset);   // the game has no request for it
}

// False: he is to wait for it, and the request stays.
bool answer(Side& side, const Request& request, const std::vector<Known>& enemies, double time)
{
    const char* why = "";
    const char* const from = request.player ? "a player" : "its leader";
    bool ready = isReadyNow(side.number, request.asset, &why);
    int with = request.asset;
    if (!ready || (request.asset == command::AssetArtillery && !request.player && gunsRest(side, command::AssetArtillery, time)))
    {
        const int other = likeIt(side.number, request.asset);
        if (other >= 0)
        {
            with = other;
            ready = true;
        }
    }
    if (!ready && request.player)
    {
        command::AssetAnswer now;
        desk()->assetOf(side.number, request.asset, now);
        if (promises(true, now.why, now.left, tuning().Command_promise))
        {
            Request later = request;
            later.promised = true;
            later.answerAt = time + now.left + 0.5;
            if (!request.promised)
            {
                say(LogCommander, "side %d: %s at %.0f/%.0f, asked for by a player of squad %d: his in %.0f s", side.number, calledAsset(request.asset).c_str(),
                    request.at.x, request.at.z, request.squad, later.answerAt - time);
                tellLeader(side, request.squad, request.asset, "soon");
            }
            side.requests.push_back(later);
            return false;
        }
    }
    if (ready && !request.player && isPromised(side, with))
    {
        ready = false;                      // a player waits for that one
        why = "cooldown";
    }
    if (ready && !request.player && with == command::AssetArtillery && gunsRest(side, command::AssetArtillery, time))
    {
        ready = false;                      // his own pace; a player's request is worth every salvo
        why = "cooldown";
    }
    const int kind = desk()->assets()[request.asset].kind;
    if (ready && (request.asset == command::AssetArtillery || kind == command::KindStrike))
    {
        const StrikeFacts facts = strikeAt(side.number, request.at, enemies, true, time);
        StrikeRules rules;
        rules.safe = tuning().Command_safe;
        if (facts.friendly < rules.safe)
        {
            ready = false;
            why = "allies";
        }
        else if (!request.player && strikeWorth(facts, rules) < tuning().Command_strike)
        {
            ready = false;                  // a player may know better
            why = "nobody";
        }
    }
    if (ready && (request.asset == command::AssetCrate || request.asset == command::AssetVehicle || kind == command::KindDrop) && !openSky(request.at))
    {
        ready = false;
        why = "place";
    }
    char text[96];
    std::snprintf(text, sizeof(text), "asked for by %s of squad %d", from, request.squad);
    const std::string pick = ready && with == command::AssetVehicle ? rideFor(side, request, enemies) : std::string();
    std::vector<int> notches;                // what blinds a side blinds their maps first
    if (kind == command::KindJam && !notchesFor(desk()->assets()[with], "blind", notches))
        notches.clear();
    const std::vector<int> set = request.player && with == request.asset ? desk()->setOf(side.number, request.squad, request.asset) : std::vector<int>();
    if (!set.empty())
        notches = set;                       // as the player who leads that squad would like to have it
    if (ready && use(side, with, request.at, text, time, notches, with == command::AssetScan ? request.squad : 0, std::vector<command::route::Place>(), pick))
    {
        desk()->answered(side.number, request.squad, request.asset);
        if (request.player)
            tellLeader(side, request.squad, request.asset, "comes");
    }
    else
    {
        say(LogCommander, "side %d: squad %d asks for %s at %.0f/%.0f: refused, %s", side.number, request.squad, calledAsset(request.asset).c_str(),
            request.at.x, request.at.z, *why ? why : "cooldown");
        if (request.player)
            deny(side.number, request.squad, request.asset, *why ? why : "cooldown");
    }
    return true;
}

// What the bots who lead have asked the player who commands for. He says yes or no, or nobody waits for it any more.
void followShown(Side& side, double time)
{
    const double kWaits = 40.0;
    for (std::size_t i = 0; i < side.shown.size();)
    {
        const Shown one = side.shown[i];
        const bool stands = desk()->isWanted(side.number, one.squad, one.asset);
        if (stands && time - one.since < kWaits)
        {
            ++i;
            continue;
        }
        if (stands)
            desk()->answered(side.number, one.squad, one.asset);
        side.shown.erase(side.shown.begin() + i);
    }
}

// What a bot who leads would ask for: he sees what his squad needs. `his`: a player has the post, and is asked as a player's squad would ask him: for what he can send now, two
// things at once at the most, and the same squad for the same thing not again and again.
void askForSquads(Side& side, const std::vector<Squad>& squads, bool his, double time)
{
    const std::size_t kAtOnce = 2;
    const double kAgain = 90.0;
    followShown(side, time);
    for (std::size_t i = 0; i < squads.size(); ++i)
    {
        const Squad& squad = squads[i];
        if (!squad.facts.men || squad.led || !squad.some)
            continue;
        const SquadPlan* const plan = missionPlan(squad.facts.key);
        Request request;
        request.squad = squad.number;
        request.since = time;
        request.answerAt = time + 1.5 + 2.0 * chance(squad.facts.key, static_cast<unsigned int>(time), 71);
        int asset = -1;
        if (plan && plan->members > 1 && plan->threats.size() >= 2 && (plan->pressed || plan->mode == SquadGather)
            && plan->threats[0].sure && flat(plan->threats[0].place, squad.facts.at) > tuning().Command_safe)
        {
            asset = command::AssetArtillery;
            request.at = plan->threats[0].place;
        }
        else if (squad.facts.men > 1 && !squad.facts.busy && squad.health < 0.5f && squad.facts.speed < 5.0f)
        {
            asset = command::AssetCrate;
            request.at = squad.facts.at;
        }
        else if (squad.facts.men > 1 && !squad.facts.busy && squad.facts.speed < 5.0f && plan && !plan->owned && plan->length > tuning().Command_drop
                 && crewsServe() && !seatsNear(side.number, squad.facts.at, tuning().Board_furthest))
        {
            asset = command::AssetVehicle;
            request.at = squad.facts.at;
        }
        const char* why = "";
        if (asset < 0 || (!isReadyNow(side.number, asset, &why) && std::string(why) != "cooldown" && likeIt(side.number, asset) < 0))
            continue;
        double& last = side.asked[std::make_pair(squad.number, asset)];
        if (last > 0.0 && time - last < (his ? kAgain : 45.0))
            continue;
        if (his)
        {
            if (side.shown.size() >= kAtOnce || !isReadyNow(side.number, asset) || !desk()->asks(side.number, squad.number, asset, request.at))
                continue;
            last = time;
            const Shown one = { squad.number, asset, time };
            side.shown.push_back(one);
            say(LogCommander, "side %d: squad %d asks the player who commands for %s at %.0f/%.0f", side.number, squad.number, calledAsset(asset).c_str(), request.at.x, request.at.z);
            continue;                       // asksCommander() hears of it like of any other
        }
        last = time;
        request.asset = asset;
        side.requests.push_back(request);
    }
}

// Whether to look at it or to blind them there, and false tracks somewhere else: whatever of that he has, the craft of the game and those of the mod.
void fly(Side& side, const std::vector<Squad>& squads, const std::vector<Known>& enemies, double time)
{
    const std::vector<command::AssetSheet>& all = desk()->assets();
    int looks = -1;
    std::vector<int> jams;
    for (int i = 0; i < static_cast<int>(all.size()); ++i)
        if ((all[i].kind == command::KindDrone || all[i].kind == command::KindRecon || all[i].kind == command::KindJam) && isReady(side.number, i))
        {
            if (all[i].kind != command::KindJam)
                looks = looks < 0 && tuning().Command_drones >= 0.0f && time - side.lastUse[i] >= tuning().Command_drones ? i : looks;
            else if (tuning().Command_jams >= 0.0f && time - side.jammedAt >= tuning().Command_jams)
                jams.push_back(i);
        }
    if (looks < 0 && jams.empty())
        return;
    char why[160];
    std::vector<int> notches;
    const auto jamWith = [&](const char* effect) {
        for (std::size_t i = 0; i < jams.size(); ++i)
            if (notchesFor(all[jams[i]], effect, notches))
                return jams[i];
        return -1;
    };
    // A missile is on its way to one of ours, who is not so fast that he has left before it works.
    std::vector<command::Threat> threats;
    desk()->threats(side.number, threats);
    const int covers = jamWith("shield");
    for (std::size_t i = 0; covers >= 0 && i < threats.size(); ++i)
        if (time - threats[i].time < 5.0 && threats[i].speed < 40.0f)
        {
            std::snprintf(why, sizeof(why), "to cover one of ours there whom a missile has found, squad %d", threats[i].squad);
            if (use(side, covers, threats[i].at, why, time, notches, threats[i].squad))
                side.jammedAt = time;
            return;
        }
    // The place that somebody is about to attack, or that is attacked.
    float best = 0.35f;
    bool blinds = false;
    const Slot* over = 0;
    std::vector<std::pair<float, const Slot*> > worth;      // what there is to see, and where
    const int blind = jamWith("blind");
    for (std::map<int, Slot>::const_iterator it = slots.begin(); it != slots.end(); ++it)
    {
        const Slot& slot = it->second;
        if (slot.side != side.number || slot.over() || slot.bot >= 0 || slot.metres > 260.0f || flownOver(side.number, slot.told.mission.place, time))
            continue;
        FlightFacts facts;
        facts.takes = slot.told.mission.kind == MissionTake || slot.told.mission.kind == MissionDestroy;
        facts.engaged = slot.outcome == OutcomeEngaged;
        facts.metres = slot.metres;
        facts.known = countNear(enemies, slot.told.mission.place, 100.0f);
        const float sees = looks >= 0 ? lookWorth(facts) : 0.0f, dark = blind >= 0 ? blindWorth(facts) : 0.0f;
        if (sees > 0.35f && !facts.engaged)
            worth.push_back(std::make_pair(sees, &slot));
        if (std::max(sees, dark) > best)
        {
            best = std::max(sees, dark);
            blinds = dark > sees;
            over = &slot;
        }
    }
    if (!over)
        return;
    // Now and then they shall look the other way instead: at a place of theirs far from there.
    const int tracks = jamWith("decoys");
    const std::vector<Objective>& places = objectives();
    if (tracks >= 0 && over->metres < 200.0f && chance(static_cast<unsigned int>(over->told.mission.id), static_cast<unsigned int>(time), 73) < 0.25f)
        for (std::size_t i = 0; i < places.size(); ++i)
            if (isOpen(places[i]) && places[i].action == ObjectiveTake && !isOurs(places[i], side.number) && flat(places[i].place, over->told.mission.place) > 250.0f)
            {
                std::snprintf(why, sizeof(why), "false tracks by %s while squad %d %s %s", places[i].name.c_str(), over->squad, kindName(over->told.mission.kind), over->target.c_str());
                if (use(side, tracks, places[i].place, why, time, notches))
                    side.jammedAt = time;
                return;
            }
    const Vec3 at = over->told.mission.place;
    std::snprintf(why, sizeof(why), "%s %s, squad %d %s it from %.0f m, %d enemies known there", blinds ? "to jam their maps by" : "over", over->target.c_str(), over->squad,
                  kindName(over->told.mission.kind), over->metres, countNear(enemies, at, 100.0f));
    if (blinds)
    {
        jamWith("blind");                       // its notches: decoys may have been asked for since
        if (use(side, blind, at, why, time, notches))
            side.jammedAt = time;
    }
    else
    {
        const command::AssetSheet& sheet = all[looks];
        WayFacts facts;
        facts.place = at;
        facts.metres = over->metres;
        facts.engaged = over->outcome == OutcomeEngaged;
        for (std::size_t i = 0; i < squads.size(); ++i)
            facts.squad = squads[i].number == over->squad ? squads[i].facts.at : facts.squad;
        float most = 0.0f;
        for (std::size_t i = 0; i < worth.size(); ++i)
            if (worth[i].second != over && worth[i].first > most && flat(worth[i].second->told.mission.place, at) > 120.0f)
            {
                most = worth[i].first;
                facts.other = true;
                facts.second = worth[i].second->told.mission.place;
            }
        facts.reach = stands(sheet, "speed", sheet.speed, command::route::kSpeed) * stands(sheet, "duration", sheet.duration, 30.0f);
        bool back = false;
        const std::vector<Vec3> places = command::canRoute(sheet) ? lookWay(facts, back) : std::vector<Vec3>();
        std::vector<command::route::Place> way;
        for (std::size_t i = 0; i < places.size(); ++i)
        {
            command::route::Place one;
            one.x = places[i].x;
            one.z = places[i].z;
            way.push_back(one);
        }
        if (way.size() > 1 && use(side, looks, places[0], (std::string(why) + (back ? ", and back from the next one" : ", from the squad on")).c_str(), time, worded(sheet, "path", back ? "back" : "once"), 0, way))
            return;
        if (way.size() < 2 || isReady(side.number, looks))
            use(side, looks, at, why, time);
    }
}

// What a mod lets fall that is neither a crate nor a car, a gun for one: to a squad that holds something against several, once in a while.
void helpOut(Side& side, const std::vector<Squad>& squads, const std::vector<Known>& enemies, double time)
{
    const std::vector<command::AssetSheet>& all = desk()->assets();
    for (int i = command::kAssets; i < static_cast<int>(all.size()); ++i)
    {
        if (all[i].kind != command::KindDrop || time - side.lastUse[i] < 120.0 || !isReady(side.number, i))
            continue;
        const int kind = desk()->dropKind(side.number, i);
        if (kind == command::DropSupplies || kind == command::DropRide)
            continue;                           // a squad asks for those
        for (std::size_t s = 0; s < squads.size(); ++s)
        {
            const std::map<int, Slot>::const_iterator slot = slots.find(squads[s].facts.key);
            if (!squads[s].facts.men || slot == slots.end() || slot->second.over() || slot->second.told.mission.kind != MissionHold || squads[s].facts.speed > 5.0f
                || countNear(enemies, squads[s].facts.at, 150.0f) < 2 || countNear(enemies, squads[s].facts.at, 25.0f) || !openSky(squads[s].facts.at))
                continue;
            char why[96];
            std::snprintf(why, sizeof(why), "for squad %d, which holds %s", squads[s].number, slot->second.target.c_str());
            use(side, i, squads[s].facts.at, why, time);
            return;
        }
    }
}

// What flies about a place and shoots: over the fight where they know most of the enemy, and then from one of them to the next.
void flyShips(Side& side, const std::vector<Known>& enemies, double time)
{
    const std::vector<command::AssetSheet>& all = desk()->assets();
    for (int i = command::kAssets; i < static_cast<int>(all.size()); ++i)
    {
        if (all[i].kind != command::KindAircraft)
            continue;
        Vec3 over = {0.0f, 0.0f, 0.0f};
        float metres = 0.0f;
        char why[128];
        if (desk()->shipReaches(side.number, i, over, metres))
        {
            if (time - side.lastUse[i] < 4.0)
                continue;
            std::vector<Known> within;          // what has been seen a while ago is not there any more
            for (std::size_t k = 0; k < enemies.size(); ++k)
                if (time - enemies[k].time < 12.0 && flat(enemies[k].at, over) < metres)
                    within.push_back(enemies[k]);
            const Strike strike = bestStrike(side.number, within, time);
            if (strike.worth <= 0.0f)
                continue;
            std::snprintf(why, sizeof(why), "it aims at %d men and %d vehicles", strike.facts.men, strike.facts.vehicles);
            use(side, i, strike.at, why, time);
        }
        else if (tuning().Command_ships >= 0.0f && time - side.lastUse[i] > std::max(15.0f, tuning().Command_ships) && isReady(side.number, i))
        {
            const Strike strike = bestStrike(side.number, enemies, time);
            if (strike.worth < 0.8f * tuning().Command_strike)
                continue;
            std::snprintf(why, sizeof(why), "%d men and %d vehicles known there%s%s", strike.facts.men, strike.facts.vehicles, strike.on.empty() ? "" : " by ", strike.on.c_str());
            use(side, i, strike.at, why, time);
        }
    }
}

// Men out of the sky for the squad that needs them most: beside what it is on, on the side from which its own come, and out of the way of those that he knows of.
void bringIn(Side& side, const std::vector<Squad>& squads, const std::vector<Known>& enemies, double time)
{
    const std::vector<command::AssetSheet>& all = desk()->assets();
    int with = -1;
    for (int i = command::kAssets; with < 0 && i < static_cast<int>(all.size()); ++i)
        if (all[i].kind == command::KindReinforce && tuning().Command_men >= 0.0f && time - side.lastUse[i] > std::max(15.0f, tuning().Command_men) && isReady(side.number, i))
            with = i;
    if (with < 0)
        return;
    IAIGame* const game = static_cast<IAIGame*>(CommonSingletonServer::m_iaiGame);
    const std::list<int> groups = game->getSpawnPointList(side.number);
    const Squad* whom = 0;
    const Slot* on = 0;
    Vec3 nearest = {0.0f, 0.0f, 0.0f};
    LandingFacts why;
    float best = kLandingWorth;
    for (std::size_t s = 0; s < squads.size(); ++s)
    {
        const std::map<int, Slot>::const_iterator slot = slots.find(squads[s].facts.key);
        if (slot == slots.end() || slot->second.over() || desk()->landingFor(side.number, squads[s].number))
            continue;
        const MissionKind kind = slot->second.told.mission.kind;
        if (kind != MissionTake && kind != MissionHold && kind != MissionDestroy)
            continue;
        const Vec3 goal = slot->second.told.mission.place;
        LandingFacts facts;
        facts.waiting = squads[s].bots + squads[s].humans - squads[s].facts.men;
        facts.takes = kind != MissionHold;
        Vec3 from = goal;
        facts.away = 1.0e6f;
        for (std::list<int>::const_iterator it = groups.begin(); it != groups.end(); ++it)          // the flags; what moves is gone when they come back
        {
            const float metres = *it > 0 && *it <= 191 && game->isEligibleSpawnpoint(side.number, *it) ? flat(game->getSpawnPointPosition(*it), goal) : 1.0e6f;
            if (metres < facts.away)
            {
                facts.away = metres;
                from = game->getSpawnPointPosition(*it);
            }
        }
        SquadCoordinator* const them = squads[s].all;
        SquadMember* const leader = them->getSquadLeaderIndex() >= 0 && them->getSquadLeaderIndex() < them->getNumberOfSquadMembers() ? them->getSquadLeader() : 0;
        Information* const leads = leader && isUp(leader->getPlayer()) ? infoOf(leader->getPlayer(), side.number) : 0;
        if (leads)                          // they can come back beside him
            facts.away = std::min(facts.away, flat(leads->getPosition(), goal));
        const float worth = facts.away < 1.0e6f ? landingWorth(facts) : 0.0f;
        if (worth > best)
        {
            best = worth;
            whom = &squads[s];
            on = &slot->second;
            nearest = from;
            why = facts;
        }
    }
    if (!whom)
        return;
    const Vec3 goal = on->told.mission.place;
    const float clear = (all[with].clear >= 0.0f ? all[with].clear : 80.0f) + 20.0f;
    MeshNavigator mesh;
    std::vector<std::pair<float, Vec3> > places;
    for (int ring = 0; ring < 3; ++ring)
        for (int i = 0; i < 12; ++i)
        {
            const float metres = 80.0f + 45.0f * ring, turn = 0.5235988f * i;
            Vec3 at = {goal.x + metres * std::sin(turn), 0.0f, goal.z + metres * std::cos(turn)};
            at.y = groundAt(at.x, at.z);
            const bool wet = static_cast<const IAITerrain*>(CommonSingletonServer::m_iaiTerrain)->getWaterLevel(at.x, at.z) > at.y + 0.5f;
            if (wet || countNear(enemies, at, clear) || (MeshNavigator::serves() && !mesh.stands(at)) || !openSky(at))
                continue;
            places.push_back(std::make_pair(flat(at, nearest) + 0.5f * metres, at));
        }
    std::sort(places.begin(), places.end(), [](const std::pair<float, Vec3>& a, const std::pair<float, Vec3>& b) { return a.first < b.first; });
    char text[128];
    std::snprintf(text, sizeof(text), "%d of squad %d wait, which %s %s, %.0f m from the nearest place of ours", why.waiting, whom->number, kindName(on->told.mission.kind),
                  on->target.c_str(), why.away);
    for (std::size_t i = 0; i < places.size() && i < 4 && isReady(side.number, with); ++i)
        if (use(side, with, places[i].second, text, time, std::vector<int>(), whom->number))
            return;
    side.lastUse[with] = time;              // there is no such place now
}

void useAssets(Side& side, const std::vector<Squad>& squads, const std::vector<Known>& enemies, Say word, double time)
{
    keepForPlayer(side, word, time);
    askForSquads(side, squads, word == SayFills || word == SayProposes || word == SayNothing, time);
    // Several squads ask for the same thing in the same place: one answer.
    for (std::size_t i = 0; i < side.requests.size();)
    {
        const Request request = side.requests[i];
        const bool his = word == SayFills || word == SayProposes || word == SayNothing;
        // A player at the post answers a player's request himself; what he leaves for a while is answered for him.
        const double due = request.answerAt + (his ? 15.0 : 0.0);
        if (word == SayNothing || (word == SayProposes && !request.player)
            || (his && (request.player || request.shown) && time - request.since > 3.0 && !desk()->isWanted(side.number, request.squad, request.asset)))      // he has said no, or has seen to it
        {
            side.requests.erase(side.requests.begin() + i);
            continue;
        }
        if (time < due || (his && desk()->holds(side.number, request.asset)))      // what he aims with is not taken out of his hand
        {
            ++i;
            continue;
        }
        side.requests.erase(side.requests.begin() + i);
        if (!answer(side, request, enemies, time))
            continue;                       // it has gone to the end of the list
        for (std::size_t j = i; j < side.requests.size();)
            if (side.requests[j].asset == request.asset && flat(side.requests[j].at, request.at) < 60.0f)
            {
                say(LogCommander, "side %d: squad %d asks for the same %s", side.number, side.requests[j].squad, calledAsset(request.asset).c_str());
                desk()->answered(side.number, side.requests[j].squad, request.asset);
                side.requests.erase(side.requests.begin() + j);
            }
            else
                ++j;
    }
    if (word == SayNothing || word == SayProposes)
        return;
    // A player at the post has them to himself for a while after each thing he does.
    if (word == SayFills && desk()->quietFor(side.number) < 20.0f)
        return;
    char why[160];
    if (isReady(side.number, command::AssetArtillery) && !gunsRest(side, command::AssetArtillery, time))
    {
        const Strike strike = bestStrike(side.number, enemies, time);
        if (strike.worth >= tuning().Command_strike)
        {
            std::snprintf(why, sizeof(why), "%d men and %d vehicles known there%s%s, seen %.0f s ago on the whole, the nearest of ours %.0f m away",
                          strike.facts.men, strike.facts.vehicles, strike.on.empty() ? "" : " by ", strike.on.c_str(), strike.facts.age, strike.facts.friendly);
            use(side, command::AssetArtillery, strike.at, why, time, dialed(desk()->assets()[command::AssetArtillery], "radius", strikeWidth(strike.facts)));
        }
        else if (strike.worth > 0.0f && sayDue(0xC0120000u + side.number, 30.0))
            say(LogCommander, "side %d: keeps his artillery: the best place is worth %.1f, %.1f is asked for", side.number, strike.worth, tuning().Command_strike);
    }
    // The strikes of the mod, one after the other and never where the last one is still coming down.
    const std::vector<command::AssetSheet>& all = desk()->assets();
    for (int i = command::kAssets; i < static_cast<int>(all.size()); ++i)
    {
        if (all[i].kind != command::KindStrike || !isReady(side.number, i) || gunsRest(side, i, time))
            continue;
        std::vector<Known> left;
        for (std::size_t k = 0; k < enemies.size(); ++k)
            if (time - side.struckAt > 15.0 || flat(enemies[k].at, side.struck) > 80.0f)
                left.push_back(enemies[k]);
        const Strike strike = bestStrike(side.number, left, time);
        if (strike.worth < tuning().Command_strike)
            break;
        std::snprintf(why, sizeof(why), "%d men and %d vehicles known there%s%s, the nearest of ours %.0f m away", strike.facts.men, strike.facts.vehicles,
                      strike.on.empty() ? "" : " by ", strike.on.c_str(), strike.facts.friendly);
        use(side, i, strike.at, why, time);
        break;
    }
    helpOut(side, squads, enemies, time);
    bringIn(side, squads, enemies, time);
    flyShips(side, enemies, time);
    fly(side, squads, enemies, time);
    if (tuning().Command_scan >= 0.0f && isReady(side.number, command::AssetScan) && time - side.lastUse[command::AssetScan] > tuning().Command_scan)
    {
        const Vec3 nowhere = {0.0f, 0.0f, 0.0f};
        int people = 0;                         // what he alone sees is of no use to the players on his side
        for (const Squad& squad : squads)
            people += squad.humans;
        std::snprintf(why, sizeof(why), "%d enemies known now, %d players in his squads", static_cast<int>(enemies.size()), people);
        use(side, command::AssetScan, nowhere, why, time, people ? worded(desk()->assets()[command::AssetScan], "share", "team") : std::vector<int>());
    }
}

// Something of ours is broken: the nearest one with a wrench goes and mends it, alone, unless there are enemies about.
void sendEngineers(Side& side, const std::vector<Squad>& squads, const std::vector<Known>& enemies, double time)
{
    side.wantsWrench = false;
    for (std::size_t p = 0; p < posts.size(); ++p)
    {
        const command::Installation& post = posts[p];
        if (post.side != side.number || (!post.destroyed && post.health > 0.85f))
            continue;
        const std::map<unsigned int, double>::const_iterator later = side.later.find(post.object);
        bool taken = later != side.later.end() && time < later->second;
        for (std::map<int, Slot>::const_iterator it = slots.begin(); it != slots.end() && !taken; ++it)
            taken = it->second.side == side.number && !it->second.over() && it->second.told.mission.object == post.object;
        if (taken || countNear(enemies, post.at, 60.0f) > 1)
            continue;
        SquadMember* best = 0;
        int squad = 0;
        // Further the worse it is.
        float least = tuning().Command_engineer * (post.destroyed ? 1.0f : clamp01(0.1f + 1.3f * (1.0f - post.health)));
        bool any = false;
        for (std::size_t i = 0; i < squads.size(); ++i)
            for (int m = 0; !squads[i].led && m < squads[i].all->getNumberOfSquadMembers(); ++m)
            {
                SquadMember* const member = squads[i].all->getSquadMember(m);
                if (!member->isBot() || !isUp(member->getPlayer()) || isOnHisOwn(member->getBot()) || !hasTool(member->getBot(), MissionRepair))
                    continue;
                any = true;
                Information* const info = infoOf(member->getPlayer(), side.number);
                const float away = info ? flat(info->getPosition(), post.at) : 1e9f;
                if (away < least && enemyInSight(member->getBot()) < 0.0f && pressureOn(member->getBot()) < 0.2f)
                {
                    least = away;
                    best = member;
                    squad = squads[i].number;
                }
            }
        side.wantsWrench = side.wantsWrench || !any;
        if (!best)
            continue;
        Asked asked = askFor(side.number, MissionRepair, kInstallations + static_cast<int>(post.object));
        char why[96];
        std::snprintf(why, sizeof(why), "it has %.0f %% of its health left, he has a wrench and is %.0f m away", post.health * 100.0f, least);
        asked.why = why;
        give(side.number, squad, best->getPlayerId(), RankBrain, -1, asked, time);
    }
}

// ---- the plan

struct Named { std::string target, why; };

void jobsOf(Side& side, const std::vector<Squad>& squads, const std::vector<Known>& enemies, float need, double time, std::vector<JobFacts>& jobs,
            std::vector<Named>& names)
{
    jobs.clear();
    names.clear();
    const std::vector<Objective>& all = objectives();
    char why[160];
    bool toTake = false;
    int base = -1;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        const Objective& one = all[i];
        if (one.action != ObjectiveTake)
            continue;
        if (!isOpen(one))
        {
            base = !isOurs(one, side.number) && isOurs(one, 3 - side.number) ? static_cast<int>(i) : base;
            continue;
        }
        if (!isFor(one, side.number))
            continue;
        JobFacts job;
        job.goal = static_cast<int>(i);
        job.at = orderPlace(one, 0, side.number);
        const int known = countNear(enemies, one.place, one.radius + 45.0f);
        if (!isOurs(one, side.number))
        {
            toTake = true;
            const bool theirs = isOurs(one, 3 - side.number);
            const int lost = beatenBack(side.number, job.goal);
            job.kind = MissionTake;
            job.value = takeValue(theirs, known, lost, need);
            job.wanted = takersFor(known, theirs);
            job.most = job.wanted + 1;
            std::snprintf(why, sizeof(why), "%s, %d enemies known there, beaten back %d times, need to attack %.2f", theirs ? "theirs" : "nobody's", known, lost, need);
        }
        else
        {
            job.kind = MissionHold;
            job.value = holdValue(known, 0.0f, need);
            job.wanted = known >= 4 && need < 0.4f ? 2 : 1;
            job.most = job.wanted;
            std::snprintf(why, sizeof(why), "ours, %d enemies known there, need to attack %.2f", known, need);
        }
        const Named name = {one.name, why};
        jobs.push_back(job);
        names.push_back(name);
    }
    // Everything is ours: before their base, where they come out (SquadBrain.cpp, siegeOf).
    if (!toTake && base >= 0 && tuning().Squad_siege > 0.0f)
    {
        JobFacts job;
        job.kind = MissionTake;
        job.goal = base;
        job.at = orderPlace(all[base], 0, side.number);
        job.value = 0.55f;
        job.wanted = std::max(1, static_cast<int>(squads.size()) * 2 / 3);
        job.most = job.wanted;
        const Named name = {all[base].name, "every flag is ours: waits for them on their way out"};
        jobs.push_back(job);
        names.push_back(name);
    }
    int strong = 0;
    for (std::size_t i = 0; i < squads.size(); ++i)
        strong += squads[i].facts.men > 1 && !squads[i].led ? 1 : 0;
    // Their installations: one at a time, the closest to somebody who has a charge.
    int target = -1;
    float least = 1e9f;
    for (std::size_t p = 0; p < posts.size(); ++p)
    {
        const command::Installation& post = posts[p];
        JobFacts job;
        job.goal = kInstallations + static_cast<int>(post.object);
        job.at = post.at;
        if (post.side == side.number)
        {
            const bool broken = post.destroyed || post.health < 0.6f;
            const int known = countNear(enemies, post.at, 60.0f);
            const bool first = side.first == post.post && time < side.firstUntil;
            if (broken && !first && known < 2)
                continue;                   // one man is enough (sendEngineers)
            if (broken)
            {
                job.kind = MissionRepair;
                job.value = first ? 0.95f : post.destroyed ? 0.45f : 0.3f;
                std::snprintf(why, sizeof(why), "%s%s", post.destroyed ? "destroyed" : "damaged", first ? ", a player wants it first" : "");
            }
            else if (known > 1)
            {
                job.kind = MissionHold;
                job.value = clamp01(0.2f + 0.08f * known);
                std::snprintf(why, sizeof(why), "%d enemies known near it", known);
            }
            else
                continue;
            const Named name = {nameOfPost(post, side.number), why};
            jobs.push_back(job);
            names.push_back(name);
            continue;
        }
        const std::map<unsigned int, double>::const_iterator broken = side.broken.find(post.object);
        if (!(tuning().Command_sabotage > 0.0f) || strong < 3 || (broken != side.broken.end() && time - broken->second < 240.0))
            continue;
        for (std::size_t i = 0; i < squads.size(); ++i)
        {
            const float away = flat(squads[i].facts.at, post.at) - (squads[i].facts.goal == job.goal ? 200.0f : 0.0f);
            if (squads[i].facts.men && squads[i].facts.charge && !squads[i].led && away < least)
            {
                least = away;
                target = static_cast<int>(p);
            }
        }
    }
    if (target >= 0)
    {
        JobFacts job;
        job.kind = MissionDestroy;
        job.goal = kInstallations + static_cast<int>(posts[target].object);
        job.at = posts[target].at;
        job.value = clamp01(0.5f * (1.3f - 0.6f * need) * tuning().Command_sabotage + (posts[target].post == command::PostUav && desk()->isJammed(side.number) ? 0.25f : 0.0f));
        std::snprintf(why, sizeof(why), "a squad with a charge is %.0f m away", std::max(least, 0.0f));
        const Named name = {nameOfPost(posts[target], side.number), why};
        jobs.push_back(job);
        names.push_back(name);
    }
}

void offerTo(Side& side, const std::vector<Squad>& squads, const std::vector<JobFacts>& jobs, const std::vector<Named>& names, double time);

void plan(Side& side, const std::vector<Squad>& squads, const std::vector<Known>& enemies, Say word, double time)
{
    const Stake now = stake();
    StakeFacts facts;
    facts.lives = now.lives[side.number - 1];
    facts.theirLives = now.lives[2 - side.number];
    facts.left = now.left;
    facts.style = tuning().Command_style;
    const std::vector<Objective>& all = objectives();
    for (std::size_t i = 0; i < all.size(); ++i)
        if (all[i].action == ObjectiveTake && isOpen(all[i]))
        {
            facts.flags += isOurs(all[i], side.number) ? 1 : 0;
            facts.theirFlags += isOurs(all[i], 3 - side.number) ? 1 : 0;
        }
    const float need = needToAttack(facts);
    std::vector<JobFacts> jobs;
    std::vector<Named> names;
    jobsOf(side, squads, enemies, need, time, jobs, names);
    std::vector<SquadFacts> free;
    std::vector<int> index;
    for (std::size_t i = 0; i < squads.size(); ++i)
    {
        const Squad& squad = squads[i];
        const std::map<int, Slot>::const_iterator slot = slots.find(squad.facts.key);
        const bool told = slot != slots.end() && !slot->second.over() && slot->second.told.rank > RankBrain;
        const std::map<int, double>::const_iterator word2 = side.noTeller.find(squad.number);
        const bool lately = word2 != side.noTeller.end() && time - word2->second < 10.0;
        if (!squad.bots || squad.led || told || (word == SayFills && lately))
            continue;                       // somebody of flesh tells them what to do
        free.push_back(squad.facts);
        index.push_back(static_cast<int>(i));
    }
    for (std::size_t b = side.barred.size(); b-- > 0;)
        if (time > side.barred[b].until)
            side.barred.erase(side.barred.begin() + b);
    const std::vector<int> chosen = assign(jobs, free, side.barred, time);
    if (time - side.said > 30.0)
    {
        side.said = time;
        std::string assets;
        const int count = static_cast<int>(desk()->assets().size());
        for (int i = 0; i < count; ++i)
        {
            command::AssetAnswer answer;
            desk()->assetOf(side.number, i, answer);
            char text[64];
            std::snprintf(text, sizeof(text), " %s %s", calledAsset(i).c_str(), answer.ready ? "ready" : answer.why);
            assets += text;
            if (!answer.ready && answer.left > 0.0f)
            {
                std::snprintf(text, sizeof(text), " %.0f s", answer.left);
                assets += text;
            }
            assets += i + 1 < count ? "," : "";
        }
        say(LogCommander, "side %d: %d tickets to %d, %d flags to %d, %d squads, %d of them his to order, %d enemies known, need to attack %.2f;%s",
            side.number, facts.lives, facts.theirLives, facts.flags, facts.theirFlags, static_cast<int>(squads.size()), static_cast<int>(free.size()),
            static_cast<int>(enemies.size()), need, assets.c_str());
    }
    for (std::size_t i = 0; i < chosen.size(); ++i)
    {
        const Squad& squad = squads[index[i]];
        const std::map<int, Slot>::const_iterator slot = slots.find(squad.facts.key);
        const bool has = slot != slots.end() && !slot->second.over();
        if (chosen[i] < 0)
        {
            if (sayDue(0xC0130000u + squad.facts.key, 60.0) && squad.facts.men)
                say(LogCommander, "side %d: squad %d: nothing worth it, it does as it likes", side.number, squad.number);
            continue;
        }
        const JobFacts& job = jobs[chosen[i]];
        if (has && squad.facts.kind == job.kind && squad.facts.goal == job.goal)
            continue;
        // Not every few seconds something else: what it is on has to have stood for a while.
        if (has && time - slot->second.since < tuning().Command_settles && job.value < 0.9f)
            continue;
        Asked asked = askFor(side.number, job.kind, job.goal);
        if (asked.kind == MissionNone)
            continue;
        asked.why = names[chosen[i]].why;
        if (word == SayProposes)
        {
            bool waits = false;
            for (std::size_t a = 0; a < side.advice.size(); ++a)
                waits = waits || side.advice[a].squad == squad.number;
            if (waits || side.advice.size() >= 3)
                continue;
            Advice advice;
            advice.number = ++lastAdvice;
            advice.job = job;
            advice.squad = squad.number;
            advice.target = asked.target;
            advice.why = job.kind == MissionTake ? "free" : job.kind == MissionHold ? "threatened" : job.kind == MissionRepair ? "damaged" : "charge";
            advice.until = time + 40.0;
            side.advice.push_back(advice);
            say(LogCommander, "side %d: advice %d: squad %d %s %s: %s", side.number, advice.number, squad.number, kindName(job.kind), asked.target.c_str(),
                asked.why.c_str());
            continue;
        }
        if (word == SayFills && has)
            continue;                       // he fills in, he does not change what runs
        give(side.number, squad.number, -1, RankBrain, -1, asked, time);
    }
    offerTo(side, squads, jobs, names, time);
}

// What a player who leads a squad is asked to do: what his squad is worth most on, whoever is on it already. The bots with him wait for his yes.
void offerTo(Side& side, const std::vector<Squad>& squads, const std::vector<JobFacts>& jobs, const std::vector<Named>& names, double time)
{
    if (!(tuning().Command_offers > 0.0f) || isPlayerAt(side))
        return;
    for (std::size_t i = 0; i < squads.size(); ++i)
    {
        const Squad& squad = squads[i];
        if (!squad.led)
            continue;
        Offer& offer = side.offers[squad.number];
        if (offer.next < 0.0)
            offer.next = time + 8.0;        // he has just taken it over
        const std::map<int, Slot>::const_iterator slot = slots.find(squad.facts.key);
        const std::map<int, Leader>::const_iterator leader = side.leaders.find(squad.number);
        if (offer.open || time < offer.next || (slot != slots.end() && !slot->second.over()) || leader == side.leaders.end()
            || !isUp(players()->getPlayerFromId(leader->second.player)))
            continue;
        const std::vector<int> chosen = assign(jobs, std::vector<SquadFacts>(1, squad.facts), side.barred, time);
        if (chosen[0] < 0)
            continue;
        const JobFacts& job = jobs[chosen[0]];
        Asked asked = askFor(side.number, job.kind, job.goal);
        if (asked.kind == MissionNone)
            continue;
        offer = Offer();
        offer.open = true;
        offer.asked = asked;
        offer.job = job;
        offer.since = offer.next = time;
        order(side, squad.number, job.kind == MissionDestroy ? MissionTake : job.kind, asked.at);
        offer.id = side.commanderEcho[squad.number].id;
        offer.at = side.commanderEcho[squad.number].at;
        if (job.kind == MissionTake || job.kind == MissionHold)         // his voice, as in the original
            SquadManager::m_instance->enqueueCommanderMessage(side.number - 1, squad.number - 1,
                                                              static_cast<SquadManager::CommanderMessageType>(job.kind == MissionTake ? 0 : 1), 3.0);
        say(LogCommander, "side %d: squad %d: player %d is asked: %s %s at %.0f/%.0f: %s", side.number, squad.number, leader->second.player, kindName(job.kind),
            asked.target.c_str(), asked.at.x, asked.at.z, names[chosen[0]].why.c_str());
    }
}

// ---- for the pages

void publish(Side& side, const std::vector<Squad>& squads, double time)
{
    command::TeamState state;
    state.assist = static_cast<int>(tuning().Command_assist);
    for (std::map<int, Slot>::const_iterator it = slots.begin(); it != slots.end(); ++it)
    {
        const Slot& slot = it->second;
        if (slot.side != side.number || slot.bot >= 0)
            continue;
        command::SquadState one;
        one.squad = slot.squad;
        one.job = jobOf(slot.told);
        one.progress = progressOf(slot);
        one.target = slot.target;
        one.metres = static_cast<int>(slot.metres);
        one.seconds = static_cast<int>(slot.metres / slot.speed);
        one.why = slot.why;
        state.squads.push_back(one);
    }
    for (std::size_t i = 0; i < squads.size(); ++i)
        for (int m = 0; squads[i].humans && m < squads[i].all->getNumberOfSquadMembers(); ++m)
        {
            SquadMember* const member = squads[i].all->getSquadMember(m);
            if (!member->isBot())
                continue;
            command::BotState one;
            one.player = member->getPlayerId();
            one.stance = stanceOf(one.player);
            const std::map<int, int>::const_iterator role = roles.find(one.player);
            one.role = role == roles.end() ? -1 : role->second;
            std::map<int, Slot>::const_iterator slot = slots.find(keyOfBot(member->getBot()));
            if (slot == slots.end())
                slot = slots.find(squads[i].facts.key);
            if (slot != slots.end())
            {
                one.job = jobOf(slot->second.told);
                one.progress = progressOf(slot->second);
                one.target = slot->second.target;
                one.metres = static_cast<int>(slot->second.metres);
                one.why = slot->second.why;
                one.own = slot->second.bot >= 0;
            }
            state.bots.push_back(one);
        }
    for (std::size_t i = 0; i < side.advice.size(); ++i)
    {
        const Advice& from = side.advice[i];
        command::AdviceState one;
        one.number = from.number;
        one.squad = from.squad;
        Told told;
        told.mission.kind = from.job.kind;
        told.goal = from.job.goal;
        one.job = jobOf(told);
        one.target = from.target;
        one.why = from.why;
        one.left = static_cast<int>(from.until - time);
        state.advice.push_back(one);
    }
    for (std::size_t p = 0; p < posts.size(); ++p)
    {
        if (posts[p].side != side.number || (!posts[p].destroyed && posts[p].health > 0.95f))
            continue;
        const Squad* best = 0;
        for (std::size_t i = 0; i < squads.size(); ++i)
            if (squads[i].facts.wrench && (!best || flat(squads[i].facts.at, posts[p].at) < flat(best->facts.at, posts[p].at)))
                best = &squads[i];
        for (int m = 0; best && m < best->all->getNumberOfSquadMembers(); ++m)
        {
            SquadMember* const member = best->all->getSquadMember(m);
            if (!member->isBot() || !hasTool(member->getBot(), MissionRepair))
                continue;
            command::RepairState one;
            one.post = posts[p].post;
            one.player = member->getPlayerId();
            one.metres = static_cast<int>(flat(best->facts.at, posts[p].at));
            one.seconds = static_cast<int>(one.metres / best->facts.speed);
            state.repairs.push_back(one);
            break;
        }
    }
    desk()->publish(side.number, state);
}

void think(Side& side, double time)
{
    lookAtLeaders(side, time);
    std::vector<Squad> squads = squadsOf(side.number);
    std::vector<Known> enemies;
    knownTo(side, time, tuning().Command_knows, enemies);
    if (time >= side.nextMuster)
    {
        side.nextMuster = time + 3.0;
        musterSquads(side);
    }
    keepPost(side, squads, enemies, time);
    hearOrders(side, squads, time);
    hearReplies(side, squads, time);
    if (time >= side.nextSights)
    {
        side.nextSights = time + 2.0;
        sight(side, squads, time);
    }
    for (std::map<int, Slot>::iterator it = slots.begin(); it != slots.end(); ++it)
        if (it->second.side == side.number && !it->second.over())
            look(it->second, squads, enemies, time);
    for (std::size_t i = side.advice.size(); i-- > 0;)
        if (time > side.advice[i].until)
        {
            say(LogCommander, "side %d: advice %d: nobody has answered", side.number, side.advice[i].number);
            side.advice.erase(side.advice.begin() + i);
        }
    AssistFacts facts;
    facts.byPlayer = isPlayerAt(side);
    facts.assist = static_cast<int>(tuning().Command_assist);
    facts.quiet = desk()->quietFor(side.number);
    facts.takes = tuning().Command_takes;
    const Say word = sayOf(facts);
    // Without his eyes in the sky he takes longer to make up his mind.
    bool had = false, sees = false;
    for (std::size_t p = 0; p < posts.size(); ++p)
        if (posts[p].side == side.number && posts[p].post != command::PostGuns)
        {
            had = true;
            sees = sees || !posts[p].destroyed;
        }
    if ((had && !sees) != side.lost)
    {
        side.lost = had && !sees;
        say(LogCommander, "side %d: %s", side.number, side.lost ? "no satellite and no UAV trailer left: no scan, no drone, and he decides half as often"
                                                                 : "sees from above again");
    }
    if (time >= side.nextAssets)
    {
        side.nextAssets = time + (side.lost ? 2.0 : 1.0);
        useAssets(side, squads, enemies, word, time);
    }
    if (time >= side.nextThink && word != SayNothing)
    {
        if (word != SayProposes)
            sendEngineers(side, squads, enemies, time);
        side.nextThink = time + tuning().Command_think * (side.lost ? 2.0f : 1.0f);
        squads = squadsOf(side.number);     // some have ended what they were on
        plan(side, squads, enemies, word, time);
        movePost(side, enemies, time);
    }
    publish(side, squads, time);
}

} // namespace

command::IDesk* desk() { return engine() ? engine()->desk() : 0; }

bool commands(int side)
{
    const int only = static_cast<int>(tuning().Command_side);
    return advanced(LayerCommander) && (side == 1 || side == 2) && (only == 0 || only == side) && desk() != 0;
}

void forgetCommanders()
{
    slots.clear();
    roles.clear();
    stances.clear();
    posts.clear();
    sent.clear();
    forgetWork();
    for (int i = 0; i < 2; ++i)
    {
        sides[i] = Side();
        sides[i].number = i + 1;
    }
    nextLook = 0.0;
}

// Both posts are given up, and those who had them are among the others again.
void dismiss()
{
    for (int i = 0; i < 2; ++i)
    {
        sides[i].post = -1;
        if (desk())
            desk()->leavePost(i + 1);
        if (SquadManager::m_instance && IBotManager::instance)
            SquadManager::m_instance->leaveStaff(i + 1);
    }
}

void endRound()
{
    if (!served || !SquadManager::m_instance)
        return;
    say(LogCommander, "the round is over");
    dismiss();
    forgetCommanders();
    served = false;                         // the desk starts anew, too
}

void thinkCommanders()
{
    const bool on = commands(1) || commands(2);
    if (!on && !served)
        return;
    const double time = now();
    if (time < lastTime - 1.0 || on != served)
    {
        dismiss();
        forgetCommanders();
    }
    lastTime = time;
    if (!on)
    {
        served = false;
        if (SquadManager::m_instance)
            SquadManager::m_instance->setBarrage(25.0, 40.0f);
        if (desk())
            desk()->serve(false);
        return;
    }
    if (!served)
        desk()->serve(false);               // whatever is left of the last map
    if (!served)
        say(LogCommander, "%s led by the brain; squads are %s", commands(1) && commands(2) ? "the commanders of both sides are"
                : commands(1) ? "the commander of side 1 is" : "the commander of side 2 is", advanced(LayerSquad) ? "too" : "as in retail");
    served = true;
    if (SquadManager::m_instance)
        SquadManager::m_instance->setBarrage(tuning().Command_flight, tuning().Command_safe);
    desk()->serve(true);
    IAIGame* const game = static_cast<IAIGame*>(CommonSingletonServer::m_iaiGame);
    if (!game->isPlaying() || !SquadManager::m_instance || !IBotManager::instance || time < nextLook)
        return;
    nextLook = time + kEvery;
    if (objectives().empty())
        return;
    desk()->installations(posts);
    hearLines(time);
    for (int i = 0; i < 2; ++i)
        if (commands(i + 1))
            think(sides[i], time);
    for (std::map<int, Slot>::iterator it = slots.begin(); it != slots.end();)
        if (it->second.over() && time - it->second.endedAt > kShown)
            slots.erase(it++);
        else
            ++it;
}

const Told* toldOf(Bot* bot)
{
    if (!served || slots.empty())
        return 0;
    std::map<int, Slot>::const_iterator slot = slots.find(keyOfBot(bot));
    if (slot != slots.end() && !slot->second.over())
        return &slot->second.told;
    slot = slots.find(squadKey(bot));
    if (slot == slots.end() || slot->second.over())
        return 0;
    // His leader is a player: only what that one has ordered.
    return ledByPlayer(bot) && slot->second.told.rank < RankLeader ? 0 : &slot->second.told;
}

bool isOnHisOwn(Bot* bot)
{
    if (!served || !bot)
        return false;
    const std::map<int, Slot>::const_iterator slot = slots.find(keyOfBot(bot));
    return (slot != slots.end() && !slot->second.over()) || isPosted(bot);
}

bool isPosted(Bot* bot)
{
    return served && bot && (bot->getPlayerId() == sides[0].post || bot->getPlayerId() == sides[1].post);
}

void cannotReach(Bot* bot)
{
    if (!served)
        return;
    std::map<int, Slot>::iterator slot = slots.find(keyOfBot(bot));
    if (slot == slots.end() || slot->second.over())
        slot = slots.find(squadKey(bot));
    const double time = now();
    if (slot == slots.end() || slot->second.over() || time - slot->second.noWayAt < 8.0)
        return;
    slot->second.noWayAt = time;
    ++slot->second.noWay;
}

bool isLeaderAway(int side, int squad)
{
    if (!served || side < 1 || side > 2)
        return false;
    const std::map<int, Leader>::const_iterator leader = sides[side - 1].leaders.find(squad);
    return leader != sides[side - 1].leaders.end() && leader->second.away;
}

bool asksCommander(int side, int squad, int asset, const Vec3& at)
{
    if (!served || !commands(side))
        return false;
    Request request;
    request.squad = squad;
    request.asset = asset;
    request.at = at;
    request.at.y = groundAt(at.x, at.z);
    const std::vector<Shown>& shown = sides[side - 1].shown;
    request.shown = std::any_of(shown.begin(), shown.end(), [squad, asset](const Shown& one) { return one.squad == squad && one.asset == asset; });
    request.player = !request.shown;
    request.since = now();
    request.answerAt = request.since + 2.0;
    sides[side - 1].requests.push_back(request);
    return true;
}

bool isOrdered(Bot* bot, MissionKind kind)
{
    const Told* const told = toldOf(bot);
    return told && told->mission.kind == kind;
}

int roleOf(Bot* bot)
{
    if (!served || !bot)
        return -1;
    const std::map<int, int>::const_iterator role = roles.find(bot->getPlayerId());
    if (role != roles.end())
        return role->second;
    // The squad is to destroy or to repair something, and nobody has what it takes: the first who comes back brings it.
    const Told* const told = toldOf(bot);
    const bool sent = told && (told->mission.kind == MissionDestroy || told->mission.kind == MissionRepair);
    const bool mends = !sent && !isPosted(bot) && (bot->getSide() == 1 || bot->getSide() == 2) && sides[bot->getSide() - 1].wantsWrench;
    const MissionKind kind = sent ? told->mission.kind : mends ? MissionRepair : MissionNone;
    SquadCoordinator* const all = squadOf(bot);
    SquadMember* const his = bot->getSquadMember();
    if ((kind != MissionDestroy && kind != MissionRepair) || !all || !his || (his->isSquadLeader() && all->getNumberOfSquadMembers() > 1))
        return -1;
    for (int m = 0; m < all->getNumberOfSquadMembers(); ++m)
    {
        SquadMember* const mate = all->getSquadMember(m);
        if (mate && mate != his && mate->isBot() && isUp(mate->getPlayer()) && hasTool(mate->getBot(), kind))
            return -1;
    }
    if (!sent)
        sides[bot->getSide() - 1].wantsWrench = false;          // one is enough
    const int kit = kind == MissionDestroy ? 0 : 4;     // special forces, engineer
    if (sayDue(0xC0140000u + bot->getBotId(), 20.0))
        say(LogCommander, "side %d: bot %d comes back with kit %d: his squad has nobody for it", bot->getSide(), bot->getPlayerId(), kit);
    return kit;
}

void works(Bot* bot, bool done, const char* why)
{
    std::map<int, Slot>::iterator slot = slots.find(keyOfBot(bot));
    if (slot == slots.end() || slot->second.over())
        slot = slots.find(squadKey(bot));
    if (slot == slots.end() || slot->second.over())
        return;
    say(LogCommander, "%s: bot %d on %s: %s", who(slot->second).c_str(), bot->getPlayerId(), slot->second.target.c_str(), why);
    if (done && slot->second.told.mission.kind == MissionDestroy)
        slot->second.gone = true;
}

bool keepsOff(Bot* bot, Information* vehicle)
{
    if (!served || !bot || slots.empty())
        return false;
    const std::map<int, Slot>::const_iterator slot = slots.find(keyOfBot(bot));
    if (slot == slots.end() || slot->second.over() || stanceOf(bot->getPlayerId()) == command::StanceMount)
        return false;
    const int side = bot->getSide();
    const bool along = slot->second.leader >= 0;
    IAIPlayer* const leader = along ? players()->getPlayerFromId(slot->second.leader) : 0;
    Information* const his = vehicle && isUp(leader) ? infoOf(leader, side) : 0;
    const auto whole = [side](Information* one) { return one->isPrimary() ? one->getHandle() : one->getPrimaryObject(side); };
    const bool withHim = his && !his->isOfType(ITSoldier) && whole(his) == whole(vehicle);
    return !getsInto(slot->second.told.rank == RankStance, slot->second.told.mission.kind, along, withHim);
}

static const float kPostServes = 40.0f;       // metres from what stays where it is

bool leavesPost(Bot* bot)
{
    if (!served || !bot || slots.empty())
        return false;
    Information* const own = selfOf(bot);
    Information* const whole = !own || own->isOfType(ITSoldier) || own->isPrimary() ? own : informationManager->getInformation(own->getPrimaryObject(bot->getSide()));
    if (!whole || whole->isOfType(ITSoldier) || whole->getMobile())
        return false;
    const std::map<int, Slot>::const_iterator slot = slots.find(keyOfBot(bot));
    if (slot != slots.end() && !slot->second.over() && slot->second.told.rank == RankStance && slot->second.leader >= 0)
        return stanceOf(bot->getPlayerId()) != command::StanceMount || slot->second.told.mission.kind == MissionBoard;
    // Sent somewhere else by the player who leads them: from there he serves nobody.
    const Told* const told = toldOf(bot);
    return told && told->rank >= RankLeader && told->mission.kind != MissionHold && flat(told->mission.place, whole->getPosition()) > kPostServes;
}

bool mountTask(BotMain* bot, Task& task)
{
    if (!served || stances.empty() || stanceOf(bot->getPlayerId()) != command::StanceMount)
        return false;
    const std::map<int, Slot>::const_iterator slot = slots.find(keyOfBot(bot));
    if (slot == slots.end() || slot->second.over())
        return false;
    unsigned int seat = kNobody;
    Vec3 at = {0.0f, 0.0f, 0.0f};
    if (slot->second.told.mission.kind == MissionBoard)
    {
        if (!seatIn(bot, slot->second.vehicle, seat, at))
            return false;
    }
    else
    {
        IAIPlayer* const leader = players()->getPlayerFromId(slot->second.leader);
        Information* const his = isUp(leader) ? infoOf(leader, bot->getSide()) : 0;
        if (!his || !seatBeside(bot, his, seat, at))
            return false;
    }
    task = Task();
    task.id = -3000000 - static_cast<int>(bot->getBotId());
    task.kind = TaskBoard;
    task.place = task.look = at;
    task.object = seat;
    task.since = now();
    task.until = task.since + 60.0;
    setsOutFor(bot, seat, task.since + 5.0);
    return true;
}

unsigned int boardsWhich(Bot* bot)
{
    if (!served || !bot || stances.empty())
        return kNobody;
    const std::map<int, Slot>::const_iterator slot = slots.find(keyOfBot(bot));
    return slot == slots.end() || slot->second.over() || slot->second.told.mission.kind != MissionBoard ? kNobody : slot->second.vehicle;
}

std::string commandLine(int who, const std::string& line)
{
    if (!served)
        return "commanderSystem is not Advanced";
    const char* const why = desk()->order(who >= 0 ? who : -1, who >= 0 ? 0 : -who, line);
    say(LogCommander, "console %d: '%s'%s%s", who, line.c_str(), why ? ": refused, " : "", why ? why : "");
    return why ? why : "";
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
