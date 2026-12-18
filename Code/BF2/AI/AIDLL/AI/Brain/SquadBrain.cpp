// [CHOSEN, not recovered] docs/bot-brain.md

#include "SquadBrain.h"

#include <algorithm>
#include <map>
#include <set>

#include "BrainLog.h"
#include "BrainSettings.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/SquadCoordinator.h"
#include "../AIBot/SquadMember.h"
#include "../AIBot/WaypointList.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/Information.h"
#include "../AIStrategicEntity/AIStrategicArea.h"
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
    double seen = -1000.0;                  // when he last was on foot and alive
    float along = 0.0f;                     // metres along the route
};

struct Squad
{
    SquadPlan plan;
    std::map<unsigned int, Member> members; // by bot
    double next = 0.0, routeTime = -1000.0, boundSince = 0.0, contactTime = -1000.0, holdSince = 0.0;
    Vec3 routeTo = {0.0f, 0.0f, 0.0f};
    AIStrategicArea* taking = 0;            // the area whose flag the squad is at
    Vec3 takenAt = {0.0f, 0.0f, 0.0f};
    float takenRadius = 10.0f;
    double secureUntil = -1000.0;
    Vec3 order = {0.0f, 0.0f, 0.0f}, settled = {0.0f, 0.0f, 0.0f};      // the objective as given, and on the mesh
    int active = 0, bounds = 0;
    bool paused = false;                    // a soldier alone looks around between two bounds
};

// Who is with the squad: the largest group. A man who came back to life far behind goes on his own until he is
// with the others again.
struct Group
{
    double next = 0.0;
    unsigned int lead = kNobody;
};

std::map<int, Squad> squads;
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
        places.push_back(info->getPosition());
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

bool objectiveOf(BotMain* bot, Information* own, SquadPlan& plan, AIStrategicArea*& area)
{
    SquadCoordinator* const squad = squadOf(bot);
    area = squad && squad->squadHasMission() ? squad->getSquadStrategicAreaAssignment() : 0;
    if (area)
    {
        plan.objective = area->getOrderPos(own->getMobile()->getVehicleNumber(), bot->getSide());
        plan.owned = isOurs(area, bot->getSide());
        plan.radius = 10.0f;
        if (area->m_controlPointId != 0xFFFFFFFFu)
        {
            Vec3 centre = plan.objective;
            float radius = 0.0f;
            bool active = false;
            IAIGame* const game = static_cast<IAIGame*>(CommonSingletonServer::m_iaiGame);
            if (game->getControlPointInfo(area->m_controlPointId, centre, radius, active) && active && radius > 2.0f)
            {
                plan.radius = radius;
                if (flat(centre, plan.objective) > radius)
                    plan.objective = centre;        // the order's place would not take the flag
            }
        }
        return true;
    }
    plan.owned = false;
    plan.radius = 6.0f;
    return bot->getWaypoints() && bot->getWaypoints()->getGoalPoint(plan.objective)
           && flat(plan.objective, own->getPosition()) > 15.0f;
}

void collect(BotMain* bot, Information* own, Squad& squad, double time)
{
    SquadCoordinator* const all = advanced(LayerSquad) && !apart.count(bot->getBotId()) ? squadOf(bot) : 0;
    Member& me = squad.members[bot->getBotId()];
    me.bot = bot;
    me.at = own->getPosition();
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
        entry.at = info->getPosition();
        entry.seen = time;
    }
    for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end();)
        if (time - it->second.seen > 0.1)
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
    squad.paused = false;
    squad.active = 1;                       // the first turn brings element 0 forward
    for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it)
        it->second.task = Task();
}

// The other element's turn, with a new stretch for each of its men.
void nextBound(Squad& squad, int key, double time, const BoundRules& rules, const char* why)
{
    SquadPlan& plan = squad.plan;
    const int count = static_cast<int>(squad.members.size());
    squad.active = count < 2 ? 0 : 1 - squad.active;
    squad.boundSince = time;
    squad.paused = false;
    ++squad.bounds;
    float front = 0.0f;
    int rank = 0;
    for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it)
        if (elementOf(rank++, count) != squad.active)
            front = std::max(front, it->second.along);
    rank = 0;
    int movers = 0;
    const float stretch = tuning().Squad_boundMetres;
    for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it)
    {
        Member& member = it->second;
        member.moves = elementOf(rank++, count) == squad.active;
        const Vec3 look = plan.threats.empty() ? plan.objective : plan.threats[0].place;
        if (!member.moves)
        {
            give(member, TaskCover, member.at, 2.0f, look, time, rules.longest + 6.0);
            continue;
        }
        ++movers;
        // Past the others, but not further than one runs in one go.
        float wanted = std::max(front - member.along, 0.0f) + stretch * 0.7f;
        wanted = std::max(stretch * 0.7f, std::min(wanted, stretch * 1.4f));
        const float to = std::min(member.along + wanted, plan.length);
        give(member, TaskBound, routeAt(plan.route, to), std::max(to - member.along, 4.0f), look, time, rules.longest);
    }
    say(LogSquad, "squad %d: bound %d, element %d, %d men move, %d cover, %.0f m left: %s", key, squad.bounds,
        squad.active, movers, count - movers, plan.length - front, why);
}

void runBounds(Squad& squad, int key, double time, float coordination)
{
    const Tuning& t = tuning();
    BoundRules rules;
    rules.shortest = t.Squad_boundShortest;
    rules.longest = t.Squad_boundLongest;
    rules.arrivedShare = 0.3f + 0.4f * coordination;        // the others wait for fewer of them when badly led
    const int count = static_cast<int>(squad.members.size());
    int movers = 0, arrived = 0;
    for (std::map<unsigned int, Member>::const_iterator it = squad.members.begin(); it != squad.members.end(); ++it)
        if (it->second.moves && it->second.task.kind == TaskBound)
        {
            ++movers;
            arrived += it->second.arrived ? 1 : 0;
        }
    const double elapsed = time - squad.boundSince;
    if (!boundOver(movers, arrived, elapsed, rules))
        return;
    if (count < 2 && movers > 0)
    {
        // Alone: he looks around before he goes on.
        Member& member = squad.members.begin()->second;
        const Personality& person = personalityOf(member.bot->getBotId());
        give(member, TaskCover, member.at, 2.0f, squad.plan.threats.empty() ? squad.plan.objective : squad.plan.threats[0].place,
             time, t.Squad_lone * (0.5 + person.patience));
        member.moves = false;
        squad.paused = true;
        return;
    }
    if (squad.paused && time < squad.members.begin()->second.task.until)
        return;
    nextBound(squad, key, time, rules,
              movers == 0 ? "start" : arrived >= movers ? "all there" : elapsed > rules.longest ? "they took too long"
                                                                                               : "enough are there");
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
    const bool off = !plan.route.empty()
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
    }
    squad.routeTo = plan.objective;
    std::vector<Vec3> way;
    bool failed = false;
    FootNavigator feet(own);
    if (feet.route(key, lead.at, plan.objective, way, failed))
    {
        plan.route.swap(way);
        squad.routeTime = time;
        say(LogSquad, "squad %d: route of %.0f m in %d legs", key, routeLength(plan.route),
            static_cast<int>(plan.route.size()) - 1);
    }
    else if (failed)
    {
        squad.routeTime = time - 45.0;      // asked again in a while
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
    float closest = 1e9f, front = 0.0f;
    if (plan.hasObjective)
    {
        updateRoute(squad, key, lead, leadInfo ? leadInfo : own, time);
        plan.length = routeLength(plan.route);
        for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it)
        {
            it->second.along = routeProgress(plan.route, it->second.at);
            front = std::max(front, it->second.along);
            closest = std::min(closest, flat(it->second.at, plan.objective));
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
        else if (!plan.owned && closest < plan.radius * (plan.mode == SquadCapture ? 1.3f : 0.9f))
        {
            mode = SquadCapture;
            why = "in the flag's radius";
        }
        else if (contact || (wasNear && time - squad.contactTime < 8.0))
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
    else
        for (std::map<unsigned int, Member>::iterator it = squad.members.begin(); it != squad.members.end(); ++it)
            if (it->second.task.kind != (mode == SquadTravel ? TaskTravel : TaskNone) || it->second.task.id == 0)
                give(it->second, mode == SquadTravel ? TaskTravel : TaskNone, plan.objective, plan.radius, plan.objective,
                     time, 1e6);
    return plan;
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
        member->second.arrived = true;      // the others do not wait for one who cannot
    say(LogSquad, "squad %d: bot %u reports task %d (%s) %s: %s", key, bot->getBotId(), task,
        taskName(member->second.task.kind), states[state], why);
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
