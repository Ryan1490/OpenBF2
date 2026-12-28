// [CHOSEN, not recovered] docs/bot-commander.md

#include "WorkBrain.h"
#include "CrewBrain.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "BrainLog.h"
#include "BrainSettings.h"
#include "BrainWorld.h"
#include "CommanderBrain.h"
#include "GearBrain.h"
#include "RopeBrain.h"
#include "SoldierBrain.h"
#include "ToolUse.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/BotNavigation.h"
#include "../AIBot/SquadCoordinator.h"
#include "../AIBot/SquadMember.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIUtils/IgnoreListPredicate.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/IBotManager.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/AIPlayerFactory.h"
#include "../../../AIInterface/BFKnowledge/BFObjectEnvironment.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../../Game/Command/CommandDesk.h"
#include "../../../../IO/Input/PlayerInput.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

const int kWork = 2000000;                  // their tasks, never one of the squad's
const float kArm = 1.9f;                    // metres to its wall, for the hand
const float kClear = 24.0f;                 // metres from a charge that goes off
const int kCharges = 5;                     // on one installation at a time

enum Phase { PhaseGoes, PhasePlants, PhaseLeaves, PhaseFires, PhaseRepairs };

struct Job
{
    MissionKind kind = MissionNone;
    unsigned int object = kNobody;
    Phase phase = PhaseGoes;
    int task = 0;
    Vec3 place = {0.0f, 0.0f, 0.0f};        // where he stands
    Vec3 wall = {0.0f, 0.0f, 0.0f};         // what he has before him there
    double since = 0.0, phaseAt = 0.0, next = 0.0;
    int tries = 0;                          // places
    int planted = 0, ammo = -1;
    bool pressed = false, waits = false;
    double pressAt = 0.0;
};
std::map<unsigned int, Job> jobs;           // by bot
std::map<unsigned int, double> shuns;        // by bot: until when he leaves it alone
int lastTask = 0;

// Whether some of his side are where his charges go off. The bots among them are told: they go out of its reach (clearOut), or, without the
// brain, run as from a grenade.
bool oursAt(Bot* bot, const Vec3& at, float blast)
{
    const float radius = std::max(blast, 5.0f) * 1.25f;
    const std::vector<IAIPlayer*>& players = static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)->getAllPlayers();
    bool any = false;
    for (std::size_t i = 0; i < players.size(); ++i)
    {
        IAIPlayer* const player = players[i];
        IAIObject* const body =
            player && player != bot->getPlayer() && player->getSide() == bot->getSide() && player->getIsAlive() ? player->getCurrentVehicle() : 0;
        if (!body || flat(body->getPosition(), at) > radius || std::fabs(body->getPosition().y - at.y) > radius)
            continue;
        any = true;
        Bot* const other = IBotManager::instance->getBotFromPlayerId(player->getId());
        Vec3 last;
        double left = 0.0;
        if (other && !clearOut(other, at, radius) && other->getBotNavigation() && !other->getBotNavigation()->getGrenadeWarning(last, left))     // told again and again he would not get away
            other->getBotNavigation()->setGrenadeWarning(at, now(), false);
    }
    return any;
}

// The weapon for it, -1 without one that is loaded.
int toolOf(Information* own, MissionKind kind)
{
    IPIArmament* const arms = armsOf(own);
    int best = -1, most = 0;
    for (std::size_t i = 0; arms && i < arms->getWeapons().size(); ++i)
    {
        WeaponInfo* const one = WeaponInfoManager::m_instance->getInformation(arms->getWeapon(static_cast<int>(i)));
        if (!one || one->getWeaponActivate() == static_cast<int>(io::PINone))
            continue;
        // A charge that is set off by hand: a mine has no other key.
        if (kind == MissionDestroy && one->getWeaponType() == 4 && isKey(one->getWeaponFire()) && isKey(one->getWeaponAltFire()) && (one->getAmmo() > 0 || one->getCurrentAmmo() > 0))
            return static_cast<int>(i);
        // A wrench mends what has armour; a medikit does nothing to it.
        const int mends = one->getWeaponType() == 1 && isKey(one->getWeaponFire()) ? std::max(one->getStrength(1), one->getStrength(2)) : 0;
        if (kind == MissionRepair && mends > most)
        {
            most = mends;
            best = static_cast<int>(i);
        }
    }
    return best;
}

// A place he can walk to where the installation is within his arm's reach. `skip`: those he has tried.
bool placeAt(Information* own, const Vec3& object, int skip, Vec3& place, Vec3& wall)
{
    FootNavigator feet(own);
    const Vec3 at = standsAt(own);
    std::vector<std::pair<float, std::pair<Vec3, Vec3> > > all;
    for (float ring = 1.2f; ring < 14.0f; ring += 0.9f)
        for (int i = 0; i < 16; ++i)
        {
            const float angle = 0.39269908f * i;
            Vec3 one = {object.x + std::cos(angle) * ring, object.y, object.z + std::sin(angle) * ring};
            one.y = feet.ground(one.x, one.z, object.y + 0.5f);
            if (std::fabs(one.y - object.y) > 5.0f || !feet.reaches(at, one))
                continue;
            // A gun is all legs and barrel: something of it at one of these heights, or its middle in reach.
            static const float heights[] = {1.0f, 0.6f, 1.4f};
            Vec3 hit = object;
            bool any = false;
            for (int h = 0; h < 3 && !any; ++h)
            {
                const Vec3 eyes = above(one, heights[h]);
                const Vec3 middle = {object.x, eyes.y, object.z};
                any = hitsBefore(eyes, middle, own->getAIObject(), hit) && flat(eyes, hit) <= kArm && flat(eyes, hit) >= 0.2f;
            }
            if (!any && ring < kArm + 0.6f)
            {
                hit = above(object, 0.8f);
                any = true;
            }
            if (!any)
                continue;
            // As close to the middle as it goes: what he has before him is then the thing itself, not what lies around it.
            const float away = 0.3f * flat(at, one) + 4.0f * flat(hit, object);
            all.push_back(std::make_pair(away, std::make_pair(one, hit)));
        }
    if (all.empty())
        return false;
    std::sort(all.begin(), all.end(), [](const std::pair<float, std::pair<Vec3, Vec3> >& a, const std::pair<float, std::pair<Vec3, Vec3> >& b) {
        return a.first < b.first;
    });
    const std::size_t which = std::min(static_cast<std::size_t>(skip) * 5, all.size() - 1);
    place = all[which].second.first;
    wall = all[which].second.second;
    return true;
}

// Away from the charge, behind something if there is anything.
bool placeAway(Information* own, const Vec3& from, Vec3& place)
{
    FootNavigator feet(own);
    const Vec3 at = standsAt(own);
    float best = 1e9f;
    for (int i = 0; i < 16; ++i)
    {
        const float angle = 0.39269908f * i;
        Vec3 one = {from.x + std::cos(angle) * (kClear + 4.0f), from.y, from.z + std::sin(angle) * (kClear + 4.0f)};
        if (!feet.settle(at, one) || flat(one, from) < kClear || isWet(one, kWades))
            continue;
        const float cost = flat(at, one) + (clearLine(above(from, 1.0f), above(one, kKneeHead)) ? 15.0f : 0.0f);
        if (cost < best)
        {
            best = cost;
            place = one;
        }
    }
    return best < 1e9f;
}

void enter(Job& job, Phase phase, double time)
{
    job.phase = phase;
    job.phaseAt = time;
    job.task = -(kWork + ++lastTask);
    job.pressed = false;
}

void giveUp(Bot* bot, const char* why, double time, double pause)
{
    works(bot, false, why);
    jobs.erase(bot->getBotId());
    shuns[bot->getBotId()] = time + pause;
}

const command::Installation* installation(unsigned int object)
{
    static std::vector<command::Installation> all;
    static double at = -1000.0;
    const double time = now();
    if (time - at > 0.2 || time < at)
    {
        at = time;
        desk()->installations(all);
    }
    for (std::size_t i = 0; i < all.size(); ++i)
        if (all[i].object == object)
            return &all[i];
    static command::Installation ride;      // armour that has fallen back to be mended
    ride.object = object;
    ride.destroyed = false;
    return wornState(object, ride.at, ride.health) ? &ride : 0;
}

// How many of his squad are at it already; two are enough.
int othersAt(BotMain* bot, unsigned int object)
{
    int count = 0;
    SquadCoordinator* const all = squadOf(bot);
    for (int m = 0; all && m < all->getNumberOfSquadMembers(); ++m)
    {
        SquadMember* const mate = all->getSquadMember(m);
        if (!mate || !mate->isBot() || mate->getBot() == bot)
            continue;
        const std::map<unsigned int, Job>::const_iterator job = jobs.find(mate->getBot()->getBotId());
        count += job != jobs.end() && job->second.object == object && mate->getPlayer() && mate->getPlayer()->getIsAlive() ? 1 : 0;
    }
    return count;
}

} // namespace

void forgetWork()
{
    forgetGear();
    forgetRopes();
    jobs.clear();
    shuns.clear();
}

bool hasTool(Bot* bot, MissionKind kind)
{
    Information* const own = bot && bot->getPlayer() && bot->getPlayer()->getIsAlive() ? selfOf(bot) : 0;
    return own && own->isOfType(ITSoldier) && toolOf(own, kind) >= 0;
}

bool workTask(BotMain* bot, Task& task)
{
    const Told* const told = toldOf(bot);
    const unsigned int id = bot->getBotId();
    const std::map<unsigned int, Job>::iterator has = jobs.find(id);
    const double time = now();
    const bool wanted = told && (told->mission.kind == MissionDestroy || told->mission.kind == MissionRepair) && told->mission.object != kNobody;
    // Whoever has laid a charge sets it off, whatever he is told meanwhile.
    const bool laid = has != jobs.end() && has->second.planted > 0;
    Information* const own = selfOf(bot);
    // A wrench beside armour of ours that stands there to be mended is never idle, whatever he is told about flags.
    unsigned int worn = 0;
    if (!wanted && !laid && own && isOnFoot(own) && toolOf(own, MissionRepair) >= 0)
        worn = has != jobs.end() ? has->second.object : wornRide(bot->getSide(), standsAt(own), 40.0f);
    if (!wanted && !laid && !worn)
    {
        if (has != jobs.end())
            jobs.erase(has);
        return false;
    }
    if (!isOnFoot(own))
        return false;
    const Vec3 at = standsAt(own);
    if (has == jobs.end())
    {
        const std::map<unsigned int, double>::const_iterator no = shuns.find(id);
        const MissionKind kind = worn ? MissionRepair : told->mission.kind;
        const unsigned int object = worn ? worn : told->mission.object;
        if ((no != shuns.end() && time < no->second) || (!worn && flat(at, told->mission.place) > 45.0f) || toolOf(own, kind) < 0
            || othersAt(bot, object) >= 2)
            return false;
        Job job;
        job.kind = kind;
        job.object = object;
        job.since = time;
        const command::Installation* const post = installation(job.object);
        if (!post || (job.kind == MissionDestroy ? post->destroyed : !post->destroyed && post->health >= 0.99f))
            return false;                   // somebody was quicker
        if (!placeAt(own, post->at, 0, job.place, job.wall))
        {
            giveUp(bot, "finds no place to stand at it", time, 60.0);
            return false;
        }
        enter(job, PhaseGoes, time);
        jobs[id] = job;
        say(LogBot, "bot %u: goes to work on an installation at %.0f/%.0f, stands %.1f m from its wall", id, post->at.x, post->at.z, flat(job.place, job.wall));
    }
    Job& job = jobs[id];
    const command::Installation* const post = installation(job.object);
    const bool done = !post || (job.kind == MissionDestroy ? post->destroyed : !post->destroyed && post->health >= 0.99f);
    if (done)
    {
        works(bot, true, job.kind == MissionDestroy ? "it is destroyed" : "it is as good as new");
        jobs.erase(id);
        return false;
    }
    if (time - job.since > 150.0)
    {
        giveUp(bot, "takes too long", time, 30.0);
        return false;
    }
    const float left = flat(at, job.place);
    switch (job.phase)
    {
    case PhaseGoes:
        if (left < 0.6f)
            enter(job, job.kind == MissionDestroy ? PhasePlants : PhaseRepairs, time);
        else if (time - job.phaseAt > 30.0)
        {
            if (++job.tries > 3 || !placeAt(own, post->at, job.tries, job.place, job.wall))
            {
                giveUp(bot, "does not get to it", time, 30.0);
                return false;
            }
            enter(job, PhaseGoes, time);
        }
        break;
    case PhasePlants:
    {
        WeaponInfo* const charge = weaponOf(own, toolOf(own, MissionDestroy));
        if (job.planted >= kCharges || !charge || (time - job.phaseAt > 14.0 && job.planted > 0))
        {
            if (!job.planted || !placeAway(own, job.place, job.place))
            {
                giveUp(bot, job.planted ? "cannot get away from his charge" : "has no charge left", time, 30.0);
                return false;
            }
            say(LogBot, "bot %u: %d charges lie there, gets away from them", id, job.planted);
            enter(job, PhaseLeaves, time);
        }
        else if (time - job.phaseAt > 14.0)
        {
            IPIArmament* const arms = armsOf(own);
            WeaponInfo* const held = weaponOf(own, arms->getActiveWeapon());
            say(LogBot, "bot %u: no charge has left his hands: %s, holds %s, wants weapon %d, state %d, %d in all, %d in it, %s, keys %d %d", id, isWorking(bot) ? "at work" : "busy with something else",
                held ? held->getName().c_str() : "nothing", toolToHold(bot), held ? held->getWeaponState() : -1, held ? held->getAmmo() : -1,
                held ? held->getCurrentAmmo() : -1, held && held->isReadyToFire() ? "ready" : "not ready", held ? held->getWeaponFire() : -1,
                held ? held->getWeaponAltFire() : -1);
            giveUp(bot, "cannot plant his charge", time, 30.0);
            return false;
        }
        break;
    }
    case PhaseLeaves:
        if (left < 1.5f || time - job.phaseAt > 15.0)
        {
            WeaponInfo* const charge = weaponOf(own, toolOf(own, MissionDestroy));
            const bool waits = time - job.phaseAt < 27.0 && oursAt(bot, job.wall, charge ? charge->getExplosionRadius() : 0.0f);
            if (waits && !job.waits)
                say(LogBot, "bot %u: waits, some of his own are still at his charges", id);
            job.waits = waits;
            if (!waits)
                enter(job, PhaseFires, time);
        }
        break;
    case PhaseFires:
        if (time - job.phaseAt > 7.0)
        {
            say(LogCommander, "side %d: bot %d has set off %d charges %.1f m from the middle of their %s, it has %.0f %% of its health left", bot->getSide(),
                bot->getPlayerId(), job.planted, flat(job.wall, post->at), command::postName(post->post), post->health * 100.0f);
            job.planted = 0;
            if (toolOf(own, MissionDestroy) < 0 || !placeAt(own, post->at, job.tries, job.place, job.wall))
            {
                giveUp(bot, "has no charge left", time, 30.0);
                return false;
            }
            enter(job, PhaseGoes, time);
        }
        break;
    case PhaseRepairs:
        if (time - job.phaseAt > 100.0)
        {
            giveUp(bot, "his wrench does nothing to it", time, 60.0);
            return false;
        }
        break;
    }
    task = Task();
    task.id = job.task;
    task.kind = TaskWork;
    task.place = job.place;
    task.radius = 0.5f;
    task.look = job.wall;
    task.object = job.object;
    task.since = job.phaseAt;
    task.until = job.since + 150.0;
    return true;
}

bool isAtWork(Bot* bot)
{
    if (hasRopeJob(bot))
        return isAtRope(bot);
    if (hasGearJob(bot))
        return isAtGear(bot);
    const std::map<unsigned int, Job>::const_iterator job = jobs.find(bot->getBotId());
    return job != jobs.end() && (job->second.phase == PhasePlants || job->second.phase == PhaseFires || job->second.phase == PhaseRepairs);
}

bool lookAtWork(Bot* bot, Vec3& at)
{
    if (hasGearJob(bot))
        return lookAtGear(bot, at);
    const std::map<unsigned int, Job>::const_iterator job = jobs.find(bot->getBotId());
    if (job == jobs.end())
        return false;
    at = job->second.wall;
    return true;
}

int toolToHold(Bot* bot)
{
    if (hasRopeJob(bot))
        return ropeToHold(bot);
    if (hasGearJob(bot))
        return gearToHold(bot);
    const std::map<unsigned int, Job>::const_iterator job = jobs.find(bot->getBotId());
    Information* const own = selfOf(bot);
    IPIArmament* const arms = armsOf(own);
    if (job == jobs.end() || !arms)
        return -1;
    int tool = toolOf(own, job->second.kind);
    if (tool < 0 && job->second.kind == MissionDestroy)     // the last charge is out: its trigger is still in the same place
        for (std::size_t i = 0; i < arms->getWeapons().size() && tool < 0; ++i)
        {
            WeaponInfo* const one = weaponOf(own, static_cast<int>(i));
            tool = one && one->getWeaponType() == 4 && isKey(one->getWeaponAltFire()) ? static_cast<int>(i) : -1;
        }
    return tool == arms->getActiveWeapon() ? -1 : tool;
}

void useTool(Bot* bot)
{
    if (hasRopeJob(bot))
    {
        useRope(bot);
        return;
    }
    if (hasGearJob(bot))
    {
        useGear(bot);
        return;
    }
    const std::map<unsigned int, Job>::iterator it = jobs.find(bot->getBotId());
    if (it == jobs.end() || !isAtWork(bot) || toolToHold(bot) >= 0)
        return;
    Job& job = it->second;
    Information* const own = selfOf(bot);
    IPIArmament* const arms = armsOf(own);
    WeaponInfo* const tool = arms ? weaponOf(own, arms->getActiveWeapon()) : 0;
    io::PlayerInput* const input = bot->getInput();
    if (!tool || !input)
        return;
    const double time = now();
    const io::PlayerInputMap fire = static_cast<io::PlayerInputMap>(tool->getWeaponFire());
    const io::PlayerInputMap other = static_cast<io::PlayerInputMap>(tool->getWeaponAltFire());
    if (job.kind == MissionRepair)
    {
        input->setInput(fire, 1.0f);
        return;
    }
    if (tool->getWeaponType() != 4 || !isKey(fire) || !isKey(other))
        return;
    // Which of the two he holds: the charge, or what sets it off (BBPC4).
    const bool trigger = tool->getWeaponState() == 1;
    const bool wantsTrigger = job.phase == PhaseFires;
    const int left = tool->getAmmo() + tool->getCurrentAmmo();
    if (job.phase == PhasePlants && job.ammo >= 0 && left < job.ammo)
    {
        ++job.planted;
        job.next = time + 0.8;
        job.pressed = false;
    }
    job.ammo = left;
    if (time - job.phaseAt < 0.6 || time < job.next || (wantsTrigger && trigger && time - job.phaseAt < 5.0 && oursAt(bot, job.wall, tool->getExplosionRadius())))
    {
        input->setInput(fire, 0.0f);
        input->setInput(other, 0.0f);
        return;
    }
    // A key is pressed for a moment, then let go.
    if (!job.pressed)
    {
        job.pressed = true;
        job.pressAt = time;
    }
    const bool down = time - job.pressAt < 0.2;
    input->setInput(trigger == wantsTrigger ? fire : other, down ? 1.0f : 0.0f);
    input->setInput(trigger == wantsTrigger ? other : fire, 0.0f);
    if (!down)
    {
        job.pressed = false;
        job.next = time + 0.7;
    }
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
