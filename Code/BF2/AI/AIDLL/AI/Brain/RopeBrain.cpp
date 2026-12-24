// [CHOSEN, not recovered] docs/bot-soldiers.md

#include "RopeBrain.h"

#include <algorithm>
#include <map>
#include <string>

#include "BrainLog.h"
#include "BrainSettings.h"
#include "GearBrain.h"
#include "GearRules.h"
#include "MeshNavigator.h"
#include "RopeRules.h"
#include "SoldierBrain.h"
#include "SquadBrain.h"
#include "ToolUse.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/BotNavigation.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../Main/InformationManager.h"
#include "../Navmesh/NavmeshSystem.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/BFGameEffector.h"
#include "../../../../Game/Objects/Game/HangingRopes.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

const int kRope = 5000000;                  // their tasks, neither the squad's nor WorkBrain's nor GearBrain's
const float kHand = 1.55f;                  // metres above the ground from where it leaves his hand
const float kReach = 1.7f;                  // metres to a rung, level, for his hand
const float kLine = 50.0f;                  // metres a line spans at most

enum Step { StepGoes, StepThrows, StepFlies, StepComes, StepClimbs, StepKeeps, StepAims, StepGrabs, StepSlides };

struct Job
{
    Step step = StepGoes;
    int task = 0, weapon = -1;
    Vec3 place = {0.0f, 0.0f, 0.0f};        // where he has to stand for the next step
    Vec3 roof = {0.0f, 0.0f, 0.0f}, land = {0.0f, 0.0f, 0.0f};      // where he wants to be up there; where the hook comes down
    Vec3 look = {0.0f, 0.0f, 0.0f};         // what there is to see from up there
    Vec3 along = {1.0f, 0.0f, 0.0f};        // which way he throws or shoots
    Vec3 low = {0.0f, 0.0f, 0.0f}, high = {0.0f, 0.0f, 0.0f};
    Vec3 objective = {0.0f, 0.0f, 0.0f};    // what his squad was after when he began
    double since = 0.0, stepAt = 0.0, steadySince = -1.0, heldSince = -1.0, letGo = -1.0, height = 0.0, heightAt = 0.0;
    KeyPress use, fire;
    int rounds = -1;
    Vec3 hook = {0.0f, 0.0f, 0.0f};         // of the rope he has thrown
    bool holds = false;
    bool line = false;                      // it is a line he is about, no hook
    float hookTop = 0.0f, hookFar = 0.0f;   // how high above him it has been, and how far off
};

struct Mind
{
    unsigned int soldier = kNobody;
    bool has = false;
    Job job;
    double next = 0.0, askedAt = -1.0, lineNext = 0.0;
    bool answer = false;
    std::size_t turn = 0;                   // which roof he thinks about next
    Task task;
};

std::map<unsigned int, Mind> minds;         // by bot
std::map<std::string, std::vector<std::vector<world::RopePoint> > > throws;     // by weapon: how the hook flies at each angle
std::map<std::string, float> lengths;
int lastTask = 0;

const float kFlattest = 48.0f, kFiner = 1.5f;       // degrees
const int kAngles = 24;

IAIGameEffector* effector() { return static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector); }

const char* stepName(int step)
{
    static const char* const names[] = {"goes to where he throws from", "throws", "waits for the hook", "comes to the rope", "climbs",
                                        "keeps the roof", "aims a line", "takes hold of the line", "slides"};
    return names[step];
}

void enter(Job& job, Step step, double time)
{
    job.step = step;
    job.stepAt = time;
    job.task = -(kRope + ++lastTask);
    job.use = job.fire = KeyPress();
    job.steadySince = job.heldSince = job.letGo = -1.0;
}

void drop(Bot* bot, Mind& mind, const char* why, double time, double pause)
{
    say(LogBot, "bot %u: rope: over after %.0f s while he %s: %s", bot->getBotId(), time - mind.job.since, stepName(mind.job.step), why);
    mind.has = false;
    mind.next = time + pause;
}

const std::vector<std::vector<world::RopePoint> >* flightsOf(const WeaponInfo* weapon, float& length)
{
    const std::string& name = weapon->getName();
    std::map<std::string, std::vector<std::vector<world::RopePoint> > >::iterator known = throws.find(name);
    if (known == throws.end())
    {
        known = throws.insert(std::make_pair(name, std::vector<std::vector<world::RopePoint> >())).first;
        world::RopeThrow how;
        if (effector()->ropeThrowOf(name, how))
        {
            known->second.resize(kAngles);
            for (int i = 0; i < kAngles; ++i)
                world::ropeFlight(how, kFlattest + kFiner * i, 2.0f, known->second[i]);
            lengths[name] = how.length;
        }
        say(LogBot, "%s throws %s", name.c_str(), known->second.empty() ? "no rope" : "a rope");
    }
    length = lengths[name];
    return known->second.empty() ? 0 : &known->second;
}

// The key that takes hold of a rope gets him into a vehicle first, when one stands there.
bool vehicleNear(const Vec3& at, float metres)
{
    const std::vector<NavmeshVehicle>& all = NavmeshSystem::instance().vehicles();
    for (std::size_t i = 0; i < all.size(); ++i)
        if (flat(all[i].at, at) < metres + 0.5f * std::max(all[i].high.z - all[i].low.z, 0.0f) && std::fabs(all[i].at.y - at.y) < 5.0f)
            return true;
    return false;
}

// The gun he has besides, to have his hands off what he has just thrown or shot: -1 without one.
int gunBeside(Information* own, int tool)
{
    int best = -1, most = 0;
    for (int i = 0; i < countOfWeapons(own); ++i)
    {
        WeaponInfo* const one = i == tool ? 0 : weaponOf(own, i);
        if (one && one->getWeaponType() == 0 && !one->getIsThrown() && isKey(one->getWeaponActivate()) && one->getStrength(0) > most)
        {
            most = one->getStrength(0);
            best = i;
        }
    }
    return best;
}

// Whether there is a better reason to be up there than the climb is long: he sees the place his squad is after.
bool overlooks(Information* own, const Vec3& at, const SquadPlan& plan)
{
    const float metres = flat(at, plan.objective);
    return metres > 6.0f && metres < 110.0f && clearLine(above(at, kEyes), above(plan.objective, 1.2f), own->getAIObject());
}

bool sameZone(const NavmeshStore& store, const Vec3& a, const Vec3& b)
{
    NavmeshSpot one, other;
    return store.find(a, 1.5f, 1.5f, 2.0f, -1, one) && store.find(b, 1.5f, 1.5f, 2.0f, -1, other)
           && store.zoneOf(one.polygon) == store.zoneOf(other.polygon);
}

// From where, and how, he throws his hook onto the roof behind this edge. `along`: from the roof out.
bool throwFrom(Information* own, const WeaponInfo* weapon, const Vec3& edge, const Vec2& along, const Vec3& ground, float deep, Job& job)
{
    float length = 0.0f;
    const std::vector<std::vector<world::RopePoint> >* const flights = flightsOf(weapon, length);
    if (!flights)
        return false;
    FootNavigator feet(own);
    const NavmeshStore& store = NavmeshSystem::instance().store(BodySoldier);
    const Vec3 at = standsAt(own);
    float best = 0.0f;
    for (float metres = 3.0f; metres < 17.0f; metres += 1.5f)
    {
        Vec3 from = {edge.x + along.x * metres, ground.y, edge.z + along.y * metres};
        from.y = feet.ground(from.x, from.z, ground.y + 1.0f);
        const Vec3 wanted = from;
        if (std::fabs(from.y - ground.y) > 2.5f || !feet.settle(at, from) || flat(from, wanted) > 0.7f || isWet(from, kWades))
            continue;
        RopeWall wall;
        wall.edge = metres;
        wall.height = edge.y - from.y - kHand;
        wall.deep = deep;
        for (int i = 0; i < kAngles; ++i)
        {
            const std::vector<world::RopePoint>& path = (*flights)[i];
            const float score = throwScore(path, wall, length) * (1.0f - 0.004f * flat(at, from));
            if (score <= best)
                continue;
            // Nothing in its way, and it comes down on that roof.
            const Vec3 hand = above(from, kHand);
            const float down = comesDownAt(path, wall.height);
            const Vec3 land = {from.x - along.x * down, edge.y, from.z - along.y * down};
            NavmeshSpot spot;
            if (!store.find(land, 0.7f, 1.0f, 1.2f, -1, spot))
                continue;
            bool clear = true;
            Vec3 last = hand;
            for (std::size_t p = 3; clear && p < path.size() && !(path[p].away >= down - 0.3f && path[p].height < wall.height + 1.0f); p += 4)
            {
                const Vec3 on = {hand.x - along.x * path[p].away, hand.y + path[p].height, hand.z - along.y * path[p].away};
                clear = clearLine(last, on, own->getAIObject());
                last = on;
            }
            if (!clear)
                continue;
            best = score;
            const float angle = (kFlattest + kFiner * i) * 0.017453293f;
            job.place = from;
            job.land = land;
            job.along.x = -along.x * std::cos(angle);
            job.along.y = std::sin(angle);
            job.along.z = -along.y * std::cos(angle);
        }
    }
    return best > 0.0f;
}

// A roof nothing leads to, close by, that overlooks what the squad is after. A few of them each time he thinks of it.
bool findRoof(BotMain* bot, Information* own, Mind& mind, const SquadPlan& plan, int weapon, double time)
{
    const NavmeshStore& store = NavmeshSystem::instance().store(BodySoldier);
    const std::vector<NavmeshJoin>& all = store.joins();
    const Vec3 at = standsAt(own);
    WeaponInfo* const hook = weaponOf(own, weapon);
    const float highest = hook->getUse().grapple.highest;
    std::vector<std::pair<float, std::size_t> > near;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        const NavmeshJoin& one = all[i];
        const float up = one.from.y - one.to.y, away = flat(one.to, at);
        if (one.crossing == CrossLeap && up > 3.0f && up < highest && away < 45.0f && std::fabs(one.to.y - at.y) < 6.0f)
            near.push_back(std::make_pair(away + 0.4f * flat(one.from, plan.objective), i));
    }
    if (near.empty())
        return false;
    std::sort(near.begin(), near.end());
    for (int tries = 0; tries < 3; ++tries)
    {
        const NavmeshJoin& one = all[near[mind.turn++ % near.size()].second];
        const float metres = flat(one.from, one.to);
        if (metres < 0.5f || !overlooks(own, one.from, plan) || sameZone(store, one.from, at))
            continue;
        const Vec2 along = {(one.to.x - one.from.x) / metres, (one.to.z - one.from.z) / metres}, back = {-along.x, -along.y};
        const float left = MeshNavigator::room(one.from, along, 6.0f) + 0.4f, deep = left + MeshNavigator::room(one.from, back, 8.0f);
        const Vec3 edge = {one.from.x + along.x * left, one.from.y, one.from.z + along.y * left};
        Vec3 ground = {edge.x + along.x * 2.0f, one.to.y, edge.z + along.y * 2.0f};
        FootNavigator feet(own);
        ground.y = feet.ground(ground.x, ground.z, one.to.y + 2.0f);
        Job job;
        if (edge.y - ground.y < 2.8f || edge.y - ground.y > highest + 1.0f || vehicleNear(ground, 4.0f)
            || !throwFrom(own, hook, edge, along, ground, deep, job))
            continue;
        job.roof.x = edge.x - along.x * std::min(1.2f, deep * 0.4f);
        job.roof.y = edge.y;
        job.roof.z = edge.z - along.y * std::min(1.2f, deep * 0.4f);
        job.look = plan.objective;
        job.objective = plan.objective;
        job.weapon = weapon;
        job.since = time;
        mind.job = job;
        mind.has = true;
        enter(mind.job, StepGoes, time);
        say(LogBot, "bot %u: rope: a roof %.1f m up at %.0f/%.0f, %.0f m from where his squad is sent, throws from %.1f m before its edge at %.0f degrees",
            bot->getBotId(), edge.y - job.place.y, edge.x, edge.z, flat(edge, plan.objective), flat(edge, job.place), std::asin(job.along.y) * 57.29578f);
        return true;
    }
    return false;
}

int ofOursUpThere(BotMain* bot, const Vec3& roof)
{
    int count = 0;
    for (std::map<unsigned int, Mind>::const_iterator it = minds.begin(); it != minds.end(); ++it)
        count += it->first != bot->getBotId() && it->second.has && it->second.job.step >= StepFlies && it->second.job.step <= StepKeeps
                 && flat(it->second.job.roof, roof) < 12.0f ? 1 : 0;
    return count;
}

// One that hangs there already.
bool findRope(BotMain* bot, Information* own, Mind& mind, const SquadPlan& plan, double time)
{
    std::vector<world::HangingRope> all;
    effector()->hangingRopes(all);
    const Vec3 at = standsAt(own);
    const NavmeshStore& store = NavmeshSystem::instance().store(BodySoldier);
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        const world::HangingRope& one = all[i];
        if (one.line || !one.holds || one.riders || one.high.y - one.low.y < 2.0f || flat(one.low, at) > 30.0f || std::fabs(one.low.y - at.y) > 4.0f
            || !overlooks(own, one.high, plan) || sameZone(store, one.high, at) || ofOursUpThere(bot, one.high) >= 2 || vehicleNear(one.low, 4.0f))
            continue;
        Job job;
        job.low = job.place = one.low;
        job.high = job.roof = one.high;
        job.look = job.objective = plan.objective;
        job.since = time;
        mind.job = job;
        mind.has = true;
        enter(mind.job, StepComes, time);
        say(LogBot, "bot %u: rope: up the one that hangs at %.0f/%.0f, %.1f m", bot->getBotId(), one.low.x, one.low.z, one.high.y - one.low.y);
        return true;
    }
    return false;
}

// A line from where he stands down to where he goes.
bool findLine(BotMain* bot, Information* own, Mind& mind, const Vec3& goes, bool shut, double time)
{
    const int weapon = gearOf(own, WRZipline);
    if (weapon < 0 || time < mind.lineNext || vehicleNear(standsAt(own), 4.0f))
        return false;
    mind.lineNext = time + 3.0;
    FootNavigator feet(own);
    const NavmeshStore& store = NavmeshSystem::instance().store(BodySoldier);
    const Vec3 here = standsAt(own);
    const float to = std::atan2(goes.z - here.z, goes.x - here.x);
    float best = 0.25f;
    Job job;
    Vec3 at = here, eyes = here;
    for (int n = 0; n < 9 * 4; ++n)
        for (float metres = 18.0f; metres < kLine - 6.0f; metres += 6.0f)
        {
            // From where he is, or from further on: the ground has to fall away under him at once.
            const int i = n / 4;
            const float angle = to + 0.22f * ((i + 1) / 2) * (i & 1 ? 1.0f : -1.0f), on = 2.5f * (n % 4);
            at.x = here.x + std::cos(angle) * on;
            at.y = here.y;
            at.z = here.z + std::sin(angle) * on;
            if (on > 0.0f)
            {
                const Vec3 wanted = at;
                Vec3 stop = here;
                if (!feet.straight(here, wanted, stop) && flat(stop, wanted) > 0.8f)
                    break;
                at = stop;
                at.y = feet.ground(at.x, at.z, here.y);
            }
            eyes = above(at, kEyes);
            const Vec3 below = {at.x + std::cos(angle) * metres, at.y - 3.5f, at.z + std::sin(angle) * metres};
            NavmeshSpot spot;
            if (!store.find(below, 0.4f, 0.5f, 30.0f, -1, spot))
                continue;
            const Vec3 end = spot.at;
            Vec3 stop = end;
            LineWay way;
            way.metres = metres;
            way.down = at.y - end.y;
            way.onFoot = shut ? -1.0f : feet.straight(at, end, stop) ? metres : metres * 3.0f;
            way.left = flat(end, goes);
            const float score = lineScore(way, kLine);
            Vec3 hit = end;
            // The bolt stops at what it meets first: that has to be the ground there.
            if (score <= best || isWet(end, 0.2f) || !feet.stands(end) || (hitsBefore(eyes, above(end, -0.3f), own->getAIObject(), hit) && flat(hit, end) > 1.5f)
                || !clearLine(above(at, 2.4f), above(end, 0.8f), own->getAIObject()))
                continue;
            // Room for his legs, which hang a metre and a half under it, nearly all the way: what they touch takes him off it.
            bool room = true;
            for (float gone = 1.8f; room && gone < metres - 5.0f; gone += 1.8f)
            {
                const float part = gone / metres;
                const Vec3 rides = {at.x + (end.x - at.x) * part, at.y + 1.9f + (end.y - at.y - 1.6f) * part, at.z + (end.z - at.z) * part};
                room = clearLine(rides, above(rides, -1.75f), own->getAIObject());
            }
            if (!room)
                continue;
            best = score;
            job.land = end;
            job.place = at;
        }
    if (best <= 0.25f)
        return false;
    at = job.place;
    eyes = above(at, kEyes);
    job.roof = goes;
    job.objective = goes;
    job.weapon = weapon;
    job.since = time;
    const float metres = std::max(0.5f, flat(at, job.land)), size = std::sqrt(metres * metres + (job.land.y - eyes.y) * (job.land.y - eyes.y));
    job.along.x = (job.land.x - at.x) / size;
    job.along.y = (job.land.y - eyes.y) / size;
    job.along.z = (job.land.z - at.z) / size;
    mind.job = job;
    mind.job.line = true;
    mind.has = true;
    enter(mind.job, flat(here, at) > 0.8f ? StepGoes : StepAims, time);
    say(LogBot, "bot %u: rope: a line down to %.0f/%.0f, %.0f m, %.0f m lower, from %.1f m further on", bot->getBotId(), job.land.x, job.land.z, metres,
        at.y - job.land.y, flat(here, at));
    return true;
}

// How far off his eyes are from where he wants to throw it, in degrees.
float offAim(Bot* bot, const Vec3& along)
{
    const float* const m = static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation())->m;
    const float same = m[8] * along.x + m[9] * along.y + m[10] * along.z;
    return std::acos(std::max(-1.0f, std::min(1.0f, same))) * 57.29578f;
}

void sayWhyNot(BotMain* bot, Information* own, const Job& job)
{
    WeaponInfo* const held = weaponOf(own, armsOf(own)->getActiveWeapon());
    const float* const m = static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation())->m;
    say(LogBot, "bot %u: rope: nothing leaves his hands: %s, holds %s, %.1f degrees off: looks %.0f up and wants %.0f, %.0f aside; %.2f m/s, %s, let go %s",
        bot->getBotId(), isWorking(bot) ? "at work" : "busy with something else", held ? held->getName().c_str() : "nothing", offAim(bot, job.along),
        std::asin(std::max(-1.0f, std::min(1.0f, m[9]))) * 57.29578f, std::asin(job.along.y) * 57.29578f,
        std::remainder(std::atan2(m[10], m[8]) - std::atan2(job.along.z, job.along.x), 6.2831853f) * 57.29578f, own->getMobile()->getSpeedMagnitude(),
        held && held->isReadyToFire() ? "ready" : "not ready", job.letGo > 0.0 ? "yes" : "no");
}

bool isQuiet(BotMain* bot, const SquadPlan& plan, const Vec3& at, float near)
{
    return pressureOn(bot) < 0.08f && enemyInSight(bot) < 0.0f && (plan.threats.empty() || flat(plan.threats[0].place, at) > near);
}

bool chooses(BotMain* bot, Information* own, Mind& mind, const SquadPlan& plan, const Task& given, double time)
{
    if (time < mind.next || !plan.hasObjective)
        return false;
    mind.next = time + 2.0 + chance(bot->getBotId(), static_cast<unsigned int>(time), 101);
    const Vec3 at = standsAt(own);
    const bool goes = given.kind == TaskTravel || given.kind == TaskBound, stays = given.kind == TaskHold || given.kind == TaskCover;
    if ((!goes && !stays) || !isQuiet(bot, plan, at, 45.0f) || hasGearJob(bot))
        return false;
    const bool shut = NavmeshSystem::instance().isTrap(at);
    if (goes && findLine(bot, own, mind, flat(given.place, at) > 20.0f ? given.place : plan.objective, shut, time))
        return true;
    // Whoever holds a place has the time for it; on the way there, one who shoots from afar.
    const float metres = flat(at, plan.objective);
    if (metres > 95.0f || (goes && (gunReach(own) < 90.0f || metres < 30.0f)))
        return false;
    if (findRope(bot, own, mind, plan, time))
        return true;
    const int weapon = gearOf(own, WRGrapple);
    return weapon >= 0 && findRoof(bot, own, mind, plan, weapon, time);
}

// The rope his hook has brought up there: it holds, and ends somewhere he can get hold of it.
bool ropeBy(BotMain* bot, Job& job)
{
    std::vector<world::HangingRope> all;
    effector()->hangingRopes(all);
    for (std::size_t i = 0; i < all.size(); ++i)
        if (!all[i].line && all[i].owner == bot->getPlayerId())
        {
            job.low = all[i].low;
            job.high = all[i].high;
            job.hook = all[i].hook;
            job.holds = all[i].holds;
            job.hookTop = std::max(job.hookTop, job.hook.y - job.place.y);
            job.hookFar = std::max(job.hookFar, flat(job.hook, job.place));
            if (job.holds && job.high.y - job.low.y > 1.5f && flat(job.high, job.land) < 14.0f)
                return true;
        }
    return false;
}

bool goesOn(BotMain* bot, Information* own, Mind& mind, const SquadPlan& plan, const Task& given, double time)
{
    Job& job = mind.job;
    const Vec3 at = standsAt(own);
    const unsigned int id = bot->getBotId();
    const int hangs = bot->getPlayer()->hangsOn();
    const bool early = job.step <= StepComes || job.step == StepAims;
    if (early && !hangs)
    {
        const bool fight = pressureOn(bot) > 0.2f || (enemyInSight(bot) >= 0.0f && enemyInSight(bot) < 70.0f);
        if (fight || given.kind == TaskBoard || given.kind == TaskDismount || given.kind == TaskRide)
        {
            drop(bot, mind, "something else to do", time, 10.0);
            return false;
        }
    }
    const bool moved = !plan.hasObjective || flat(plan.objective, job.objective) > 25.0f;
    switch (job.step)
    {
    case StepGoes:
        if (moved && !job.line)
        {
            drop(bot, mind, "his squad goes elsewhere", time, 5.0);
            return false;
        }
        if (flat(at, job.place) < (job.line ? 0.5f : 0.7f))
            enter(job, job.line ? StepAims : StepThrows, time);
        else if (time - job.stepAt > 12.0 + metresTo(at, job.place) / 1.8f)
        {
            drop(bot, mind, "does not get there", time, 30.0);
            return false;
        }
        return true;
    case StepThrows:
        if (job.letGo > 0.0 && time - job.letGo > 0.9)
            enter(job, StepFlies, time);
        else if (time - job.stepAt > 9.0)
        {
            sayWhyNot(bot, own, job);
            drop(bot, mind, "cannot throw", time, 45.0);
            return false;
        }
        return true;
    case StepFlies:
        if (ropeBy(bot, job) && time - job.stepAt > 2.5)
        {
            say(LogBot, "bot %u: rope: his hook holds, the rope hangs from %.1f to %.1f m above him at %.0f/%.0f", id, job.high.y - at.y, job.low.y - at.y,
                job.low.x, job.low.z);
            job.roof.y = std::max(job.roof.y, job.high.y - 1.0f);
            job.place = job.low;
            job.place.y = at.y;
            enter(job, StepComes, time);
        }
        else if (time - job.stepAt > 7.0)
        {
            say(LogBot, "bot %u: rope: his hook %s %.1f m from him, %.1f m above him; it has been %.1f m off and %.1f m up, and was to come down %.1f m off, %.1f m up; "
                "%.1f m to climb", id, job.holds ? "holds" : "lies", flat(job.hook, at), job.hook.y - at.y, job.hookFar, job.hookTop, flat(job.land, at),
                job.land.y - at.y, job.high.y - job.low.y);
            drop(bot, mind, "his hook does not hold", time, 60.0);
            return false;
        }
        return true;
    case StepComes:
    {
        if (hangs)
            return true;
        std::vector<world::HangingRope> all;
        effector()->hangingRopes(all);
        bool there = false;
        for (std::size_t i = 0; i < all.size() && !there; ++i)
            if (!all[i].line && flat(all[i].high, job.high) < 3.0f)
            {
                there = true;
                job.low = all[i].low;
            }
        FootNavigator feet(own);
        job.place = job.low;
        job.place.y = at.y;
        if (!there || !feet.settle(at, job.place) || flat(job.place, job.low) > 3.0f || time - job.stepAt > 14.0 + metresTo(at, job.low) / 1.8f)
        {
            drop(bot, mind, there ? "does not get hold of it" : "it is gone", time, 40.0);
            return false;
        }
        return true;
    }
    case StepClimbs:
        if (hangs)
            return true;
        if (at.y < job.high.y - 2.5f)
        {
            say(LogBot, "bot %u: rope: comes off it %.1f m under its top", id, job.high.y - at.y);
            drop(bot, mind, "he is down again", time, 40.0);
            return false;
        }
        say(LogBot, "bot %u: rope: he is up there after %.0f s, %.0f m from where his squad is sent", id, time - job.since, flat(at, plan.objective));
        job.place = at;
        enter(job, StepKeeps, time);
        return true;
    case StepKeeps:
        if (at.y < job.high.y - 2.5f)
        {
            drop(bot, mind, "he has come down", time, 30.0);
            return false;
        }
        if (moved || time - job.stepAt > 150.0 || (time - job.stepAt > 20.0 && !overlooks(own, at, plan)))
        {
            const char* const why = moved ? "his squad goes elsewhere" : "he has been up there long enough";
            const Vec3 goes = flat(given.place, at) > 15.0f ? given.place : plan.objective;
            mind.lineNext = 0.0;
            if (isQuiet(bot, plan, at, 30.0f) && findLine(bot, own, mind, goes, true, time))
                return true;
            drop(bot, mind, why, time, 60.0);
            return false;
        }
        return true;
    case StepAims:
        if (job.rounds >= 0 && job.letGo > 0.0 && time - job.letGo > 0.5)
        {
            std::vector<world::HangingRope> all;
            effector()->hangingRopes(all);
            for (std::size_t i = 0; i < all.size(); ++i)
                if (all[i].line && flat(all[i].high, at) < 2.5f && std::fabs(all[i].high.y - at.y) < 5.0f)
                {
                    job.low = all[i].low;
                    job.high = all[i].high;
                    say(LogBot, "bot %u: rope: his line hangs, down to %.0f/%.0f, %.0f m lower", id, job.low.x, job.low.z, job.high.y - job.low.y);
                    job.place = at;
                    enter(job, StepGrabs, time);
                    return true;
                }
        }
        if (time - job.stepAt > 7.0)
        {
            mind.lineNext = time + 90.0;
            sayWhyNot(bot, own, job);
            drop(bot, mind, job.letGo > 0.0 ? "his line does not hold" : "cannot shoot it", time, 10.0);
            return false;
        }
        return true;
    case StepGrabs:
        if (hangs)
            return true;
        if (time - job.stepAt > 7.0)
        {
            mind.lineNext = time + 90.0;
            say(LogBot, "bot %u: rope: %.1f m from where the line begins, %.1f m under it, pressed %d times", id, flat(at, job.high), job.high.y - at.y, job.use.count);
            drop(bot, mind, "does not get hold of the line", time, 10.0);
            return false;
        }
        return true;
    case StepSlides:
        if (hangs)
            return true;
        mind.lineNext = time + 60.0;
        say(LogBot, "bot %u: rope: he has come %.0f m down the line in %.1f s, %.0f m from its end", id, job.high.y - at.y, time - job.stepAt, flat(at, job.low));
        drop(bot, mind, "done", time, 4.0);
        return false;
    }
    return false;
}

Mind* mindOf(Bot* bot)
{
    const std::map<unsigned int, Mind>::iterator it = minds.find(bot->getBotId());
    return it == minds.end() || !it->second.has || it->second.soldier != bot->getCurrentEquipment() || now() - it->second.askedAt > 0.6 ? 0 : &it->second;
}

} // namespace

bool ropeTask(BotMain* bot, const SquadPlan& plan, const Task& given, Task& task)
{
    Information* const own = selfOf(bot);
    if (!isOnFoot(own) || !own->getMobile() || !leads(bot) || !MeshNavigator::serves() || !(tuning().Rope_active > 0.0f))
        return false;
    const double time = now();
    Mind& mind = minds[bot->getBotId()];
    if (mind.soldier != bot->getCurrentEquipment())
    {
        mind = Mind();
        mind.soldier = bot->getCurrentEquipment();
        mind.turn = static_cast<std::size_t>(chance(bot->getBotId(), static_cast<unsigned int>(time), 103) * 7.0f);
        mind.next = time + 4.0 + 4.0 * chance(bot->getBotId(), static_cast<unsigned int>(time), 107);
    }
    if (mind.askedAt >= 0.0 && time >= mind.askedAt && time - mind.askedAt < 0.09)
    {
        if (mind.answer)
            task = mind.task;
        return mind.answer;                 // asked by everybody, several times a frame
    }
    mind.askedAt = time;
    mind.answer = false;
    if (mind.has ? !goesOn(bot, own, mind, plan, given, time) : !chooses(bot, own, mind, plan, given, time))
        return false;
    const Job& job = mind.job;
    task = Task();
    task.id = job.task;
    task.kind = job.step == StepKeeps ? TaskHold : TaskWork;
    task.place = job.place;
    task.radius = job.step == StepKeeps ? 2.5f : 0.6f;
    task.look = job.step == StepKeeps ? job.look : job.land;
    task.since = job.stepAt;
    task.until = job.stepAt + 200.0;
    mind.task = task;
    mind.answer = true;
    return true;
}

bool hasRopeJob(Bot* bot) { return mindOf(bot) != 0; }

bool isAtRope(Bot* bot)
{
    const Mind* const mind = mindOf(bot);
    if (!mind)
        return false;
    const Job& job = mind->job;
    return job.step == StepThrows || job.step == StepAims || job.step == StepGrabs || job.step == StepFlies
           || (job.step == StepComes && flat(standsAt(selfOf(bot)), job.low) < kReach + 0.6f);
}

const char* ropeDoing(Bot* bot)
{
    const Mind* const mind = mindOf(bot);
    return mind ? stepName(mind->job.step) : 0;
}

int ropeToHold(Bot* bot)
{
    const Mind* const mind = mindOf(bot);
    IPIArmament* const arms = mind ? armsOf(selfOf(bot)) : 0;
    if (!arms)
        return -1;
    const Job& job = mind->job;
    const bool uses = (job.step == StepThrows || job.step == StepAims) && !(job.letGo > 0.0);
    // Then his rifle again: nobody takes hold of anything with a weapon that is not done yet.
    const int wanted = uses ? job.weapon : arms->getActiveWeapon() == job.weapon || !job.use.count ? gunBeside(selfOf(bot), job.weapon) : -1;
    return wanted == arms->getActiveWeapon() ? -1 : wanted;
}

bool looksAtRope(Bot* bot, Vec3& direction)
{
    const Mind* const mind = mindOf(bot);
    if (!mind)
        return false;
    const Job& job = mind->job;
    if (job.step == StepThrows || job.step == StepAims)
    {
        direction = job.along;
        return true;
    }
    const Vec3 eyes = above(standsAt(selfOf(bot)), kEyes);
    const Vec3 at = job.step == StepFlies ? job.land : job.low;
    const float metres = std::max(0.4f, flat(eyes, at));
    direction.x = (at.x - eyes.x) / metres;
    // Up the rope: that way he will climb.
    direction.y = job.step == StepComes ? 0.7f : std::max(-0.6f, std::min((at.y - eyes.y) / metres, 1.0f));
    direction.z = (at.z - eyes.z) / metres;
    return isAtRope(bot);
}

void useRope(Bot* bot)
{
    Mind* const mind = mindOf(bot);
    Information* const own = selfOf(bot);
    IPIArmament* const arms = armsOf(own);
    io::PlayerInput* const input = bot->getInput();
    if (!mind || !arms || !input)
        return;
    Job& job = mind->job;
    const double time = now();
    if ((job.step == StepThrows || job.step == StepAims) && job.heldSince > 0.0 && !(job.letGo > 0.0))
    {
        // It is out: the weapon is empty, and by then the game may have given him his rifle back.
        WeaponInfo* const used = weaponOf(own, job.weapon);
        if (!used || roundsOf(used) < job.rounds || (arms->getActiveWeapon() != job.weapon && time - job.heldSince > 0.3))
            job.letGo = time;
    }
    if (job.step == StepComes || job.step == StepGrabs)
    {
        // The key that gets one into a vehicle; the engine looks for one first.
        input->setInput(io::PIUse, job.use.at(time, time - job.stepAt > 0.4, 0.15, 1.1) ? 1.0f : 0.0f);
        return;
    }
    if ((job.step != StepThrows && job.step != StepAims) || arms->getActiveWeapon() != job.weapon)
        return;
    WeaponInfo* const tool = weaponOf(own, job.weapon);
    if (!tool)
        return;
    if (job.rounds < 0)
        job.rounds = roundsOf(tool);
    const io::PlayerInputMap fire = static_cast<io::PlayerInputMap>(tool->getWeaponFire());
    const bool steady = offAim(bot, job.along) < (job.step == StepThrows ? 1.6f : 1.0f) && own->getMobile()->getSpeedMagnitude() < kStands;
    job.steadySince = !steady ? -1.0 : job.steadySince < 0.0 ? time : job.steadySince;
    if (job.letGo > 0.0)
    {
        input->setInput(fire, 0.0f);
        return;
    }
    const double holds = job.step == StepThrows ? 1.5 : 0.15;       // a hook is swung before it is let go, a bolt is shot
    if (job.heldSince < 0.0)
    {
        if (job.steadySince < 0.0 || time - job.steadySince < 0.25 || time - job.stepAt < 0.9 || !tool->isReadyToFire())
        {
            input->setInput(fire, 0.0f);
            return;
        }
        job.heldSince = time;
    }
    if (time - job.heldSince < holds || (job.step == StepThrows && !steady && time - job.heldSince < holds + 2.0))
    {
        input->setInput(fire, 1.0f);
        return;
    }
    input->setInput(fire, 0.0f);
    job.letGo = time;
}

bool climbsRope(Bot* bot)
{
    const int hangs = bot->getPlayer()->hangsOn();
    if (!hangs)
        return false;
    io::PlayerInput* const input = bot->getInput();
    const double time = now();
    // Nobody asks for his task while he hangs there.
    const std::map<unsigned int, Mind>::iterator it = minds.find(bot->getBotId());
    Job* const job = it != minds.end() && it->second.has && it->second.soldier == bot->getCurrentEquipment() ? &it->second.job : 0;
    const float height = standsAt(selfOf(bot)).y;
    if (job && hangs == world::HangsOnRope && job->step == StepComes)
    {
        enter(*job, StepClimbs, time);
        job->height = height;
        job->heightAt = time;
        say(LogBot, "bot %u: rope: he hangs on it, %.1f m to climb", bot->getBotId(), job->high.y - height);
    }
    if (job && hangs == world::HangsOnLine && job->step == StepGrabs)
        enter(*job, StepSlides, time);
    if (job && height > job->height + 0.3)
    {
        job->height = height;
        job->heightAt = time;
    }
    const bool stuck = !job || (job->step == StepClimbs && time - job->heightAt > 5.0) || (job->step == StepSlides && time - job->stepAt > 15.0);
    if (hangs == world::HangsOnLine)
    {
        input->setInput(io::PIFire, 0.0f);
        input->setInput(io::PIThrottle, 0.0f);
        input->setInput(io::PIUse, stuck && std::fmod(time, 1.0) < 0.5 ? 1.0f : 0.0f);
        return true;
    }
    // Forwards is up while he looks up, down while he looks down, and down there he would be off it: his eyes first.
    const float up = static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation())->m[9];
    input->setInput(io::PIThrottle, up > 0.05f ? 1.0f : 0.0f);
    input->setInput(io::PIYaw, 0.0f);
    input->setInput(io::PIMouseLookX, 0.0f);
    input->setInput(io::PIMouseLookY, up < 0.35f ? 1.0f : 0.0f);
    input->setInput(io::PIFire, 0.0f);
    input->setInput(io::PIUse, 0.0f);
    input->setInput(io::PIAction, stuck && std::fmod(time, 1.0) < 0.5 ? 1.0f : 0.0f);       // off it
    return true;
}

void forgetRopes()
{
    minds.clear();
    throws.clear();
    lengths.clear();
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
