// [CHOSEN, not recovered] docs/bot-brain.md

#include "SquadBrain.h"

#include <algorithm>
#include <map>
#include <set>

#include "BrainLog.h"
#include "BrainSettings.h"
#include "SoldierBrain.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/SquadCoordinator.h"
#include "../AIBot/SquadMember.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/Information.h"
#include "../AIStrategic/SAI.h"
#include "../AIStrategicEntity/AIStrategicArea.h"
#include "../AIStrategicEntity/AIStrategicObjectManager.h"
#include "../Main/AIMain.h"
#include "../Main/CommonSingletonServer.h"
#include "../../../AIInterface/BFKnowledge/BFGame.h"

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
    double seen = -1000.0;                  // when he last was on foot and alive
    float along = 0.0f;                     // metres along the route
};

struct Squad
{
    SquadPlan plan;
    std::map<unsigned int, Member> members; // by bot
    double next = 0.0, routeTime = -1000.0, boundSince = 0.0, contactTime = -1000.0, holdSince = 0.0;
    Vec3 routeTo = {0.0f, 0.0f, 0.0f};
    bool routed = false;                    // its route has been found; else it is the straight line there
    AIStrategicArea* taking = 0;            // the area whose flag the squad is at
    Vec3 takenAt = {0.0f, 0.0f, 0.0f};
    float takenRadius = 10.0f;
    double secureUntil = -1000.0;
    Vec3 order = {0.0f, 0.0f, 0.0f}, settled = {0.0f, 0.0f, 0.0f};      // the objective as given, and on the mesh
    int active = 0, bounds = 0;
    bool turns = false;                     // the halves take turns
    double pressedUntil = -1000.0;
};

// Who is with the squad: the largest group. A man who came back to life far behind goes on his own until he is
// with the others again.
struct Group
{
    double next = 0.0;
    unsigned int lead = kNobody;
};

// The flag a squad goes for without an order.
struct Choice
{
    AIStrategicArea* last = 0;              // of the last order, and when it still stood
    double lastAt = -1000.0;
    AIStrategicArea* area = 0;
    bool ours = false;                      // when it was chosen
    double since = 0.0, asked = -1000.0;
    std::map<AIStrategicArea*, double> blocked;     // no way there: until when
};

const double kNextOrder = 8.0;              // seconds: the strategy mostly has the next order by then

// Where a side waits for those who come out of their base: on the way there from its nearest flag.
struct Siege
{
    Vec3 at = {0.0f, 0.0f, 0.0f};
    AIStrategicArea* from = 0;              // that flag
    bool known = false;
    double next = -1000.0;
};

std::map<int, Squad> squads;
std::map<int, Choice> choices;              // by squadKey: those of the squad who are far off go there too
std::map<AIStrategicArea*, Siege> sieges;   // by their base
std::map<int, Group> groups;
std::set<unsigned int> apart;               // bots
int lastTask = 0;
double lastTime = 0.0;

int keyOf(BotMain* bot)
{
    return advanced(LayerSquad) && !apart.count(bot->getBotId()) ? squadKey(bot)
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
        if (!info || !isFree(other, info) || other->isDeactivated())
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

// As the side knows it now; AIStrategicObject::getSide answers with who had it at first.
bool isOurs(const AIStrategicArea* area, int side)
{
    return (side == 1 || side == 2) && area->m_status[side - 1] == StatusMap::Owned;
}

// The flag of an area; false if it has none, or one that never changes hands.
bool flagOf(const AIStrategicArea* area, Vec3& centre, float& radius)
{
    bool active = false;
    return area->m_controlPointId != 0xFFFFFFFFu
           && static_cast<IAIGame*>(CommonSingletonServer::m_iaiGame)
                  ->getControlPointInfo(area->m_controlPointId, centre, radius, active)
           && active && radius > 2.0f;
}

bool isCommanded(int side)                  // by a player
{
    ISAI* const strategy = (side == 1 || side == 2) && IAIMain::m_instance ? IAIMain::m_instance->getSAI(side) : 0;
    return strategy && strategy->isPlayerCommander();
}

// The nearest flag that is not ours, further away for those others go for already; ours when there is no other. He stays
// with it until it changes hands.
AIStrategicArea* ownChoice(BotMain* bot, const Vec3& at)
{
    const int side = bot->getSide(), key = squadKey(bot);
    const double time = now();
    Choice& mine = choices[key];
    const bool fresh = time - mine.asked < 10.0;
    mine.asked = time;
    if (mine.area && fresh && mine.ours == isOurs(mine.area, side) && time - mine.since < (mine.ours ? 60.0 : 180.0))
        return mine.area;
    const std::vector<AIStrategicObject*>& objects = AIStrategicObjectManager::getInstance()->getStrategicObjects();
    AIStrategicArea* best = 0;
    float least = 1e9f;
    for (std::size_t i = 0; i < objects.size(); ++i)
    {
        AIStrategicArea* const area = dynamic_cast<AIStrategicArea*>(objects[i]);
        Vec3 pole = {0.0f, 0.0f, 0.0f};
        float radius = 0.0f;
        if (!area || !flagOf(area, pole, radius))
            continue;
        const std::map<AIStrategicArea*, double>::const_iterator blocked = mine.blocked.find(area);
        float cost = flat(pole, at) + (isOurs(area, side) ? 10000.0f : 0.0f)
                     + (blocked != mine.blocked.end() && time < blocked->second ? 1000.0f : 0.0f);
        for (std::map<int, Choice>::const_iterator it = choices.begin(); it != choices.end(); ++it)
            if (it->first != key && it->first < 100000 && it->first / 1000 == side && it->second.area == area
                && time - it->second.asked < 10.0)
                cost += 60.0f;
        if (cost < least)
        {
            least = cost;
            best = area;
        }
    }
    if (best && best != mine.area)
        say(LogSquad, "squad %d: no order, %s by itself: %s, %.0f m away", key,
            isOurs(best, side) ? "holds our flag" : "goes for a flag", best->m_name.c_str(),
            flat(best->getOrderPos(-1, side), at));
    mine.area = best;
    mine.ours = best && isOurs(best, side);
    mine.since = time;
    return best;
}

// Every flag is ours and the order is to go for their base, which nobody can take: most squads wait for them on the way
// out, out of the spawn points' reach; the others hold. Marching in there is what the original does.
bool siegeOf(BotMain* bot, Information* own, AIStrategicArea* theirs, Vec3& at)
{
    const float keep = tuning().Squad_siege;
    const int side = bot->getSide(), key = squadKey(bot);
    if (!(keep > 0.0f) || isOurs(theirs, side) || (key < 100000 && key % 3 == 2))
        return false;
    const Vec3 base = theirs->getOrderPos(own->getMobile()->getVehicleNumber(), side);
    const std::vector<AIStrategicObject*>& objects = AIStrategicObjectManager::getInstance()->getStrategicObjects();
    AIStrategicArea* nearest = 0;
    Vec3 pole = base;
    float least = 1e9f;
    for (std::size_t i = 0; i < objects.size(); ++i)
    {
        AIStrategicArea* const area = dynamic_cast<AIStrategicArea*>(objects[i]);
        Vec3 centre = {0.0f, 0.0f, 0.0f};
        float radius = 0.0f;
        if (!area || !flagOf(area, centre, radius))
            continue;
        if (!isOurs(area, side))
            return false;                       // there is one to take
        if (flat(centre, base) < least)
        {
            least = flat(centre, base);
            nearest = area;
            pole = centre;
        }
    }
    if (!nearest)
        return false;
    const double time = now();
    Siege& siege = sieges[theirs];
    if (siege.from != nearest)
        siege = Siege();
    siege.from = nearest;
    if (!siege.known && time >= siege.next)
    {
        FootNavigator feet(own);
        Vec3 start = pole, end = base;
        std::vector<Vec3> way;
        bool failed = !feet.settle(standsAt(own), start) || !feet.settle(standsAt(own), end);
        if (!failed && feet.route(300000 + side, start, end, way, failed))
        {
            const float length = routeLength(way);
            siege.at = routeAt(way, std::max(length - keep, length * 0.5f));
            siege.known = true;
            say(LogSquad, "side %d: every flag is ours, waits for them at %.0f/%.0f, %.0f m from %s", side, siege.at.x,
                siege.at.z, flat(siege.at, base), theirs->m_name.c_str());
        }
        else if (failed)
            siege.next = time + 60.0;
    }
    at = siege.at;
    return siege.known;
}

bool objectiveOf(BotMain* bot, Information* own, SquadPlan& plan, AIStrategicArea*& area)
{
    SquadCoordinator* const squad = squadOf(bot);
    const bool sent = squad && squad->squadHasMission();
    const double time = now();
    Choice& mine = choices[squadKey(bot)];
    if (mine.lastAt < 0.0)
        mine.lastAt = time;                 // the round has begun: an order may be on its way
    float radius = 0.0f;
    area = sent ? squad->getSquadStrategicAreaAssignment() : 0;
    const bool base = area && area->m_controlPointId != 0xFFFFFFFFu && !flagOf(area, plan.pole, radius);
    if (base && !isCommanded(bot->getSide()) && siegeOf(bot, own, area, plan.objective))
    {
        area = 0;
        plan.flag = false;
        plan.owned = true;                  // to be there, not to take it
        plan.radius = 10.0f;
        return true;
    }
    if (!sent || (base && !isCommanded(bot->getSide())))
        area = time - mine.lastAt < kNextOrder ? mine.last : ownChoice(bot, standsAt(own));
    else
    {
        mine.last = area;
        mine.lastAt = time;
    }
    plan.flag = false;
    plan.radius = 10.0f;
    if (area)
    {
        plan.objective = area->getOrderPos(own->getMobile()->getVehicleNumber(), bot->getSide());
        plan.owned = isOurs(area, bot->getSide());
        plan.flag = flagOf(area, plan.pole, radius);
        if (plan.flag)
        {
            plan.radius = radius;
            if (flat(plan.pole, plan.objective) > radius * 0.5f || std::fabs(plan.pole.y - plan.objective.y) > radius * 0.5f)
                plan.objective = plan.pole;         // the order's place would not take the flag
        }
        return true;
    }
    if (!sent)
        return false;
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
    SquadCoordinator* const all = advanced(LayerSquad) && !apart.count(bot->getBotId()) ? squadOf(bot) : 0;
    Member& me = squad.members[bot->getBotId()];
    me.bot = bot;
    me.at = standsAt(own);
    me.seen = time;
    for (int i = 0; all && i < all->getNumberOfSquadMembers(); ++i)
    {
        SquadMember* const member = all->getSquadMember(i);
        BotMain* const other = member && member->isBot() ? static_cast<BotMain*>(member->getBot()) : 0;
        Information* const info = other && other != bot ? selfOf(other) : 0;
        if (!info || apart.count(other->getBotId()) || !isFree(other, info) || other->isDeactivated())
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

void runBounds(Squad& squad, int key, double time, float coordination)
{
    const Tuning& t = tuning();
    SquadPlan& plan = squad.plan;
    const int count = static_cast<int>(squad.members.size());
    const bool turns = plan.pressed && count > 2;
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
        for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it)
        {
            Member& member = it->second;
            const bool bound = member.task.kind == TaskBound;
            if (bound && !member.arrived && time < member.task.until)
                continue;
            const float patience = personalityOf(member.bot->getBotId()).patience;
            double wait = t.Squad_pause * (1.0f + 2.0f * patience) * (count < 3 ? 1.4f : 1.0f);
            if (enemyInSight(member.bot) >= 0.0f)
                wait += 1.5;                // he shoots first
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
        if (it->second.moves && it->second.task.kind == TaskBound)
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

// Nothing around: a point ahead on the way, beside the others, and the next one before he gets there.
void travel(Squad& squad, double time)
{
    const Tuning& t = tuning();
    SquadPlan& plan = squad.plan;
    int rank = 0;
    for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it, ++rank)
    {
        Member& member = it->second;
        const bool going = member.task.kind == TaskTravel && !member.arrived;
        const bool last = flat(member.task.place, plan.objective) < 1.0f;
        if (going && (last || flat(member.at, member.task.place) > 13.0f))
            continue;
        const float to = member.along + t.Squad_travelMetres;
        Vec3 place = plan.objective;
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
                Vec3 end = place;
                feet.straight(place, beside, end);
                place = end;
            }
            if (!feet.settle(member.at, place))
                place = plan.objective;
        }
        give(member, TaskTravel, place, 2.0f, plan.objective, time, 1e6);
        member.moves = true;
    }
}

// Everyone gets a place around the objective and a side to watch.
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
    const Vec3 ahead = plan.threats.empty() ? plan.forward : plan.threats[0].place;
    const float angle = plan.threats.empty() ? std::atan2(ahead.z, ahead.x)
                                             : std::atan2(ahead.z - plan.objective.z, ahead.x - plan.objective.x);
    int rank = 0;
    for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it, ++rank)
    {
        Member& member = it->second;
        if (member.task.kind == kind && !again && time < member.task.until)
            continue;
        const float mine = sectorAngle(rank, count, angle, plan.threats.empty());
        give(member, kind, towardsAngle(plan.objective, mine, within * 0.5f), within, towardsAngle(plan.objective, mine, 80.0f),
             time, 600.0);
        member.moves = false;
    }
}

void updateRoute(Squad& squad, int key, const Member& lead, Information* own, double time)
{
    SquadPlan& plan = squad.plan;
    const bool moved = flat(squad.routeTo, plan.objective) > 4.0f;
    const bool off = (squad.routed || !MeshNavigator::serves()) && !plan.route.empty()
                     && flat(routeAt(plan.route, routeProgress(plan.route, lead.at)), lead.at) > 30.0f;
    if (!plan.route.empty() && !moved && !(off && time - squad.routeTime > 5.0) && time - squad.routeTime < 60.0)
        return;
    if (plan.route.empty() || moved)
    {
        // The straight line until the search is done.
        plan.route.clear();
        plan.route.push_back(lead.at);
        plan.route.push_back(plan.objective);
        squad.routeTime = -1000.0;
        squad.routed = false;
    }
    squad.routeTo = plan.objective;
    std::vector<Vec3> way;
    bool failed = false;
    FootNavigator feet(own);
    if (feet.route(key, lead.at, plan.objective, way, failed))
    {
        plan.route.swap(way);
        squad.routeTime = time;
        squad.routed = true;
        say(LogSquad, "squad %d: route of %.0f m in %d legs", key, routeLength(plan.route),
            static_cast<int>(plan.route.size()) - 1);
    }
    else if (failed)
    {
        squad.routeTime = time - 45.0;      // asked again in a while
        const std::map<int, Choice>::iterator mine = choices.find(squadKey(lead.bot));
        if (mine != choices.end() && time - mine->second.asked < 1.0 && !apart.count(lead.bot->getBotId()))
        {
            mine->second.blocked[mine->second.area] = time + 90.0;
            mine->second.since = -1000.0;           // another one, if there is
        }
        if (sayDue(0x51000000u + key, 20.0))
            say(LogSquad, "squad %d: no route to %.0f/%.0f, straight on", key, plan.objective.x, plan.objective.z);
    }
}

} // namespace

const char* squadModeName(int mode)
{
    static const char* const names[kSquadModes] = {"free", "travel", "bounds", "capture", "hold"};
    return mode >= 0 && mode < kSquadModes ? names[mode] : "?";
}

void forgetSquads()
{
    squads.clear();
    choices.clear();
    sieges.clear();
    groups.clear();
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
    AIStrategicArea* area = 0;
    plan.hasObjective = objectiveOf(lead.bot, leadInfo ? leadInfo : own, plan, area);
    // A flag just taken is secured first; the next order waits.
    if (squad.taking && isOurs(squad.taking, bot->getSide()))
    {
        squad.taking = 0;
        squad.secureUntil = time + t.Squad_secure;
        say(LogSquad, "squad %d: the flag is ours, secures it for %.0f s", key, t.Squad_secure);
    }
    const bool secures = time < squad.secureUntil;
    if (secures)
    {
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
        plan.length = routeLength(plan.route);
        for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it)
        {
            it->second.along = routeProgress(plan.route, it->second.at);
            front = std::max(front, it->second.along);
            closest = std::min(closest, flat(it->second.at, plan.objective));
            toTake = std::min(toTake, toFlag(plan, it->second.at));
        }
        const Vec3 last = plan.route.size() > 1 ? plan.route[plan.route.size() - 2] : lead.at;
        const float metres = flat(last, plan.objective);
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
    if (ledByPlayer(bot))
        why = "led by a player";
    else if (plan.hasObjective)
    {
        const bool contact = !plan.threats.empty();
        const bool wasNear = plan.mode == SquadBounds;
        if (plan.owned && closest < t.Squad_holdRadius * (plan.mode == SquadHold ? 2.0f : 1.0f))
        {
            mode = SquadHold;
            why = secures ? "secures the flag" : "our place";
        }
        else if (!plan.owned && toTake < plan.radius * (plan.mode == SquadCapture ? 1.3f : 0.9f))
        {
            mode = SquadCapture;
            why = "in the flag's radius";
        }
        else if (contact || (wasNear && time - squad.contactTime < 3.0))
        {
            mode = SquadBounds;
            why = "contact";
        }
        else if (!plan.owned && left < t.Squad_cautionRange * coordination + (wasNear ? 15.0f : 0.0f))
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
    if (mode == SquadCapture && area)
    {
        squad.taking = area;
        squad.takenAt = plan.objective;
        squad.takenRadius = plan.radius;
    }
    else if (mode != SquadCapture && mode != SquadBounds)
        squad.taking = 0;                   // someone else's work, or too far by now
    if (mode != plan.mode)
        enter(squad, key, mode, time, why);

    if (mode == SquadBounds)
        runBounds(squad, key, time, coordination);
    else if (mode == SquadCapture)
        spread(squad, key, time, TaskCapture, std::max(plan.radius * 0.8f, 3.0f));
    else if (mode == SquadHold)
        spread(squad, key, time, TaskHold, t.Squad_holdRadius);
    else if (mode == SquadTravel)
        travel(squad, time);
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
    SquadCoordinator* const squad = squadOf(bot);
    AIStrategicArea* const area = squad && squad->squadHasMission() ? squad->getSquadStrategicAreaAssignment() : 0;
    if (!area || !own || !own->getMobile())
        return false;
    place = area->getOrderPos(own->getMobile()->getVehicleNumber(), bot->getSide());
    Vec3 pole = place;
    float radius = 0.0f;
    if (flagOf(area, pole, radius) && flat(pole, place) > radius)
        place = pole;
    return true;
}

const char* orderOf(BotMain* bot)
{
    SquadCoordinator* const squad = squadOf(bot);
    if (!squad || !squad->squadHasMission())
        return "none";
    const AIStrategicArea* const area = squad->getSquadStrategicAreaAssignment();
    if (!area)
        return "a place";
    Vec3 centre = {0.0f, 0.0f, 0.0f};
    float radius = 0.0f;
    const bool ours = isOurs(area, bot->getSide());
    return flagOf(area, centre, radius) ? (ours ? "our flag" : "a flag to take") : ours ? "our base" : "their base";
}

const Task& taskOf(BotMain* bot)
{
    static const Task none;
    const int key = keyOf(bot);
    const std::map<int, Squad>::const_iterator squad = squads.find(key);
    if (squad == squads.end())
        return none;
    const std::map<unsigned int, Member>::const_iterator member = squad->second.members.find(bot->getBotId());
    return member == squad->second.members.end() ? none : member->second.task;
}

void report(BotMain* bot, int task, ReportState state, const char* why)
{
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
