// [CHOSEN, not recovered] docs/bot-brain.md

#include "SquadBrain.h"

#include "SniperBrain.h"

#include <algorithm>
#include <chrono>
#include <map>
#include <set>

#include "BrainLog.h"
#include "BrainSettings.h"
#include "CommandRules.h"
#include "CommanderBrain.h"
#include "CrewBrain.h"
#include "CrewRules.h"
#include "GearBrain.h"
#include "Lookouts.h"
#include "RopeBrain.h"
#include "Objectives.h"
#include "SoldierBrain.h"
#include "Supplies.h"
#include "TacticRules.h"
#include "WorkBrain.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/SquadCoordinator.h"
#include "../AIBot/SquadMember.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/Information.h"
#include "../AIStrategic/SAI.h"
#include "../Main/AIMain.h"
#include "../Main/IBotManager.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

struct Member
{
    BotMain* bot = 0;
    Vec3 at = {0.0f, 0.0f, 0.0f};
    Task task;
    bool arrived = false, moves = false;
    double arrivedAt = -1000.0;
    int failures = 0;                       // places in a row he did not reach
    double lookNot = 0.0;                   // until then he is not sent up to a lookout
    double seen = -1000.0;                  // when he last was on foot and alive
    float along = 0.0f;                     // metres along the route
};

// A place from which one covers another (MissionWatch).
struct Overlook
{
    Vec3 at = {0.0f, 0.0f, 0.0f};
    WatchFacts facts;                       // what does not depend on who goes there
    bool refused = false;                   // somebody has not got there
};
const int kOverlooks = 48;                  // sixteen ways round it, three times as far

struct Squad
{
    SquadPlan plan;
    std::map<unsigned int, Member> members; // by bot
    double next = 0.0, routeTime = -1000.0, boundSince = 0.0, contactTime = -1000.0, holdSince = 0.0, postAt = 0.0;
    Vec3 routeTo = {0.0f, 0.0f, 0.0f};
    bool routed = false;                    // its route has been found; else it is the straight line there
    std::vector<Vec3> whole;                // that route, when the plan has only the part up to the water
    double shoreSince = -1.0;               // they stand there
    int taking = -1;                        // the objective the squad is taking
    Vec3 takenAt = {0.0f, 0.0f, 0.0f};
    float takenRadius = 10.0f;
    double secureUntil = -1000.0;
    Vec3 order = {0.0f, 0.0f, 0.0f}, settled = {0.0f, 0.0f, 0.0f};      // the objective as given, and on the mesh
    int active = 0, bounds = 0;
    bool turns = false;                     // the halves take turns
    double pressedUntil = -1000.0;
    // how its leader goes about the mission
    int goal = -1;                          // the objective he has thought about
    Tactic tactic = TacticStraight;
    bool hasDoor = false, through = false;  // they start from a place; they have started
    Vec3 door = {0.0f, 0.0f, 0.0f};
    float doorAngle = 0.0f, doorRest = 0.0f;                        // seen from the objective; metres on from there
    Vec3 plannedAt = {0.0f, 0.0f, 0.0f};    // where they were when he thought
    int beyond = -1;                        // the objective he has thought about again, since they would have gone past it
    double goalAt = -1000.0, doorSince = -1.0, assault = -1000.0;
    int plannedFor = 0;                     // men
    std::vector<unsigned int> crew;         // who started
    Orders orders;                          // on top of the mission
    // what a player has them cover
    Vec3 overlooked = {0.0f, 0.0f, 0.0f};
    float overlookFrom = 0.0f;              // the side from which they come, as an angle
    int overlookStep = -1;                  // how many of them have been looked at; -1: none yet
    double overlookCost = 0.0;              // microseconds that has taken
    std::vector<Overlook> overlooks;
};

// Where a squad has been beaten back lately: the next one comes from elsewhere.
struct Repulse
{
    int side, objective;
    float angle;                            // seen from there
    double until;
};

// Who is with the squad: the largest group. A man who came back to life far behind goes on his own until he is
// with the others again.
struct Group
{
    double next = 0.0;
    unsigned int lead = kNobody;
};

// The objective a squad goes for without an order.
struct Choice
{
    int last = -1;                          // of the last order, and when it still stood
    double lastAt = -1000.0;
    int objective = -1;
    bool ours = false;                      // when it was chosen
    double since = 0.0, asked = -1000.0;
    std::map<int, double> blocked;          // no way there: until when
    Purposeful mission;                     // what the squad is on, and what it is told by now
    bool missionOurs = false;               // when it began
    double missionSince = 0.0;
};

const float kRunsAtMost = 7.0f;             // metres a second
const double kNextOrder = 8.0;              // seconds: the strategy mostly has the next order by then

// Where a side waits for those who come out of their base: on the way there from its nearest flag.
struct Siege
{
    Vec3 at = {0.0f, 0.0f, 0.0f};
    int from = -1;                          // that flag
    bool known = false;
    double next = -1000.0;
};

std::map<int, Squad> squads;
std::map<int, Choice> choices;              // by squadKey: those of the squad who are far off go there too
std::map<int, Siege> sieges;                // by their base
std::map<int, Group> groups;
std::vector<Repulse> repulses;
std::set<unsigned int> apart;               // bots
int lastTask = 0;
double lastTime = 0.0;

int keyOf(BotMain* bot)
{
    return advanced(LayerSquad) && !apart.count(bot->getBotId()) && !hasSeat(bot) && !isOnHisOwn(bot) ? squadKey(bot)
                                                                                  : 200000 + static_cast<int>(bot->getBotId());
}

void sortOut(BotMain* bot, double time)
{
    SquadCoordinator* const all = advanced(LayerSquad) ? squadOf(bot) : 0;
    if (!all)
        return;
    const int key = squadKey(bot);
    Group& group = groups[key];
    if (time < group.next)
        return;
    group.next = time + 1.0;
    std::vector<BotMain*> bots;
    std::vector<Vec3> places;
    for (int i = 0; i < all->getNumberOfSquadMembers(); ++i)
    {
        SquadMember* const member = all->getSquadMember(i);
        BotMain* const other = member && member->isBot() ? static_cast<BotMain*>(member->getBot()) : 0;
        Information* const info = other ? selfOf(other) : 0;
        if (!info || !isFree(other, info) || other->isDeactivated() || hasSeat(other) || isOnHisOwn(other))
            continue;
        bots.push_back(other);
        places.push_back(standsAt(info));
    }
    int best = -1, most = 0;
    for (std::size_t i = 0; i < bots.size(); ++i)
    {
        int mates = bots[i]->getBotId() == group.lead ? 1 : 0;      // a tie: as before
        for (std::size_t j = 0; j < bots.size(); ++j)
            mates += flat(places[i], places[j]) < 50.0f ? 2 : 0;
        if (mates > most)
        {
            most = mates;
            best = static_cast<int>(i);
        }
    }
    if (best < 0)
        return;
    group.lead = bots[best]->getBotId();
    for (std::size_t i = 0; i < bots.size(); ++i)
    {
        const unsigned int id = bots[i]->getBotId();
        const bool was = apart.count(id) != 0;
        const float away = flat(places[i], places[best]);
        const bool is = away > (was ? 35.0f : 55.0f);
        if (is == was)
            continue;
        if (is)
            apart.insert(id);
        else
            apart.erase(id);
        say(LogSquad, "squad %d: bot %u %s, %.0f m from bot %u", key, id, is ? "goes on his own" : "is back with the others",
            away, group.lead);
    }
}

bool isCommanded(int side)                  // by a player
{
    ISAI* const strategy = (side == 1 || side == 2) && IAIMain::m_instance ? IAIMain::m_instance->getSAI(side) : 0;
    return strategy && strategy->isPlayerCommander();
}

// The nearest one that is not ours, further away for those others go for already; ours when there is no other. He stays
// with it until it changes hands.
int ownChoice(BotMain* bot, const Vec3& at)
{
    const int side = bot->getSide(), key = squadKey(bot);
    const double time = now();
    Choice& mine = choices[key];
    const bool fresh = time - mine.asked < 10.0;
    mine.asked = time;
    const std::vector<Objective>& all = objectives();
    const int known = static_cast<int>(all.size());
    if (mine.objective >= known)
        mine.objective = -1;
    if (mine.objective >= 0 && fresh && mine.ours == isOurs(all[mine.objective], side)
        && time - mine.since < (mine.ours ? 60.0 : 180.0))
        return mine.objective;
    std::vector<float> dearer(all.size(), 0.0f);
    for (std::map<int, double>::const_iterator it = mine.blocked.begin(); it != mine.blocked.end(); ++it)
        if (time < it->second && it->first >= 0 && it->first < known)
            dearer[it->first] += 1000.0f;
    for (std::map<int, Choice>::const_iterator it = choices.begin(); it != choices.end(); ++it)
        if (it->first != key && it->first < 100000 && it->first / 1000 == side && it->second.objective >= 0
            && it->second.objective < known && time - it->second.asked < 10.0)
            dearer[it->second.objective] += 60.0f;
    const int best = nearestFor(all, side, at, dearer);
    if (best >= 0 && best != mine.objective)
        say(LogSquad, "squad %d: no order, %s by itself: %s, %.0f m away", key,
            isOurs(all[best], side) ? "holds our flag" : "goes for a flag", all[best].name.c_str(),
            flat(orderPlace(all[best], 0, side), at));
    mine.objective = best;
    mine.ours = best >= 0 && isOurs(all[best], side);
    mine.since = time;
    return best;
}

// Everything is ours and the order is to go for their base, which nobody can take: most squads wait for them on the way
// out, out of the spawn points' reach; the others hold. Marching in there is what the original does.
bool siegeOf(BotMain* bot, Information* own, const Objective& theirs, Vec3& at)
{
    const float keep = tuning().Squad_siege;
    const int side = bot->getSide(), key = squadKey(bot);
    if (!(keep > 0.0f) || isOurs(theirs, side) || (key < 100000 && key % 3 == 2))
        return false;
    const Vec3 base = orderPlace(theirs, own, side);
    const std::vector<Objective>& all = objectives();
    int nearest = -1;
    float least = 1e9f;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        if (!isOpen(all[i]))
            continue;
        if (!isOurs(all[i], side))
            return false;                       // there is one to take
        if (flat(all[i].place, base) < least)
        {
            least = flat(all[i].place, base);
            nearest = static_cast<int>(i);
        }
    }
    if (nearest < 0)
        return false;
    const double time = now();
    Siege& siege = sieges[theirs.id];
    if (siege.from != nearest)
        siege = Siege();
    siege.from = nearest;
    if (!siege.known && time >= siege.next)
    {
        FootNavigator feet(own);
        Vec3 start = all[nearest].place, end = base;
        std::vector<Vec3> way;
        bool failed = !feet.settle(standsAt(own), start) || !feet.settle(standsAt(own), end);
        if (!failed && feet.route(300000 + side, start, end, way, failed))
        {
            const float length = routeLength(way);
            siege.at = routeAt(way, std::max(length - keep, length * 0.5f));
            siege.known = true;
            say(LogSquad, "side %d: every flag is ours, waits for them at %.0f/%.0f, %.0f m from %s", side, siege.at.x,
                siege.at.z, flat(siege.at, base), theirs.name.c_str());
        }
        else if (failed)
            siege.next = time + 60.0;
    }
    at = siege.at;
    return siege.known;
}

// The one the squad stays with, whatever it is told every few seconds; a player's word counts at once.
int missionOf(BotMain* bot, Choice& mine, int goal, double time)
{
    const int side = bot->getSide(), before = mine.mission.kept;
    const Objective* const on = objective(before);
    const bool stands = on && isOpen(*on) && isOurs(*on, side) == mine.missionOurs && !isCommanded(side);
    // On their way to where they start from, or in the attack: not for every whim.
    const std::map<int, Squad>::const_iterator squad = squads.find(squadKey(bot));
    const bool busy = squad != squads.end() && squad->second.hasDoor && squad->second.goal == before
                      && (!squad->second.through || time - squad->second.assault < 60.0);
    if (turnsTo(mine.mission, goal, stands, time, tuning().Squad_settles * (busy ? 4.0f : 1.0f)))
    {
        const Objective* const next = objective(goal);
        say(LogSquad, "squad %d: mission: %s%s, after %.0f s on %s", squadKey(bot), !next ? "a place" : isOurs(*next, side) ? "holds "
            : isOpen(*next) ? "takes " : "goes for ", next ? next->name.c_str() : "", time - mine.missionSince,
            !on ? "none" : on->name.c_str());
        mine.missionOurs = next && isOurs(*next, side);
        mine.missionSince = time;
    }
    return mine.mission.kept;
}

// Where those stand who are to keep off a place: fixed as long as the place does not move, for they ask while they are on their way. Each vehicle on the side
// that it comes from, or it would drive through what it is to keep off.
struct Stand { Vec3 of = {0.0f, 0.0f, 0.0f}, at = {0.0f, 0.0f, 0.0f}; double asked = -1000.0; };
typedef std::map<std::pair<int, unsigned int>, Stand> Stands;
Stands stands;                              // by mission and vehicle

Vec3 keepsAway(int mission, Information* own, int side, const Vec3& of, float metres, float least, double time)
{
    const Vec3 from = standsAt(own);
    const std::pair<int, unsigned int> who(mission, own->isOfType(ITSoldier) ? kNobody : own->isPrimary() ? own->getHandle() : own->getPrimaryObject(side));
    const bool fresh = !stands.count(who);
    for (Stands::iterator it = stands.begin(); fresh && it != stands.end();)
        if (time - it->second.asked > 60.0)
            stands.erase(it++);
        else
            ++it;
    Stand& mine = stands[who];
    if (fresh || flat(mine.of, of) > 12.0f)
    {
        mine.of = of;
        mine.at = standOff(from, of, metres, least);
    }
    mine.asked = time;
    return mine.at;
}

bool objectiveOf(BotMain* bot, Information* own, SquadPlan& plan, int& goal)
{
    plan.told = MissionNone;
    SquadCoordinator* const squad = squadOf(bot);
    const Told* const told = toldOf(bot);   // the commander, or a player (docs/bot-commander.md)
    const bool sent = told || (squad && squad->squadHasMission());
    const double time = now();
    Choice& mine = choices[squadKey(bot)];
    if (mine.lastAt < 0.0)
        mine.lastAt = time;                 // the round has begun: an order may be on its way
    goal = told ? told->goal : orderedObjective(bot);
    const Objective* aim = objective(goal);
    const bool base = aim && aim->action == ObjectiveTake && !isOpen(*aim);
    if (base && !isCommanded(bot->getSide()) && siegeOf(bot, own, *aim, plan.objective))
    {
        goal = -1;
        plan.flag = false;
        plan.owned = true;                  // to be there, not to take it
        plan.radius = 10.0f;
        return true;
    }
    if (told && !(base && told->rank == RankBrain))
        mine.lastAt = time;
    else if (!sent || (base && !isCommanded(bot->getSide())))
        goal = time - mine.lastAt < kNextOrder ? mine.last : ownChoice(bot, standsAt(own));
    else
    {
        mine.last = goal;
        mine.lastAt = time;
    }
    if (crewsServe() && !told)
        goal = missionOf(bot, mine, goal, time);
    plan.flag = false;
    plan.radius = 10.0f;
    aim = objective(goal);
    if (aim)
    {
        plan.objective = orderPlace(*aim, own, bot->getSide());
        plan.owned = isOurs(*aim, bot->getSide());
        plan.flag = aim->action == ObjectiveTake && isOpen(*aim);
        if (plan.flag)
        {
            plan.pole = aim->place;
            plan.radius = aim->radius;
            if (flat(plan.pole, plan.objective) > plan.radius * 0.5f
                || std::fabs(plan.pole.y - plan.objective.y) > plan.radius * 0.5f)
                plan.objective = plan.pole;         // the order's place would not take the flag
        }
        return true;
    }
    if (!sent)
        return false;
    if (told)
    {
        // A mere place, or something that stands there: theirs is approached like a flag of theirs, and held while one works.
        const MissionKind kind = told->mission.kind;
        plan.told = kind;
        plan.objective = told->mission.place;
        plan.owned = kind != MissionDestroy && kind != MissionTake;
        plan.radius = told->mission.radius;
        // Nobody walks up to a tank: from there on the launchers and the charges go by themselves. And what is to be covered from afar no vehicle drives to.
        if (own && (kind == MissionHunt || (kind == MissionWatch && !own->isOfType(ITSoldier))))
            plan.objective = kind == MissionHunt ? keepsAway(told->mission.id, own, bot->getSide(), told->mission.place, tuning().Orders_huntOff, 0.0f, time)
                                                 : keepsAway(told->mission.id, own, bot->getSide(), told->mission.place, 0.75f * tuning().Orders_coverFar, tuning().Orders_coverNear, time);
        return true;
    }
    plan.objective = squad->getSquadGotoPos();      // a place: to be there
    plan.owned = true;
    return true;
}

// How far he is from what takes the flag.
float toFlag(const SquadPlan& plan, const Vec3& at)
{
    if (!plan.flag)
        return flat(at, plan.objective);
    const float away = flat(at, plan.pole), up = at.y + kOrigin - plan.pole.y;
    return std::sqrt(away * away + up * up);
}

void collect(BotMain* bot, Information* own, Squad& squad, double time)
{
    SquadCoordinator* const all =
        advanced(LayerSquad) && !apart.count(bot->getBotId()) && !hasSeat(bot) && !isOnHisOwn(bot) ? squadOf(bot) : 0;
    Member& me = squad.members[bot->getBotId()];
    me.bot = bot;
    me.at = standsAt(own);
    me.seen = time;
    for (int i = 0; all && i < all->getNumberOfSquadMembers(); ++i)
    {
        SquadMember* const member = all->getSquadMember(i);
        BotMain* const other = member && member->isBot() ? static_cast<BotMain*>(member->getBot()) : 0;
        Information* const info = other && other != bot ? selfOf(other) : 0;
        if (!info || apart.count(other->getBotId()) || hasSeat(other) || !isFree(other, info) || other->isDeactivated() || isOnHisOwn(other))
            continue;
        Member& entry = squad.members[other->getBotId()];
        entry.bot = other;
        entry.at = standsAt(info);
        entry.seen = time;
    }
    // Whoever has died or taken a seat since is out at once: the plan asks each of them where he stands.
    for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end();)
        if (it->second.seen != time)
            it = squad.members.erase(it);
        else
            ++it;
}

void give(Member& member, TaskKind kind, const Vec3& place, float radius, const Vec3& look, double time, double longest)
{
    member.task = Task();
    member.task.id = ++lastTask;
    member.task.kind = kind;
    member.task.place = place;
    member.task.radius = radius;
    member.task.look = look;
    member.task.since = time;
    member.task.until = time + longest;
    member.arrived = false;
}

Vec3 towardsAngle(const Vec3& from, float angle, float metres)
{
    const Vec3 point = {from.x + std::cos(angle) * metres, from.y, from.z + std::sin(angle) * metres};
    return point;
}

void enter(Squad& squad, int key, SquadMode mode, double time, const char* why)
{
    SquadPlan& plan = squad.plan;
    say(LogSquad, "squad %d: %s -> %s: %s; %d on foot, %s %.0f m away", key, squadModeName(plan.mode),
        squadModeName(mode), why, plan.members, !plan.hasObjective ? "no objective" : plan.owned ? "our place" : "objective",
        plan.length);
    plan.mode = mode;
    plan.since = time;
    squad.holdSince = time;
    squad.boundSince = -1000.0;
    squad.turns = false;
    squad.active = 1;                       // the first turn brings element 0 forward
    for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it)
        it->second.task = Task();
}

// How far he goes in one go: less when they are shot at, more while the enemy is far.
float stretchOf(const SquadPlan& plan, const Vec3& at)
{
    const float metres = tuning().Squad_boundMetres;
    const float threat = plan.threats.empty() ? 1000.0f : flat(plan.threats[0].place, at);
    return plan.pressed ? metres * 0.65f : threat > 90.0f ? metres * 1.3f : metres;
}

void sendOn(Squad& squad, Member& member, double time, float metres)
{
    const SquadPlan& plan = squad.plan;
    const float to = std::min(member.along + metres, plan.length);
    give(member, TaskBound, routeAt(plan.route, to), std::max(to - member.along, 4.0f),
         plan.threats.empty() ? plan.objective : plan.threats[0].place, time, 20.0);
    member.moves = true;
}

void keepsWatch(Squad& squad, Member& member, double time)
{
    give(member, TaskCover, member.at, 2.0f, squad.plan.threats.empty() ? squad.plan.objective : squad.plan.threats[0].place,
         time, 20.0);
    member.moves = false;
}

// The other half's turn.
void nextBound(Squad& squad, int key, double time, const char* why)
{
    SquadPlan& plan = squad.plan;
    const int count = static_cast<int>(squad.members.size());
    squad.active = 1 - squad.active;
    squad.boundSince = time;
    ++squad.bounds;
    float front = 0.0f;
    int rank = 0;
    for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it)
        if (elementOf(rank++, count) != squad.active)
            front = std::max(front, it->second.along);
    rank = 0;
    int movers = 0;
    for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it)
    {
        Member& member = it->second;
        if (elementOf(rank++, count) != squad.active)
        {
            keepsWatch(squad, member, time);
            continue;
        }
        ++movers;
        // Past the others, but not further than one runs in one go.
        const float stretch = stretchOf(plan, member.at);
        sendOn(squad, member, time,
               std::max(stretch * 0.8f, std::min(std::max(front - member.along, 0.0f) + stretch * 0.8f, stretch * 1.6f)));
    }
    say(LogSquad, "squad %d: bound %d, element %d, %d men move, %d cover, %.0f m left: %s", key, squad.bounds,
        squad.active, movers, count - movers, plan.length - front, why);
}

bool supports(const Squad& squad, int rank, double time);
void shootsFromDoor(Squad& squad, Member& member, double time);

void runBounds(Squad& squad, int key, double time, float coordination)
{
    const Tuning& t = tuning();
    SquadPlan& plan = squad.plan;
    const int count = static_cast<int>(squad.members.size());
    const bool turns = plan.pressed && count > 2 && !supports(squad, 1, time);
    if (turns != squad.turns)
    {
        squad.turns = turns;
        say(LogSquad, "squad %d: %s, %.0f m left", key,
            turns ? "pressed: one half shoots, the other goes" : "no longer pressed: everyone goes on", plan.length);
        squad.boundSince = -1000.0;
    }
    if (!turns)
    {
        // Each for himself, from cover to cover, with a look around at each.
        int rank = 0;
        for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it, ++rank)
        {
            Member& member = it->second;
            if (supports(squad, rank, time))
            {
                shootsFromDoor(squad, member, time);
                continue;
            }
            const bool bound = member.task.kind == TaskBound;
            if (bound && !member.arrived && time < member.task.until)
                continue;
            const float patience = personalityOf(member.bot->getBotId()).patience;
            const double wait = pauseAt(t.Squad_pause, patience, count < 3, enemyInSight(member.bot) >= 0.0f,
                                        pressureOn(member.bot) > 0.12f || (!plan.threats.empty() && flat(plan.threats[0].place, member.at) < 90.0f));
            if (bound && member.arrived && member.failures == 0 && time - member.arrivedAt < wait)
                continue;
            sendOn(squad, member, time, stretchOf(plan, member.at));
        }
        return;
    }
    BoundRules rules;
    rules.shortest = t.Squad_boundShortest;
    rules.longest = t.Squad_boundLongest;
    rules.arrivedShare = 0.3f + 0.3f * coordination;        // the others wait for fewer of them when badly led
    int movers = 0, arrived = 0;
    for (std::map<unsigned int, Member>::const_iterator it = squad.members.begin(); it != squad.members.end(); ++it)
        if (it->second.moves && it->second.task.kind == TaskBound && !isNested(it->second.bot))
        {
            ++movers;
            arrived += it->second.arrived ? 1 : 0;
        }
    const double elapsed = time - squad.boundSince;
    if (elapsed < 100.0 && !boundOver(movers, arrived, elapsed, rules))
        return;
    nextBound(squad, key, time,
              elapsed > 100.0 ? "start" : arrived >= movers ? "all there" : elapsed > rules.longest ? "they took too long"
                                                                                                    : "enough are there");
}

// Where the way ends for now: at the objective, or on the shore before it.
Vec3 endOf(const Squad& squad) { return squad.whole.empty() || squad.plan.route.empty() ? squad.plan.objective : squad.plan.route.back(); }

// Nothing around: a point ahead on the way, beside the others, and the next one before he gets there.
void travel(Squad& squad, double time)
{
    const Tuning& t = tuning();
    SquadPlan& plan = squad.plan;
    const Vec3 end = endOf(squad);
    int rank = 0;
    for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it, ++rank)
    {
        Member& member = it->second;
        if (supports(squad, rank, time))
        {
            shootsFromDoor(squad, member, time);
            continue;
        }
        const bool going = member.task.kind == TaskTravel && !member.arrived;
        const bool last = flat(member.task.place, end) < 1.0f;
        if (going && (last || flat(member.at, member.task.place) > 13.0f))
            continue;
        const float to = member.along + t.Squad_travelMetres;
        Vec3 place = end;
        if (to < plan.length - 5.0f)
        {
            place = routeAt(plan.route, to);
            const Vec3 on = routeAt(plan.route, to + 4.0f);
            const float metres = flat(place, on);
            const float side = ((rank + member.failures) & 1 ? -1.0f : 1.0f) * ((rank + 1) / 2 + member.failures) * t.Squad_abreast;
            FootNavigator feet(selfOf(member.bot));
            if (metres > 0.5f && side != 0.0f)
            {
                const Vec3 beside = {place.x - (on.z - place.z) / metres * side, place.y, place.z + (on.x - place.x) / metres * side};
                Vec3 stops = place;
                feet.straight(place, beside, stops);
                place = stops;
            }
            if (!feet.settle(member.at, place))
                place = end;
        }
        give(member, TaskTravel, place, 2.0f, plan.objective, time, 1e6);
        member.task.hurry = plan.told == MissionRush;
        member.moves = true;
    }
}

// Everyone gets a place around the objective and a side to watch.
// The direction from which they are thought to come.
float expected(const SquadPlan& plan, const Vec3& from)
{
    const Vec3 ahead = plan.threats.empty() ? plan.forward : plan.threats[0].place;
    return plan.threats.empty() ? std::atan2(ahead.z, ahead.x) : std::atan2(ahead.z - from.z, ahead.x - from.x);
}

// Who of those who hold a place goes up to where one sees who comes, or stays there.
void postLookouts(Squad& squad, int key, double time)
{
    const SquadPlan& plan = squad.plan;
    int most = lookoutsOf(static_cast<int>(squad.members.size()));
    for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it)
    {
        Member& member = it->second;
        if (member.task.kind != TaskHold || !member.task.high)
            continue;
        if (most > 0 && time < member.task.until && member.failures < 2 && keepLookout(member.bot, member.task.place, 4.0))
        {
            --most;
            if (member.arrived)             // one direction after the other
                lookFrom(member.task.place, expected(plan, member.task.place), static_cast<unsigned int>((time - member.arrivedAt) / 7.0), member.task.look);
            continue;
        }
        member.lookNot = time + (member.failures > 1 ? 120.0 : 10.0);
        member.task = Task();
    }
    // Not for the few seconds in which they make sure of a flag they have just taken, and nobody leaves a fight for it.
    if (most <= 0 || time < squad.postAt || time - plan.since < tuning().Squad_secure + 2.0f || time - squad.contactTime < 6.0)
        return;
    squad.postAt = time + 1.5;
    Member* who = 0;
    Vec3 where = {0.0f, 0.0f, 0.0f};
    float best = 0.12f, high = 0.0f;        // a man with a rifle and a fair roof come to some 0.25
    for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it)
    {
        Member& member = it->second;
        Information* const own = member.bot ? selfOf(member.bot) : 0;
        if (!own || !isOnFoot(own) || time < member.lookNot || member.task.high || isNested(member.bot) || flat(member.at, plan.objective) > 70.0f)
            continue;
        float score = 0.0f;
        const Lookout* const post = lookoutFor(member.bot, own, plan.objective, score);
        if (post && score > best)
        {
            best = score;
            who = &member;
            where = post->at;
            high = post->facts.high;
        }
    }
    Vec3 ahead = where;
    if (!who || !lookFrom(where, expected(plan, where), 0, ahead) || !keepLookout(who->bot, where, 4.0))
        return;
    give(*who, TaskHold, where, 6.0f, ahead, time, 600.0);
    who->task.high = true;
    who->moves = false;
    who->failures = 0;
    say(LogSquad, "squad %d: bot %u goes up to keep the lookout, %.0f/%.0f, %.0f m up, %.0f m to go (worth %.2f)", key, who->bot->getBotId(), where.x,
        where.z, high, metresTo(who->at, where), best);
}

void spread(Squad& squad, int key, double time, TaskKind kind, float within)
{
    SquadPlan& plan = squad.plan;
    const bool again = kind == TaskHold && time - squad.holdSince > tuning().Squad_holdTime;
    if (again)
    {
        squad.holdSince = time;
        say(LogSquad, "squad %d: holds since a while, new places", key);
    }
    const int count = static_cast<int>(squad.members.size());
    const Vec3 middle = endOf(squad);
    const Vec3 ahead = plan.threats.empty() ? plan.forward : plan.threats[0].place;
    const float angle = plan.threats.empty() ? std::atan2(ahead.z, ahead.x)
                                             : std::atan2(ahead.z - middle.z, ahead.x - middle.x);
    int rank = 0;
    for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it, ++rank)
    {
        Member& member = it->second;
        if (member.task.kind == kind && (!again || member.task.high) && time < member.task.until)
            continue;
        const float mine = sectorAngle(rank, count, angle, plan.threats.empty());
        give(member, kind, towardsAngle(middle, mine, within * 0.5f), within, towardsAngle(middle, mine, 80.0f),
             time, 600.0);
        member.moves = false;
    }
}

// Looked for while they come, a few at a time: where one can stand, and whether the place is in sight from there.
void seekOverlooks(Squad& squad, int key, const Vec3& from, Information* own)
{
    static const float kFar[] = {0.75f, 0.45f, 0.17f};         // of the way from the nearest to the farthest
    const float nearest = tuning().Orders_coverNear, wide = std::max(tuning().Orders_coverFar - nearest, 1.0f);
    const Vec3& of = squad.plan.objective;
    if (squad.overlookStep < 0 || flat(squad.overlooked, of) > 3.0f)
    {
        squad.overlooked = of;
        squad.overlookFrom = std::atan2(from.z - of.z, from.x - of.x);
        squad.overlookStep = 0;
        squad.overlookCost = 0.0;
        squad.overlooks.clear();
    }
    if (squad.overlookStep >= kOverlooks)
        return;
    const std::chrono::steady_clock::time_point began = std::chrono::steady_clock::now();
    FootNavigator feet(own);
    for (int i = 0; i < 8 && squad.overlookStep < kOverlooks; ++i, ++squad.overlookStep)
    {
        const int way = squad.overlookStep / 3;         // the side from which they come first, then further and further round
        const float angle = squad.overlookFrom + static_cast<float>((way + 1) / 2 * (way % 2 ? 1 : -1)) * (6.2831853f / 16.0f);
        Overlook one;
        one.at = towardsAngle(of, angle, nearest + wide * kFar[squad.overlookStep % 3]);
        one.facts.nearest = nearest;
        one.facts.farthest = nearest + wide;
        one.at.y = feet.ground(one.at.x, one.at.z, of.y);
        if (!feet.settle(from, one.at) || isWet(one.at, kWades))
            continue;
        one.facts.away = flat(one.at, of);
        one.facts.up = one.at.y - of.y;
        one.facts.sees = clearLine(above(one.at, kEyes), above(of, 1.2f));
        squad.overlooks.push_back(one);
    }
    squad.overlookCost += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - began).count();
    if (squad.overlookStep < kOverlooks)
        return;
    int seeing = 0;
    for (std::size_t i = 0; i < squad.overlooks.size(); ++i)
        seeing += squad.overlooks[i].facts.sees ? 1 : 0;
    for (std::size_t i = 0; !seeing && i < squad.overlooks.size(); ++i)
        squad.overlooks[i].facts.sees = true;           // it lies in a hollow or between walls: then at least all round it
    say(LogSquad, "squad %d: %d places from which to cover %.0f/%.0f, %d of them see it (%.2f ms in %d goes)", key, static_cast<int>(squad.overlooks.size()), of.x, of.z, seeing,
        0.001 * squad.overlookCost, kOverlooks / 8);
}

// How near the straight way from one place to another comes to a third one.
float passes(const Vec3& from, const Vec3& to, const Vec3& by)
{
    const float x = to.x - from.x, z = to.z - from.z, all = x * x + z * z;
    const float part = all > 0.01f ? std::max(0.0f, std::min(1.0f, ((by.x - from.x) * x + (by.z - from.z) * z) / all)) : 0.0f;
    const Vec3 on = {from.x + x * part, from.y, from.z + z * part};
    return flat(on, by);
}

// Everyone at another place from which he has it in sight, behind something if there is anything: he shoots at whoever shows himself there.
void watchOver(Squad& squad, int key, double time)
{
    SquadPlan& plan = squad.plan;
    if (squad.overlookStep < kOverlooks)
        return;                             // a moment yet
    for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it)
    {
        Member& member = it->second;
        const bool posted = member.task.kind == TaskHold && member.task.high && flat(member.task.look, plan.objective) < 1.0f;
        if (posted && !member.failures && time < member.task.until)
            continue;
        for (std::size_t i = 0; posted && member.failures && i < squad.overlooks.size(); ++i)
            squad.overlooks[i].refused = squad.overlooks[i].refused || flat(squad.overlooks[i].at, member.task.place) < 5.0f;
        member.failures = 0;
        const Overlook* best = 0;
        float most = 0.0f;
        for (std::size_t i = 0; i < squad.overlooks.size(); ++i)
        {
            const Overlook& one = squad.overlooks[i];
            WatchFacts facts = one.facts;
            facts.walk = metresTo(member.at, one.at);
            for (std::map<unsigned int, Member>::const_iterator mate = squad.members.begin(); mate != squad.members.end(); ++mate)
                if (mate != it && mate->second.task.kind == TaskHold && mate->second.task.high)
                    facts.mate = std::min(facts.mate, flat(mate->second.task.place, one.at));
            facts.crosses = flat(member.at, plan.objective) > 15.0f && passes(member.at, one.at, plan.objective) < 15.0f;
            const float worth = one.refused ? 0.0f : watchWorth(facts);
            if (worth <= most)
                continue;
            most = worth;
            best = &one;
        }
        // With none left for him: his side of it, and when he does not get there either, where he is.
        Vec3 round = towardsAngle(plan.objective, sectorAngle(static_cast<int>(std::distance(squad.members.begin(), it)), plan.members, squad.overlookFrom, false), 0.5f * tuning().Orders_coverFar);
        if (posted && flat(member.task.place, round) < 6.0f)
            round = member.at;
        give(member, TaskHold, best ? best->at : round, best ? 8.0f : 15.0f, above(plan.objective, 1.2f), time, 600.0);
        member.task.high = true;
        member.moves = false;
        say(LogSquad, "squad %d: bot %u covers %.0f/%.0f from %.0f/%.0f, %.0f m off, %.0f m up, %.0f m to go (worth %.2f)", key, member.bot->getBotId(), plan.objective.x,
            plan.objective.z, member.task.place.x, member.task.place.z, flat(member.task.place, plan.objective), member.task.place.y - plan.objective.y,
            flat(member.at, member.task.place), most);
    }
}

void updateRoute(Squad& squad, int key, const Member& lead, Information* own, double time)
{
    SquadPlan& plan = squad.plan;
    const Vec3& to = squad.hasDoor && !squad.through ? squad.door : plan.objective;
    const bool moved = flat(squad.routeTo, to) > 4.0f;
    const bool off = (squad.routed || !MeshNavigator::serves()) && !plan.route.empty()
                     && flat(routeAt(plan.route, routeProgress(plan.route, lead.at)), lead.at) > 30.0f;
    if (!plan.route.empty() && !moved && !(off && time - squad.routeTime > 5.0) && time - squad.routeTime < 60.0)
        return;
    if (plan.route.empty() || moved)
    {
        // The straight line until the search is done.
        plan.route.clear();
        plan.route.push_back(lead.at);
        plan.route.push_back(to);
        squad.routeTime = -1000.0;
        squad.routed = false;
        squad.whole.clear();
        plan.swim = Swim();
    }
    squad.routeTo = to;
    std::vector<Vec3> way;
    bool failed = false;
    FootNavigator feet(own);
    if (feet.route(key, lead.at, to, way, failed))
    {
        plan.route.swap(way);
        squad.routeTime = time;
        squad.routed = true;
        squad.whole.clear();
        plan.whole = routeLength(plan.route);
        plan.swim = MeshNavigator::serves() ? swimOf(plan.route, [](const Vec3& at) { return isWet(at, kWades); }) : Swim();
        plan.lands = plan.swim.last < 0.0f ? plan.objective : routeAt(plan.route, plan.swim.last);
        char wet[80] = "";
        if (plan.swim.metres > 0.0f)
            std::snprintf(wet, sizeof(wet), ", %.0f m of it to swim, %.0f m at a stretch", plan.swim.metres, plan.swim.longest);
        say(LogSquad, "squad %d: route of %.0f m in %d legs%s", key, plan.whole, static_cast<int>(plan.route.size()) - 1, wet);
    }
    else if (failed && squad.hasDoor && !squad.through)
    {
        squad.through = true;               // no way to there: straight on, then
        plan.route.clear();
    }
    else if (failed)
    {
        squad.routeTime = time - 45.0;      // asked again in a while
        cannotReach(lead.bot);
        const std::map<int, Choice>::iterator mine = choices.find(squadKey(lead.bot));
        if (mine != choices.end() && time - mine->second.asked < 1.0 && !apart.count(lead.bot->getBotId()))
        {
            if (mine->second.objective >= 0)
                mine->second.blocked[mine->second.objective] = time + 90.0;
            mine->second.since = -1000.0;           // another one, if there is
        }
        if (sayDue(0x51000000u + key, 20.0))
            say(LogSquad, "squad %d: no route to %.0f/%.0f, straight on", key, plan.objective.x, plan.objective.z);
    }
}

// Before water that is too wide to swim the way ends on the shore, until there is a boat for them (CrewBrain.cpp) or none has come.
void fords(Squad& squad, int key, const Member& lead, double time)
{
    const Tuning& t = tuning();
    SquadPlan& plan = squad.plan;
    if (!squad.routed || plan.route.size() < 2)
        return;
    FordFacts facts;
    // What lies beside them is not over the water, whichever way leads round to it.
    facts.longest = crewsServe() && t.Cross_active > 0.0f && flat(lead.at, plan.objective) > plan.radius + 20.0f ? plan.swim.longest : 0.0f;
    facts.easy = t.Cross_swims;
    facts.most = t.Cross_most;
    facts.patience = t.Cross_patience;
    facts.afloat = isWet(lead.at, kWades);
    facts.boats = boatsNear(lead.at);
    const std::vector<Vec3>& whole = squad.whole.empty() ? plan.route : squad.whole;
    const float edge = std::max(0.0f, plan.swim.from - 3.0f);
    const bool there = facts.longest > facts.easy && routeProgress(whole, lead.at) > edge - 25.0f;
    squad.shoreSince = !there ? -1.0 : squad.shoreSince < 0.0 ? time : squad.shoreSince;
    facts.waited = squad.shoreSince < 0.0 ? 0.0 : time - squad.shoreSince;
    const Ford ford = fordBy(facts);
    if (ford == FordGivesUp)
    {
        cannotReach(lead.bot);
        const std::map<int, Choice>::iterator mine = choices.find(squadKey(lead.bot));
        if (mine != choices.end() && !toldOf(lead.bot) && mine->second.objective >= 0)
        {
            mine->second.blocked[mine->second.objective] = time + 180.0;
            mine->second.since = -1000.0;           // somewhere on this side of the water
        }
    }
    const bool waits = ford != FordSwims;
    if (waits == !squad.whole.empty())
        return;
    if (!waits)
    {
        plan.route.swap(squad.whole);
        squad.whole.clear();
        say(LogSquad, "squad %d: %s", key, facts.afloat ? "is in the water: on" : "no boat has come, they swim");
        return;
    }
    squad.whole = plan.route;
    std::vector<Vec3> dry(1, plan.route.front());
    float along = 0.0f;
    for (std::size_t i = 1; i < squad.whole.size(); ++i)
    {
        along += flat(squad.whole[i - 1], squad.whole[i]);
        if (along >= edge)
            break;
        dry.push_back(squad.whole[i]);
    }
    dry.push_back(routeAt(squad.whole, edge));
    plan.route.swap(dry);
    say(LogSquad, "squad %d: %.0f m of water at a stretch: to the shore at %.0f/%.0f, and a boat", key, plan.swim.longest, plan.route.back().x, plan.route.back().z);
}

// ---- the leader

bool isDefended(BotMain* bot, const Objective& aim, int& seen)
{
    std::vector<Contact> known;
    contactsOf(bot, aim.place, known, 20.0, 60.0f, 4);
    seen = static_cast<int>(known.size());
    return seen > 0 || isOurs(aim, 3 - bot->getSide());
}

// How to take it: once for each mission, and again when they have been beaten back or come from somewhere else.
void plans(Squad& squad, int key, const Member& lead, Information* own, int goal, double time)
{
    const Tuning& t = tuning();
    SquadPlan& plan = squad.plan;
    // Set down somewhere else by a vehicle; more of them by now; or nobody was there when he last thought about it.
    const bool still = goal == squad.goal && squad.tactic == TacticStraight && !squad.through;
    const float since = static_cast<float>(time - squad.goalAt);
    float moved = 1e9f;
    for (std::map<unsigned int, Member>::const_iterator it = squad.members.begin(); it != squad.members.end(); ++it)
        moved = std::min(moved, flat(it->second.at, squad.plannedAt));
    const bool beyond = squad.hasDoor && squad.beyond != goal && since > 10.0f
                        && flat(lead.at, squad.door) > flat(lead.at, plan.objective) + 15.0f;       // once for each mission
    const bool again = !squad.through && since > 4.0f
                       && (beyond || (own && own->isOfType(ITSoldier) && moved > 60.0f + kRunsAtMost * since)       // no man runs that far
                           || (still && plan.length > 90.0f && (plan.members > squad.plannedFor + 1 || time - squad.goalAt > 10.0)));
    if (goal == squad.goal && !again)
        return;
    const Objective* const aim = objective(goal);
    squad.beyond = beyond ? goal : goal == squad.goal ? squad.beyond : -1;
    squad.plannedFor = plan.members;
    squad.goal = goal;
    squad.goalAt = time;
    squad.plannedAt = lead.at;
    squad.tactic = TacticStraight;
    squad.hasDoor = squad.through = false;
    squad.doorSince = -1.0;
    squad.crew.clear();
    squad.orders.drop(OrderGather);
    if (!aim || !plan.flag || plan.owned || !(t.Squad_tactics > 0.0f) || !MeshNavigator::serves() || plan.members < 2)
        return;
    int seen = 0;
    TacticFacts facts;
    facts.members = plan.members;
    facts.defended = isDefended(lead.bot, *aim, seen);
    facts.left = plan.length;
    squad.tactic = tacticFor(facts);
    if (squad.tactic == TacticStraight)
    {
        if (facts.left > 40.0f && !still)
            say(LogCommander, "squad %d: %s, %.0f m, %d on foot, %s: %s", key, aim->name.c_str(), facts.left, facts.members,
                facts.defended ? "defended" : "nobody there", tacticName(squad.tactic));
        return;
    }
    // Eight places round it, and the one on the straight way.
    const Vec3 to = plan.objective;
    const int side = lead.bot->getSide();
    const float ring = std::min(t.Squad_door, plan.length * 0.7f);
    FootNavigator feet(own);
    float least = 1e6f;
    bool hidden = false;
    for (int i = -1; i < 8; ++i)
    {
        Vec3 at = i < 0 ? routeAt(plan.route, std::max(0.0f, plan.length - ring)) : towardsAngle(to, 0.7853982f * i, ring);
        if (i >= 0 && (!feet.settle(lead.at, at) || std::fabs(flat(at, to) - ring) > 20.0f))
            continue;
        DoorFacts door;
        const float angle = std::atan2(at.z - to.z, at.x - to.x);
        door.straight = plan.length;
        door.metres = i < 0 ? plan.length : (flat(lead.at, at) + flat(at, to)) * 1.25f;
        door.seen = clearLine(above(plan.flag ? plan.pole : to, kEyes), above(at, kKneeHead));
        for (std::size_t j = 0; j < plan.threats.size() && !door.seen; ++j)
            door.seen = clearLine(eyesOf(plan.threats[j]), above(at, kKneeHead));
        for (std::size_t j = 0; j < repulses.size(); ++j)
            if (repulses[j].side == side && repulses[j].objective == goal && time < repulses[j].until)
                door.repelled = std::min(door.repelled, apartBy(angle, repulses[j].angle));
        for (std::map<int, Squad>::const_iterator it = squads.begin(); it != squads.end(); ++it)
            if (it->first != key && it->first / 1000 == side && it->second.goal == goal && it->second.hasDoor && it->second.plan.members)
                door.others = std::min(door.others, apartBy(angle, it->second.doorAngle));
        const float cost = doorCost(door);
        if (cost >= least)
            continue;
        least = cost;
        squad.door = at;
        squad.doorAngle = angle;
        squad.doorRest = flat(at, to) * 1.2f;
        hidden = !door.seen;
    }
    if (least >= 1e6f)
    {
        squad.tactic = TacticStraight;
        return;
    }
    squad.hasDoor = true;
    plan.route.clear();
    say(LogCommander, "squad %d: %s, %.0f m, %d on foot, %s, %d of them seen there: %s, from %.0f/%.0f, %.0f m before it, %s, %.0f s dearer", key,
        aim->name.c_str(), facts.left, facts.members, isOurs(*aim, 3 - side) ? "theirs" : "nobody's", seen, tacticName(squad.tactic),
        squad.door.x, squad.door.z, flat(squad.door, to), hidden ? "out of their sight" : "in their sight", least);
}

// Whether they have what it takes to start, and what came of it.
void leadsOn(Squad& squad, int key, int side, double time)
{
    SquadPlan& plan = squad.plan;
    if (squad.hasDoor && !squad.through)
    {
        StartFacts facts;
        facts.members = plan.members;
        for (std::map<unsigned int, Member>::const_iterator it = squad.members.begin(); it != squad.members.end(); ++it)
            facts.there += flat(it->second.at, squad.door) < 14.0f ? 1 : 0;
        if (facts.there && squad.doorSince < 0.0)
        {
            squad.doorSince = time;
            squad.orders.push(OrderGather, time, 40.0);
        }
        facts.waited = squad.doorSince < 0.0 ? 0.0f : static_cast<float>(time - squad.doorSince);
        facts.pressed = plan.pressed;
        facts.armour = armourComing(side, plan.flag ? plan.pole : plan.objective);
        StartRules rules;
        rules.longest = tuning().Squad_gather;
        if (!starts(facts, rules) && time - squad.goalAt < 150.0)
            return;
        squad.through = true;
        squad.assault = time;
        squad.orders.drop(OrderGather);
        squad.crew.clear();
        for (std::map<unsigned int, Member>::const_iterator it = squad.members.begin(); it != squad.members.end(); ++it)
            squad.crew.push_back(it->first);
        say(LogCommander, "squad %d: goes, %d of %d are there after %.0f s%s%s", key, facts.there, facts.members, facts.waited,
            facts.pressed ? ", shot at" : "", facts.armour >= 0.0f ? ", with armour" : "");
        return;
    }
    if (squad.crew.size() < 3 || time - squad.assault > 90.0 || squad.goal < 0)
        return;
    int lost = 0;
    for (std::size_t i = 0; i < squad.crew.size(); ++i)
    {
        Bot* const bot = IBotManager::instance->getBotFromId(squad.crew[i]);
        lost += !bot || bot->isDead() ? 1 : 0;
    }
    if (lost * 2 < static_cast<int>(squad.crew.size()) + 1)
        return;
    const Repulse one = {side, squad.goal, squad.doorAngle, time + 150.0};
    repulses.push_back(one);
    if (repulses.size() > 40)
        repulses.erase(repulses.begin());
    const Objective* const aim = objective(squad.goal);
    say(LogCommander, "squad %d: beaten back from %s after %.0f s, %d of %d lost: from elsewhere next time", key, aim ? aim->name.c_str() : "?",
        time - squad.assault, lost, static_cast<int>(squad.crew.size()));
    squad.crew.clear();
    squad.goal = -1;                        // he thinks again
}

// One half stays where they started from and shoots, for a while.
bool supports(const Squad& squad, int rank, double time)
{
    return squad.tactic == TacticSupport && squad.through && (rank & 1) && time - squad.assault < tuning().Squad_support
           && squad.plan.members >= 3;
}

void shootsFromDoor(Squad& squad, Member& member, double time)
{
    if (member.task.kind != TaskCover || flat(member.task.place, squad.door) > 1.0f)
        give(member, TaskCover, squad.door, 12.0f, squad.plan.objective, time, 30.0);
    member.moves = false;
}

// Those who are there wait behind something, the others come.
void gather(Squad& squad, double time)
{
    int rank = 0;
    for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it, ++rank)
    {
        Member& member = it->second;
        const bool there = flat(member.at, squad.door) < 14.0f;
        const TaskKind kind = there ? TaskCover : TaskTravel;
        if (member.task.kind == kind && flat(member.task.place, squad.door) < 6.0f && time < member.task.until && (there || !member.arrived))
            continue;
        give(member, kind, there ? squad.door : towardsAngle(squad.door, 1.3f * rank, 3.0f), there ? 10.0f : 3.0f, squad.plan.objective, time, 60.0);
        member.moves = !there;
    }
}

} // namespace

const char* squadModeName(int mode)
{
    static const char* const names[kSquadModes] = {"free", "travel", "bounds", "capture", "hold", "gather"};
    return mode >= 0 && mode < kSquadModes ? names[mode] : "?";
}

int beatenBack(int side, int goal)
{
    const double time = now();
    int count = 0;
    for (std::size_t i = 0; i < repulses.size(); ++i)
        count += repulses[i].side == side && repulses[i].objective == goal && time < repulses[i].until ? 1 : 0;
    return count;
}

void forgetSquads()
{
    forgetObjectives();
    squads.clear();
    choices.clear();
    sieges.clear();
    groups.clear();
    repulses.clear();
    stands.clear();
    forgetSupplies();
    apart.clear();
}

const SquadPlan& squadPlan(BotMain* bot, Information* own)
{
    const double time = now();
    if (time < lastTime - 1.0)
        forgetSquads();                     // the next map
    lastTime = time;
    sortOut(bot, time);
    const int key = keyOf(bot);
    Squad& squad = squads[key];
    SquadPlan& plan = squad.plan;
    if (time < squad.next && squad.members.count(bot->getBotId()))
        return plan;
    squad.next = time + 0.4;
    collect(bot, own, squad, time);
    plan.members = static_cast<int>(squad.members.size());
    Member lead = squad.members.begin()->second;
    Information* const leadInfo = selfOf(lead.bot);

    const Tuning& t = tuning();
    const float coordination = difficultyOf(bot->getSide()).coordination;
    contactsOf(lead.bot, lead.at, plan.threats, t.Squad_contactAge, t.Danger_range, 4);
    if (!plan.threats.empty())
        squad.contactTime = time;
    for (std::map<unsigned int, Member>::const_iterator it = squad.members.begin(); it != squad.members.end(); ++it)
    {
        const float foe = enemyInSight(it->second.bot);
        if (pressureOn(it->second.bot) > t.Squad_pressure || (foe >= 0.0f && foe < t.Squad_closeBy))
            squad.pressedUntil = time + 4.0;
    }
    plan.pressed = time < squad.pressedUntil;

    const Vec3 before = plan.objective;
    const bool had = plan.hasObjective;
    int goal = -1;
    plan.hasObjective = objectiveOf(lead.bot, leadInfo ? leadInfo : own, plan, goal);
    // A flag just taken is secured first; the next order waits.
    const Objective* const taken = objective(squad.taking);
    if (taken && isOurs(*taken, bot->getSide()))
    {
        squad.taking = -1;
        squad.secureUntil = time + t.Squad_secure;
        squad.orders.push(OrderSecure, time, t.Squad_secure);
        say(LogSquad, "squad %d: the flag is ours, secures it for %.0f s", key, t.Squad_secure);
        if (!squad.crew.empty())
            say(LogCommander, "squad %d: has %s after %.0f s, %s", key, taken->name.c_str(), time - squad.assault, tacticName(squad.tactic));
        squad.crew.clear();
        squad.goal = -1;
        squad.hasDoor = false;
        squad.tactic = TacticStraight;
    }
    const bool secures = time < squad.secureUntil && plan.told != MissionRush;
    if (secures)
    {
        plan.told = MissionNone;
        plan.hasObjective = plan.owned = true;
        plan.objective = squad.takenAt;
        plan.radius = squad.takenRadius;
    }
    if (plan.hasObjective)
    {
        // Often inside a flag pole or a wall: the closest place one can walk to.
        const Vec3 order = plan.objective;
        if (flat(order, squad.order) > 0.5f)
        {
            squad.order = squad.settled = order;
            FootNavigator(leadInfo ? leadInfo : own).settle(lead.at, squad.settled);
        }
        plan.objective = squad.settled;
    }
    if (!plan.hasObjective || (had && flat(before, plan.objective) > 4.0f))
    {
        plan.route.clear();
        plan.length = 0.0f;
    }
    float closest = 1e9f, toTake = 1e9f, front = 0.0f;
    if (plan.hasObjective)
    {
        updateRoute(squad, key, lead, leadInfo ? leadInfo : own, time);
        fords(squad, key, lead, time);
        plan.length = routeLength(plan.route) + (squad.hasDoor && !squad.through ? squad.doorRest : 0.0f);
        if (!secures && !(plan.swim.longest > tuning().Cross_swims && crewsServe() && tuning().Cross_active > 0.0f))      // over the water they come where they can
        {
            plans(squad, key, lead, leadInfo ? leadInfo : own, goal, time);
            leadsOn(squad, key, bot->getSide(), time);
            if (plan.route.empty())         // to where they start from now, or on from there
            {
                updateRoute(squad, key, lead, leadInfo ? leadInfo : own, time);
                plan.length = routeLength(plan.route) + (squad.hasDoor && !squad.through ? squad.doorRest : 0.0f);
            }
        }
        for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it)
        {
            it->second.along = routeProgress(plan.route, it->second.at);
            front = std::max(front, it->second.along);
            closest = std::min(closest, flat(it->second.at, plan.objective));
            toTake = std::min(toTake, toFlag(plan, it->second.at));
        }
        const Vec3 last = plan.route.size() > 1 ? plan.route[plan.route.size() - 2] : lead.at;
        const float metres = flat(last, plan.objective);
        if (plan.told == MissionWatch && closest < 100.0f + t.Orders_coverFar)
            seekOverlooks(squad, key, lead.at, leadInfo ? leadInfo : own);
        if (metres > 1.0f)
        {
            plan.forward.x = (plan.objective.x - last.x) / metres;
            plan.forward.y = 0.0f;
            plan.forward.z = (plan.objective.z - last.z) / metres;
        }
    }
    const float left = plan.length - front;

    SquadMode mode = SquadFree;
    const char* why = "no mission";
    if (ledByPlayer(bot) && !toldOf(bot))
        why = "led by a player";
    else if (plan.hasObjective)
    {
        const bool contact = !plan.threats.empty() && plan.told != MissionRush;          // who is to be there at once does not stop to fight
        const bool wasNear = plan.mode == SquadBounds;
        if (!squad.whole.empty() && !contact && left < (plan.mode == SquadHold ? 30.0f : 14.0f))
        {
            mode = SquadHold;
            why = "waits on the shore for a boat";
        }
        else if (plan.told == MissionWatch)
        {
            const bool near = closest < t.Orders_coverFar + (plan.mode == SquadHold ? 25.0f : 0.0f);
            mode = near ? SquadHold : contact || (wasNear && time - squad.contactTime < 3.0) ? SquadBounds : SquadTravel;
            why = near ? "covers it from here" : contact ? "contact" : "nothing around";
        }
        else if (plan.owned && closest < t.Squad_holdRadius * (plan.mode == SquadHold ? 2.0f : 1.0f))
        {
            mode = SquadHold;
            why = secures ? "secures the flag" : "our place";
        }
        else if (!plan.owned && toTake < plan.radius * (plan.mode == SquadCapture ? 1.3f : 0.9f))
        {
            mode = SquadCapture;
            why = "in the flag's radius";
        }
        else if (squad.orders.has(OrderGather) && squad.hasDoor && !squad.through)
        {
            mode = SquadGather;
            why = "waits for the others where they start from";
        }
        else if (contact || (wasNear && time - squad.contactTime < 3.0))
        {
            mode = SquadBounds;
            why = "contact";
        }
        else if (!plan.owned && squad.whole.empty() && left < t.Squad_cautionRange * coordination + (wasNear ? 15.0f : 0.0f))
        {
            mode = SquadBounds;
            why = "close to a place that is not ours";
        }
        else
        {
            mode = SquadTravel;
            why = "nothing around";
        }
    }
    if (mode == SquadCapture && goal >= 0)
    {
        squad.taking = goal;
        squad.takenAt = plan.objective;
        squad.takenRadius = plan.radius;
    }
    else if (mode != SquadCapture && mode != SquadBounds)
        squad.taking = -1;                  // someone else's work, or too far by now
    if (mode != plan.mode)
        enter(squad, key, mode, time, why);

    if (mode == SquadBounds)
        runBounds(squad, key, time, coordination);
    else if (mode == SquadCapture)
        spread(squad, key, time, TaskCapture, std::max(plan.radius * 0.8f, 3.0f));
    else if (mode == SquadHold && plan.told == MissionWatch && squad.whole.empty())
        watchOver(squad, key, time);
    else if (mode == SquadHold)
    {
        // "Hold", from his leader to one of them: there, and not somewhere about.
        const Told* const told = toldOf(bot);
        const bool there = told && told->rank == RankStance && told->mission.kind == MissionHold;
        if (!there)
            postLookouts(squad, key, time);
        spread(squad, key, time, TaskHold, there ? std::min(t.Squad_holdRadius, told->mission.radius) : t.Squad_holdRadius);
    }
    else if (mode == SquadTravel)
        travel(squad, time);
    else if (mode == SquadGather)
        gather(squad, time);
    else
        for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it)
            if (it->second.task.kind != TaskNone || it->second.task.id == 0)
                give(it->second, TaskNone, plan.objective, plan.radius, plan.objective, time, 1e6);
    return plan;
}

bool missionPlace(BotMain* bot, Information* own, Vec3& place)
{
    const std::map<int, Squad>::const_iterator planned = squads.find(keyOf(bot));
    if (planned != squads.end())
    {
        place = planned->second.plan.objective;
        return planned->second.plan.hasObjective;
    }
    const Objective* const aim = objective(orderedObjective(bot));
    if (!aim || !own || !own->getMobile())
        return false;
    place = orderPlace(*aim, own, bot->getSide());
    if (aim->action == ObjectiveTake && isOpen(*aim) && flat(aim->place, place) > aim->radius)
        place = aim->place;
    return true;
}

const char* orderOf(BotMain* bot)
{
    SquadCoordinator* const squad = squadOf(bot);
    if (!squad || !squad->squadHasMission())
        return "none";
    const Objective* const aim = objective(orderedObjective(bot));
    if (!aim)
        return "a place";
    const bool ours = isOurs(*aim, bot->getSide());
    return aim->action == ObjectiveTake && isOpen(*aim) ? (ours ? "our flag" : "a flag to take") : ours ? "our base" : "their base";
}

bool goalOf(BotMain* bot, Information* own, SquadPlan& plan, int& goal) { return objectiveOf(bot, own, plan, goal); }

const SquadPlan* knownPlan(BotMain* bot)
{
    const std::map<int, Squad>::const_iterator squad = squads.find(keyOf(bot));
    return squad == squads.end() ? 0 : &squad->second.plan;
}

bool coversOthers(BotMain* bot)
{
    const std::map<int, Squad>::const_iterator at = squads.find(keyOf(bot));
    if (at == squads.end() || at->second.plan.threats.empty())
        return false;
    const Squad& squad = at->second;
    const std::map<unsigned int, Member>::const_iterator own = squad.members.find(bot->getBotId());
    if (own == squad.members.end() || own->second.moves)
        return false;
    int rank = 0;
    const double time = now();
    for (std::map<unsigned int, Member>::const_iterator it = squad.members.begin(); it != squad.members.end(); ++it, ++rank)
    {
        if (it == own && supports(squad, rank, time))
            return true;
        if (it != own && it->second.moves && !it->second.arrived && squad.plan.mode == SquadBounds)
            return true;
    }
    return false;
}

const SquadPlan* missionPlan(int key)
{
    const std::map<int, Squad>::const_iterator squad = squads.find(key);
    return squad == squads.end() || !squad->second.plan.hasObjective ? 0 : &squad->second.plan;
}

const Task& taskOf(BotMain* bot)
{
    static const Task none;
    static Task board;
    static unsigned int who = kNobody;
    if (tuning().Observer_holds < 0.0f)
        who = kNobody;
    else if (static_cast<float>(bot->getPlayer()->getId()) == tuning().Observer_holds)
    {
        static Task still;
        if (who != bot->getBotId())
        {
            who = bot->getBotId();
            still = Task();
            still.id = 1000000 + static_cast<int>(who);
            still.kind = TaskCover;
            still.place = still.look = selfOf(bot) ? standsAt(selfOf(bot)) : still.place;
            if (tuning().Observer_looksX != 0.0f || tuning().Observer_looksZ != 0.0f)
            {
                still.look.x = tuning().Observer_looksX;
                still.look.z = tuning().Observer_looksZ;
            }
            still.radius = 2.5f;
            still.until = 1e9;
        }
        return still;
    }
    if (seatTask(bot, board))
        return board;
    const int key = keyOf(bot);
    const std::map<int, Squad>::const_iterator squad = squads.find(key);
    if (squad == squads.end())
        return none;
    const SquadPlan& plan = squad->second.plan;
    if (mountTask(bot, board) || workTask(bot, board))
        return board;
    if (supplyTask(bot, plan.objective, plan.hasObjective, plan.mode == SquadCapture, board))
        return board;
    const std::map<unsigned int, Member>::const_iterator member = squad->second.members.find(bot->getBotId());
    if (member == squad->second.members.end())
        return none;
    static Task nest;                       // docs/bot-snipers.md
    const Task& given = sniperTask(bot, plan, member->second.task, nest) ? nest : member->second.task;
    // docs/bot-soldiers.md: with nothing better to do, what he carries for such times.
    return ropeTask(bot, plan, given, board) || gearTask(bot, plan, given, board) ? board : given;
}

void report(BotMain* bot, int task, ReportState state, const char* why)
{
    if (nestReport(bot, task, state, why))
        return;
    const int key = keyOf(bot);
    const std::map<int, Squad>::iterator squad = squads.find(key);
    if (squad == squads.end())
        return;
    const std::map<unsigned int, Member>::iterator member = squad->second.members.find(bot->getBotId());
    if (member == squad->second.members.end() || member->second.task.id != task || member->second.arrived)
        return;
    static const char* const states[] = {"underway", "done", "failed", "refused"};
    if (state != ReportUnderway)
    {
        member->second.arrived = true;      // the others do not wait for one who cannot
        member->second.arrivedAt = now();
        member->second.failures = state == ReportDone ? 0 : member->second.failures + 1;
        squad->second.next = 0.0;           // what comes next, at once
    }
    if (member->second.task.kind == TaskTravel && state == ReportDone)
        return;                             // one of many points on the way
    say(LogSquad, "squad %d: bot %u reports task %d (%s) %s: %s", key, bot->getBotId(), task,
        taskName(member->second.task.kind), states[state], why);
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
