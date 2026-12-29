// [CHOSEN, not recovered] docs/bot-soldiers.md

#include "GearBrain.h"

#include <algorithm>
#include <map>

#include "BrainLog.h"
#include "BrainSettings.h"
#include "GearRules.h"
#include "MeshNavigator.h"
#include "Objectives.h"
#include "SoldierBrain.h"
#include "SquadBrain.h"
#include "ToolUse.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/SensedObject.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../Main/BotManager.h"
#include "../Main/InformationManager.h"
#include "../Navmesh/NavmeshSystem.h"
#include "../../../AIInterface/BFKnowledge/BFGameEffector.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/AIPlayerFactory.h"
#include "../../../AIInterface/BFKnowledge/BFGame.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

const int kGear = 4000000;                  // their tasks, neither the squad's nor WorkBrain's
const int kFootWay = 0x300000;              // who asks for a way: on foot
const unsigned int kWheelWay = 0x700000u;   // and on a mesh for vehicles
const float kSafe = 16.0f;                  // metres from a charge he wants to outlive

enum Chore { ChoreMineAT, ChoreMineAP, ChoreCharge, ChoreSpring, ChoreWatch, kChores };
enum Step { StepAsks, StepGoes, StepUses, StepLeaves, StepWaits };

const char* choreName(int chore)
{
    static const char* const names[kChores] = {"mines a road", "mines a passage", "hides a charge", "sets off his charge", "looks through his glasses"};
    return chore >= 0 && chore < kChores ? names[chore] : "?";
}

struct Where { Vec3 stand, aim; };          // his feet, and what he looks at to put it there

struct Job
{
    Chore chore = ChoreWatch;
    Step step = StepAsks;
    int task = 0, weapon = -1;
    std::vector<Where> at;
    std::size_t on = 0;
    Vec3 place = {0.0f, 0.0f, 0.0f}, aim = {0.0f, 0.0f, 0.0f};
    double since = 0.0, stepAt = 0.0, longest = 0.0;    // `longest`: seconds he gives himself for the way
    int rounds = -1, laid = 0, posture = Crouching;
    KeyPress fire, other;
    Vec3 from = {0.0f, 0.0f, 0.0f};         // where whoever is to step on it comes from
    Vec3 keep = {0.0f, 0.0f, 0.0f};         // the place it is there for
    bool stays = false;                     // his squad keeps that place; else it is about to leave it
    int body = BodyTank;
    bool fired = false;
    bool nest = false;                      // a sniper's, before his nest: what his squad is about does not matter
    double kept = -1.0;                     // since when something keeps him from it
};

struct Mind
{
    unsigned int soldier = kNobody;
    bool has = false;
    Job job;
    double next = 0.0, watchAt = 0.0, askedAt = -1.0, noWayUntil[2] = {0.0, 0.0};
    bool answer = false;
    Task task;
    std::vector<Vec3> charges;              // his, still out there
    double chargedAt = 0.0, onItSince = -1.0;
    float reach = 6.0f;
    int weapon = -1;                        // what sets them off
    double spotAt = -1000.0;
};

struct Mine { bool vehicles; Vec3 at; unsigned int bot; int side; double time; };

std::map<unsigned int, Mind> minds;         // by bot
std::map<unsigned int, Mine> mines;         // by the number of the round
int lastTask = 0;

void enter(Job& job, Step step, double time)
{
    job.step = step;
    job.stepAt = time;
    job.task = -(kGear + ++lastTask);
    job.fire = job.other = KeyPress();
    job.rounds = -1;
    job.longest = 0.0;
}

// To where the next one goes. His task has to name the place from the first: he asks for it once.
void goesTo(Job& job, double time)
{
    job.place = job.at[job.on].stand;
    job.aim = job.at[job.on].aim;
    enter(job, StepGoes, time);
}

void drop(Bot* bot, Mind& mind, const char* why, double time, double pause)
{
    if (tuning().Log_every > 0.0f)
        say(LogBot, "bot %u: %s: over after %.0f s, %d laid: %s", bot->getBotId(), choreName(mind.job.chore), time - mind.job.since, mind.job.laid, why);
    mind.has = false;
    mind.next = time + pause;
}

int minesOf(unsigned int bot, int side, bool vehicles)
{
    int count = 0;
    for (std::map<unsigned int, Mine>::const_iterator it = mines.begin(); it != mines.end(); ++it)
        count += it->second.bot == bot && it->second.side == side && it->second.vehicles == vehicles ? 1 : 0;
    return count;
}

float nearestMine(int side, bool vehicles, const Vec3& at)
{
    float best = 1000.0f;
    for (std::map<unsigned int, Mine>::const_iterator it = mines.begin(); it != mines.end(); ++it)
        if (it->second.vehicles == vehicles && (it->second.side == side || it->second.side == 0))
            best = std::min(best, flat(it->second.at, at));
    return best;
}

// Where they come from: what they hold nearest to that place; else what nobody can take from them, their base; else what is
// not ours yet.
bool theirPlace(int side, const Vec3& to, Vec3& from)
{
    const std::vector<Objective>& all = objectives();
    for (int rank = 0; rank < 3; ++rank)
    {
        float best = 1e9f;
        for (std::size_t i = 0; i < all.size(); ++i)
        {
            const Objective& one = all[i];
            const bool theirs = rank == 0 ? isOurs(one, 3 - side) : rank == 1 ? one.state == ObjectiveLocked && !isOurs(one, side) : !isOurs(one, side);
            const float away = flat(one.place, to);
            if (theirs && away > 40.0f && away < best)
            {
                best = away;
                from = one.place;
            }
        }
        if (best < 1e9f)
            return true;
    }
    // No flag tells it, for every one is ours: from where they were seen last, a vehicle before a man.
    std::vector<Contact> known;
    teamContacts(side, 120.0, known);
    float best = 1e9f;
    for (std::size_t i = 0; i < known.size(); ++i)
    {
        const float away = flat(known[i].place, to), cost = away + (known[i].soldier ? 400.0f : 0.0f);
        if (away > 60.0f && !known[i].fell && cost < best)
        {
            best = cost;
            from = known[i].place;
        }
    }
    return best < 1e9f;
}

bool snap(int body, const Vec3& near, Vec3& at)
{
    const NavmeshStore& store = NavmeshSystem::instance().store(body);
    static const float reaches[] = {3.0f, 10.0f, 25.0f, 50.0f};
    NavmeshSpot spot;
    for (std::size_t i = 0; i < 4; ++i)
        if (store.find(near, reaches[i], 4.0f + reaches[i] * 0.3f, 6.0f + reaches[i] * 0.3f, -1, spot))
        {
            at = spot.at;
            return true;
        }
    return false;
}

// How wide the way is there, from side to side, for that kind of vehicle.
float roadWidth(int body, const Vec3& at, float x, float z)
{
    const NavmeshStore& store = NavmeshSystem::instance().store(body);
    float width = body == BodyJeep ? 2.2f : 3.6f;               // its mesh ends half of it before what is in the way
    NavmeshSpot spot;
    for (int side = -1; side <= 1; side += 2)
        for (float k = 1.0f; k <= 11.0f; k += 1.0f)
        {
            const Vec3 beside = {at.x - z * k * side, at.y, at.z + x * k * side};
            if (!store.find(beside, 0.6f, 2.0f, 2.0f, -1, spot))
                break;
            width += 1.0f;
        }
    return width;
}

struct Pick { Vec3 at; float x, z, width, before, score; };     // x, z: the way they go there

// The best place for one along a way that ends at what he keeps.
bool pickSpot(BotMain* bot, Information* own, const std::vector<Vec3>& way, bool vehicles, int body, float apart, const std::vector<Contact>& threats,
              Pick& best)
{
    const MineRules rules = mineRules(vehicles, apart);
    const Vec3 at = standsAt(own);
    const float length = routeLength(way);
    best.score = 0.0f;
    const float step = vehicles ? 3.0f : 1.5f;
    for (float before = rules.nearest; before <= std::min(rules.furthest, length - 8.0f); before += step)
    {
        Pick one;
        one.at = routeAt(way, length - before);
        const Vec3 on = routeAt(way, length - before + 2.0f);
        const float metres = flat(one.at, on);
        if (metres < 0.5f)
            continue;
        one.x = (on.x - one.at.x) / metres;
        one.z = (on.z - one.at.z) / metres;
        one.before = before;
        MineSpot spot;
        spot.before = before;
        spot.walk = flat(at, one.at);
        spot.other = nearestMine(bot->getSide(), vehicles, one.at);
        if (spot.other < rules.apart || spot.walk > rules.walks || isWet(one.at, 0.15f))
            continue;
        if (vehicles)
            spot.width = roadWidth(body, one.at, one.x, one.z);
        else
        {
            const Vec2 left = {-one.z, one.x}, right = {one.z, -one.x};
            spot.width = MeshNavigator::room(one.at, left, 7.0f) + MeshNavigator::room(one.at, right, 7.0f) + 0.6f;
        }
        for (std::size_t i = 0; i < threats.size() && !spot.seen; ++i)
            spot.seen = clearLine(eyesOf(threats[i]), above(one.at, 1.0f));
        one.width = spot.width;
        one.score = mineSpotScore(spot, rules) * (0.8f + 0.2f * chance(bot->getBotId(), static_cast<unsigned int>(before * 2.0f), 61));
        if (one.score > best.score)
            best = one;
    }
    return best.score > 0.12f;
}

// Where he stands and looks to put them there: across a wide way, one behind the other on a narrow one.
void layOut(Information* own, const Pick& pick, bool vehicles, int count, std::vector<Where>& out)
{
    FootNavigator feet(own);
    const Vec3 at = standsAt(own);
    const bool across = vehicles && pick.width > 7.5f;
    const float stand = vehicles ? 1.5f : 1.1f;
    for (int i = 0; i < count; ++i)
    {
        const float off = i == 0 ? 0.0f : (i & 1 ? 1.0f : -1.0f) * ((i + 1) / 2);
        Vec3 there = pick.at;
        if (vehicles && across)
        {
            const float side = (count == 2 ? (i == 0 ? -0.5f : 0.5f) : off) * std::min(3.4f, pick.width / 3.0f);
            there.x += -pick.z * side;
            there.z += pick.x * side;
        }
        else
        {
            there.x += pick.x * off * (vehicles ? 4.0f : 3.0f);
            there.z += pick.z * off * (vehicles ? 4.0f : 3.0f);
        }
        there.y = feet.ground(there.x, there.z, pick.at.y + 0.5f);
        Where one;
        // From the side of the place he keeps: a claymore looks where he looks.
        one.stand.x = there.x + pick.x * stand;
        one.stand.y = there.y;
        one.stand.z = there.z + pick.z * stand;
        const Vec3 wanted = one.stand;
        if (!feet.settle(at, one.stand) || flat(one.stand, wanted) > 1.5f)
            continue;
        one.aim = there;
        one.aim.x -= pick.x * 0.2f;
        one.aim.z -= pick.z * 0.2f;
        out.push_back(one);
    }
}

// Away from his charges, with them in sight: he has to see who comes.
bool overlook(Information* own, const std::vector<Vec3>& charges, float reach, Vec3& place)
{
    FootNavigator feet(own);
    const Vec3 at = standsAt(own), middle = charges[0];
    float best = 1e9f;
    for (int ring = 0; ring < 3; ++ring)
        for (int i = 0; i < 16; ++i)
        {
            const float angle = 0.39269908f * i + ring * 0.13f, metres = std::max(kSafe, reach * 2.4f) + 2.0f + ring * 8.0f;
            Vec3 one = {middle.x + std::cos(angle) * metres, middle.y, middle.z + std::sin(angle) * metres};
            if (!feet.settle(at, one) || flat(one, middle) < std::max(kSafe, reach * 2.2f) || isWet(one, kWades))
                continue;
            const Vec3 charge = above(middle, 0.9f);
            const bool sees = clearLine(above(one, kEyes), charge, own->getAIObject());
            const bool hides = !clearLine(above(one, kKneeHead - 0.2f), charge, own->getAIObject());
            const float cost = flat(at, one) + (sees ? 0.0f : 60.0f) + (hides ? 0.0f : 12.0f);
            if (cost < best)
            {
                best = cost;
                place = one;
            }
        }
    return best < 1e9f;
}

// ---- what is about his charges

AmbushFacts aboutCharges(BotMain* bot, Information* own, Mind& mind, double time)
{
    AmbushFacts facts;
    std::vector<Contact> known;
    teamContacts(bot->getSide(), 1.0, known);
    const Vec3 at = standsAt(own);
    for (std::size_t c = 0; c < mind.charges.size(); ++c)
    {
        const Vec3& charge = mind.charges[c];
        int count = 0;
        for (std::size_t i = 0; i < known.size(); ++i)
        {
            const float away = flat(known[i].place, charge);
            if (known[i].handle == kNobody || std::fabs(known[i].place.y - charge.y) > 5.0f)
                continue;
            facts.enemy = std::min(facts.enemy, away);
            count += away < mind.reach ? 1 : 0;
        }
        facts.enemies = std::max(facts.enemies, count);
        if (flat(charge, at) < facts.own)
        {
            facts.own = flat(charge, at);
            facts.hidden = !clearLine(above(charge, 0.8f), above(at, kKneeEyes), own->getAIObject());
        }
    }
    if (facts.enemies > 0)
    {
        const std::vector<IAIPlayer*>& all = static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)->getAllPlayers();
        for (std::size_t i = 0; i < all.size(); ++i)
        {
            IAIPlayer* const one = all[i];
            IAIObject* const object = one && one != bot->getPlayer() && one->getSide() == bot->getSide() && one->getIsAlive() ? one->getCurrentVehicle() : 0;
            for (std::size_t c = 0; object && c < mind.charges.size(); ++c)
                facts.friendly = std::min(facts.friendly, flat(object->getPosition(), mind.charges[c]));
        }
        mind.onItSince = mind.onItSince < 0.0 ? time : mind.onItSince;
        facts.waited = static_cast<float>(time - mind.onItSince);
    }
    else
        mind.onItSince = -1.0;
    return facts;
}

// ---- glasses

// Where he looks next: at somebody far off they know of, else down the longest view he has.
bool nextView(BotMain* bot, Information* own, Job& job, const Vec3& towards, double time)
{
    std::vector<Contact> known;
    contactsOf(bot, standsAt(own), known, 25.0, weaponOf(own, job.weapon) ? weaponOf(own, job.weapon)->getUse().binoculars.range : 300.0f, 4);
    const Vec3 at = standsAt(own);
    const unsigned int id = bot->getBotId(), turn = static_cast<unsigned int>(time * 2.0);
    if (!known.empty() && chance(id, turn, 71) < 0.5f)
    {
        const Contact& one = known[turn % known.size()];
        if (flat(one.place, at) > 40.0f)
        {
            job.aim = above(one.place, 1.2f);
            return true;
        }
    }
    const float base = flat(towards, at) > 3.0f ? std::atan2(towards.z - at.z, towards.x - at.x) : 0.0f;
    float best = 0.0f;
    int posture = job.posture;
    for (int stand = 0; stand < 2; ++stand)
        for (int i = 0; i < 6; ++i)
        {
            const float angle = base + 1.9f * (chance(id, turn + i, 73 + stand) - 0.5f);
            const Vec3 eyes = above(at, stand ? kEyes : kKneeEyes);
            const Vec3 far = {eyes.x + std::cos(angle) * 260.0f, eyes.y - 1.0f, eyes.z + std::sin(angle) * 260.0f};
            Vec3 hit = far;
            hitsBefore(eyes, far, own->getAIObject(), hit);
            const float metres = flat(eyes, hit) * (stand ? 0.8f : 1.0f);           // he does not stand up for a little more
            if (metres > best)
            {
                best = metres;
                job.aim = hit;
                posture = stand ? Standing : Crouching;
            }
        }
    job.posture = posture;
    return best > 55.0f;
}

// A real report: the voice, and the mark on the map of every player of his side.
void reports(BotMain* bot, Mind& mind, double time)
{
    if (time - mind.spotAt < 6.0)
        return;
    const std::map<unsigned int, SensedObject*>& sensed = bot->getSensedObjects();
    const Vec3 at = standsAt(selfOf(bot));
    for (std::map<unsigned int, SensedObject*>::const_iterator it = sensed.begin(); it != sensed.end(); ++it)
    {
        if (!seesNow(bot, it->first, 0.6))
            continue;
        Information* const info = informationManager->getInformation(it->first);
        world::IObject* const object = info && !isGone(info) && info->getSide() == 3 - bot->getSide() && info->getAIObject()
                                           ? info->getAIObject()->getObject() : 0;
        if (!object || flat(info->getPosition(), at) < 45.0f || !bot->getPlayer()->getPlayer())
            continue;
        mind.spotAt = time;
        static_cast<IAIGame*>(CommonSingletonServer::m_iaiGame)->enemySpottedByAI(bot->getPlayer()->getPlayer(), object);
        say(LogBot, "bot %u: reports %s, %.0f m away, through his glasses", bot->getBotId(), info->getName().c_str(), flat(info->getPosition(), at));
        return;
    }
}

// ---- what to do next

// The place he leaves something at: the one his squad keeps, or a flag of ours he is still at. A squad seldom stays where it has
// won: whoever has mines or a charge puts them there, then runs after the others.
bool keepsOne(BotMain* bot, Information* own, const SquadPlan& plan, const Task& given, Vec3& place, Vec3& pole, bool& flag, bool& stays)
{
    const Vec3 at = standsAt(own);
    stays = plan.owned && plan.mode == SquadHold && flat(at, plan.objective) < 60.0f;
    if (stays)
    {
        place = plan.objective;
        pole = plan.pole;
        flag = plan.flag;
        return given.kind == TaskHold || given.kind == TaskCover;
    }
    if (given.kind != TaskTravel && given.kind != TaskBound && given.kind != TaskCover && given.kind != TaskHold)
        return false;
    const std::vector<Objective>& all = objectives();
    const float near = 45.0f;
    float best = near;
    for (std::size_t i = 0; i < all.size(); ++i)
        if (all[i].action == ObjectiveTake && isOpen(all[i]) && isOurs(all[i], bot->getSide()) && flat(all[i].place, at) < best)
        {
            best = flat(all[i].place, at);
            place = orderPlace(all[i], own, bot->getSide());
            pole = all[i].place;
            flag = true;
        }
    return best < near;
}

bool begins(BotMain* bot, Information* own, Mind& mind, Chore chore, int weapon, double time)
{
    mind.has = true;
    mind.job = Job();
    mind.job.chore = chore;
    mind.job.weapon = weapon;
    mind.job.since = time;
    mind.job.place = standsAt(own);
    enter(mind.job, chore == ChoreMineAT || chore == ChoreMineAP ? StepAsks : StepUses, time);
    if (tuning().Log_every > 0.0f)
        say(LogBot, "bot %u: %s, %s", bot->getBotId(), choreName(chore), weaponOf(own, weapon) ? weaponOf(own, weapon)->getName().c_str() : "?");
    return true;
}

bool chooses(BotMain* bot, Information* own, Mind& mind, const SquadPlan& plan, const Task& given, double time)
{
    const unsigned int id = bot->getBotId();
    if (given.nest)
        return false;                       // docs/bot-snipers.md
    if (time < mind.next || pressureOn(bot) > 0.12f || (enemyInSight(bot) >= 0.0f && enemyInSight(bot) < 90.0f)
        || (!plan.threats.empty() && flat(plan.threats[0].place, standsAt(own)) < 50.0f))
        return false;
    Vec3 keep = plan.objective, pole = plan.pole;
    bool flag = false, stays = false;
    const bool keeps = keepsOne(bot, own, plan, given, keep, pole, flag, stays);
    if (!keeps && given.kind != TaskCover && given.kind != TaskHold)
        return false;
    mind.next = time + 3.0 + 2.0 * chance(id, static_cast<unsigned int>(time), 79);
    const Vec3 at = standsAt(own);
    if (keeps)
    {
        const WeaponRole roles[2] = {WRMineAT, WRMineAP};
        for (int i = 0; i < 2; ++i)
        {
            const int weapon = time > mind.noWayUntil[i] ? gearOf(own, roles[i]) : -1;
            if (weapon < 0 || minesOf(id, bot->getSide(), i == 0) >= weaponOf(own, weapon)->getUse().mine.most)
                continue;
            begins(bot, own, mind, i == 0 ? ChoreMineAT : ChoreMineAP, weapon, time);
            mind.job.keep = keep;
            mind.job.stays = stays;
            if (!theirPlace(bot->getSide(), keep, mind.job.from))
            {
                mind.noWayUntil[i] = time + 60.0;
                drop(bot, mind, "nobody knows where they come from", time, 5.0);
                return false;
            }
            if (i == 0)
                while (mind.job.body > BodySoldier && !NavmeshSystem::instance().ways(mind.job.body).isOpen())
                    --mind.job.body;
            return i > 0 || mind.job.body > BodySoldier;
        }
        const int charge = mind.charges.empty() && flag ? gearOf(own, WRC4) : -1;
        if (charge >= 0 && weaponOf(own, charge)->getUse().c4.traps && isKey(weaponOf(own, charge)->getWeaponAltFire())
            && nearestMine(bot->getSide(), false, pole) > 3.0f)
        {
            // One of them to a flag.
            for (std::map<unsigned int, Mind>::const_iterator it = minds.begin(); it != minds.end(); ++it)
                for (std::size_t c = 0; c < it->second.charges.size(); ++c)
                    if (flat(it->second.charges[c], pole) < 12.0f)
                        return false;
            begins(bot, own, mind, ChoreCharge, charge, time);
            mind.job.keep = keep;
            mind.job.stays = stays;
            FootNavigator feet(own);
            const int count = std::min(weaponOf(own, charge)->getUse().c4.most, roundsOf(weaponOf(own, charge)));
            const float first = chance(id, static_cast<unsigned int>(time), 83);
            for (int i = 0; i < 24 && static_cast<int>(mind.job.at.size()) < count; ++i)
            {
                // Close to the pole, where whoever wants the flag stands; a step further off where there is no room.
                const float angle = 6.2831853f * (first + i / 8.0f), off = 1.6f + 1.1f * (i / 8);
                Where one;
                one.aim.x = pole.x + std::cos(angle) * off;
                one.aim.y = pole.y;
                one.aim.z = pole.z + std::sin(angle) * off;
                one.stand.x = pole.x + std::cos(angle) * (off + 1.3f);
                one.stand.y = keep.y;
                one.stand.z = pole.z + std::sin(angle) * (off + 1.3f);
                const Vec3 wanted = one.stand;
                if (!feet.settle(at, one.stand) || flat(one.stand, wanted) > 1.2f)
                    continue;
                bool apart = true;
                for (std::size_t j = 0; j < mind.job.at.size(); ++j)
                    apart = apart && flat(mind.job.at[j].aim, one.aim) > 1.8f;
                if (!apart)
                    continue;
                one.aim.y = feet.ground(one.aim.x, one.aim.z, one.stand.y + 0.5f);
                mind.job.at.push_back(one);
            }
            if (mind.job.at.empty())
            {
                drop(bot, mind, "no room for it at the flag", time, 60.0);
                return false;
            }
            goesTo(mind.job, time);
            return true;
        }
    }
    const int glasses = time > mind.watchAt ? gearOf(own, WRBinoculars) : -1;
    if (glasses >= 0 && own->getMobile() && own->getMobile()->getSpeedMagnitude() < kStands)
    {
        const WeaponUse& use = weaponOf(own, glasses)->getUse();
        mind.watchAt = time + use.binoculars.every * (0.7f + 0.6f * chance(id, static_cast<unsigned int>(time), 89));
        begins(bot, own, mind, ChoreWatch, glasses, time);
        mind.job.from = given.look;
        if (nextView(bot, own, mind.job, given.look, time))
            return true;
        drop(bot, mind, "no view from here", time, 2.0);
    }
    return false;
}

// ---- how it goes on; false = it is over

bool goesOn(BotMain* bot, Information* own, Mind& mind, const SquadPlan& plan, const Task& given, double time)
{
    Job& job = mind.job;
    const Vec3 at = standsAt(own);
    const unsigned int id = bot->getBotId();
    const bool waits = job.step == StepWaits;
    const bool lays = job.chore == ChoreMineAT || job.chore == ChoreMineAP || job.chore == ChoreCharge;
    const float knows = plan.threats.empty() ? 1000.0f : flat(plan.threats[0].place, at);
    const bool called = !job.nest && given.kind != TaskHold && given.kind != TaskCover
                        && (job.chore == ChoreWatch || (given.kind != TaskTravel && given.kind != TaskBound && given.kind != TaskCapture));
    if (lays && !waits)
    {
        // Something keeps him from it: he sees to that first, then goes on where he was. Given up only after ten seconds.
        if (called || keptFrom(job.step == StepUses, enemyInSight(bot), knows, pressureOn(bot)))
        {
            job.kept = job.kept < 0.0 ? time : job.kept;
            if (called || time - job.kept > 10.0)
                drop(bot, mind, called ? "his squad calls him" : "they keep him from it", time, 8.0);
            return false;
        }
        if (job.kept >= 0.0)
        {
            job.kept = -1.0;
            if (job.on < job.at.size() && (job.step == StepGoes || job.step == StepUses))
                goesTo(job, time);
        }
    }
    const bool disturbed = job.chore != ChoreSpring && (!lays || waits)
                           && (enemyInSight(bot) >= 0.0f || pressureOn(bot) > (waits ? 0.35f : 0.15f) || (knows < 55.0f && !waits) || called);
    // Through his glasses he looks for them: one far off is what he wants to see.
    if (disturbed && !(job.chore == ChoreWatch && enemyInSight(bot) > 70.0f && pressureOn(bot) < 0.1f))
    {
        drop(bot, mind, "something else to do", time, 8.0);
        return false;
    }
    WeaponInfo* const weapon = weaponOf(own, job.weapon);
    if (!weapon)
    {
        drop(bot, mind, "he has it no more", time, 10.0);
        return false;
    }
    switch (job.step)
    {
    case StepAsks:
    {
        std::vector<Vec3> way;
        bool failed = false, found = false;
        const bool vehicles = job.chore == ChoreMineAT;
        if (vehicles)
        {
            Vec3 from, to;
            failed = !snap(job.body, job.from, from) || !snap(job.body, job.keep, to);
            std::vector<WayPoint> points;
            const NavmeshWays::Answer answer =
                failed ? NavmeshWays::None : NavmeshSystem::instance().ways(job.body).ask(kWheelWay + id, from, to, points);
            failed = answer == NavmeshWays::None;
            found = answer == NavmeshWays::Found;
            if (found)
            {
                way.push_back(from);
                for (std::size_t i = 0; i < points.size(); ++i)
                    if (flat(points[i].at, way.back()) > 0.5f)
                        way.push_back(points[i].at);
            }
        }
        else
        {
            FootNavigator feet(own);
            Vec3 from = job.from;
            failed = !feet.settle(at, from);
            found = !failed && feet.route(kFootWay + static_cast<int>(id), from, job.keep, way, failed);
        }
        if (!found && !failed && time - job.stepAt < 6.0)
            return true;
        Pick pick;
        const WeaponUse& use = weapon->getUse();
        const int count = std::min(std::min(use.mine.most - minesOf(id, bot->getSide(), vehicles), roundsOf(weapon)), vehicles ? 3 : 1);
        if (found && pickSpot(bot, own, way, vehicles, job.body, use.mine.apart, plan.threats, pick))
            layOut(own, pick, vehicles, count, job.at);
        if (job.at.empty())
        {
            mind.noWayUntil[vehicles ? 0 : 1] = time + 45.0;
            drop(bot, mind, failed ? "no way they could come by" : "no good place on their way", time, 4.0);
            return false;
        }
        say(LogBot, "bot %u: %s at %.0f/%.0f, %.0f m wide, %.0f m before %.0f/%.0f, %.0f m to go, score %.2f", id, choreName(job.chore), pick.at.x, pick.at.z,
            pick.width, pick.before, job.keep.x, job.keep.z, flat(at, pick.at), pick.score);
        goesTo(job, time);
        return true;
    }
    case StepGoes:
        if (!(job.longest > 0.0))
            job.longest = 10.0 + metresTo(at, job.place) / 1.8f;
        // Close by and he does not get on: from there his arm does it too.
        if (flat(at, job.place) < 0.75f || (flat(at, job.place) < 2.0f && time - job.stepAt > 1.5 && own->getMobile()->getSpeedMagnitude() < kStands))
        {
            job.place = at;
            enter(job, StepUses, time);
        }
        else if (time - job.stepAt > job.longest)
        {
            say(LogBot, "bot %u: %s: %.1f m left to his place, %.1f to where it goes, %.1f m/s, %s", id, choreName(job.chore), flat(at, job.place),
                flat(at, job.aim), own->getMobile()->getSpeedMagnitude(), isWorking(bot) ? "at work" : "not at work");
            drop(bot, mind, "does not get there", time, 20.0);
            return false;
        }
        return true;
    case StepUses:
        if (job.chore == ChoreWatch)
        {
            const WeaponUse& use = weapon->getUse();
            reports(bot, mind, time);
            if (time - job.since > use.binoculars.lasts)
            {
                drop(bot, mind, "has seen enough", time, 3.0);
                return false;
            }
            if (time - job.stepAt > 1.9)
            {
                nextView(bot, own, job, job.from, time);
                job.stepAt = time;
            }
            return true;
        }
        if (job.chore == ChoreSpring)
        {
            if ((job.fired && time - job.stepAt > 0.9) || time - job.since > 6.0)
            {
                say(LogBot, "bot %u: his charges %s", id, job.fired ? "are off" : "do not go off");
                mind.charges.clear();
                drop(bot, mind, job.fired ? "done" : "his trigger does nothing", time, 6.0);
                return false;
            }
            return true;
        }
        if (job.rounds >= 0 && roundsOf(weapon) < job.rounds)
        {
            ++job.laid;
            job.rounds = roundsOf(weapon);
            if (job.chore == ChoreCharge)
            {
                mind.charges.push_back(job.aim);
                mind.chargedAt = time;
                mind.reach = weapon->getUse().c4.reach;
                mind.weapon = job.weapon;
            }
            say(LogBot, "bot %u: %s, number %d at %.0f/%.0f, %d left", id, choreName(job.chore), job.laid, job.aim.x, job.aim.z, roundsOf(weapon));
            if (++job.on < job.at.size())
            {
                goesTo(job, time);
                return true;
            }
            if (job.chore != ChoreCharge)
            {
                drop(bot, mind, "done", time, weapon->getUse().mine.delay);
                return false;
            }
            if (!job.stays)
            {
                drop(bot, mind, "done, on with the others", time, 6.0);     // whoever sees them there tells him
                return false;
            }
            if (!overlook(own, mind.charges, mind.reach, job.place))
            {
                drop(bot, mind, "no place to watch it from", time, 6.0);
                return false;
            }
            enter(job, StepLeaves, time);
            return true;
        }
        if (time - job.stepAt > 7.0)
        {
            WeaponInfo* const held = weaponOf(own, armsOf(own)->getActiveWeapon());
            say(LogBot, "bot %u: nothing has left his hands: %s, holds %s, wants %s, state %d, %d rounds, %s, %d presses", id,
                isWorking(bot) ? "at work" : "busy with something else", held ? held->getName().c_str() : "nothing", weapon->getName().c_str(),
                weapon->getWeaponState(), roundsOf(weapon), weapon->isReadyToFire() ? "ready" : "not ready", job.fire.count);
            drop(bot, mind, "cannot put it down", time, 30.0);
            return false;
        }
        return true;
    case StepLeaves:
        if (flat(at, job.place) < 1.2f || time - job.stepAt > 20.0)
            enter(job, StepWaits, time);
        return true;
    case StepWaits:
        job.aim = above(mind.charges.empty() ? job.aim : mind.charges[0], 1.0f);
        if (mind.charges.empty() || time - job.stepAt > 80.0)
        {
            drop(bot, mind, "nobody comes", time, 25.0);
            return false;
        }
        return true;
    }
    return false;
}

Mind* mindOf(Bot* bot)
{
    const std::map<unsigned int, Mind>::iterator it = minds.find(bot->getBotId());
    return it == minds.end() || !it->second.has || it->second.soldier != bot->getCurrentEquipment() || now() - it->second.askedAt > 0.6 ? 0 : &it->second;
}

} // namespace

bool gearTask(BotMain* bot, const SquadPlan& plan, const Task& given, Task& task)
{
    Information* const own = selfOf(bot);
    if (!isOnFoot(own) || !own->getMobile() || !leads(bot) || !MeshNavigator::serves() || !(tuning().Gear_active > 0.0f))
        return false;
    const double time = now();
    Mind& mind = minds[bot->getBotId()];
    if (mind.soldier != bot->getCurrentEquipment())
    {
        mind = Mind();
        mind.soldier = bot->getCurrentEquipment();
        mind.next = time + 6.0 + 6.0 * chance(bot->getBotId(), static_cast<unsigned int>(time), 97);
        mind.watchAt = time + 15.0;
    }
    if (mind.askedAt >= 0.0 && time >= mind.askedAt && time - mind.askedAt < 0.09)
    {
        if (mind.answer)
            task = mind.task;
        return mind.answer;                 // asked by everybody, several times a frame
    }
    mind.askedAt = time;
    mind.answer = false;
    if (!mind.charges.empty() && (time - mind.chargedAt > 300.0 || flat(mind.charges[0], standsAt(own)) > 260.0f))
        mind.charges.clear();               // he has left them behind
    if (!mind.charges.empty() && (!mind.has || mind.job.chore != ChoreSpring) && setsOff(aboutCharges(bot, own, mind, time), mind.reach))
    {
        begins(bot, own, mind, ChoreSpring, mind.weapon, time);
        mind.job.aim = above(mind.charges[0], 0.8f);
    }
    if (mind.has ? !goesOn(bot, own, mind, plan, given, time) : !chooses(bot, own, mind, plan, given, time))
        return false;
    const Job& job = mind.job;
    if (job.step == StepAsks)
        return false;                       // he goes on with what he is at until the way is known
    task = Task();
    task.id = job.task;
    task.kind = TaskWork;
    task.place = job.place;
    task.radius = 0.6f;
    task.look = job.aim;
    task.since = job.stepAt;
    task.until = job.stepAt + 120.0;
    mind.task = task;
    mind.answer = true;
    return true;
}

bool minesTheWayUp(BotMain* bot, const Vec3& stand, const Vec3& aim)
{
    Information* const own = selfOf(bot);
    const int weapon = isOnFoot(own) && tuning().Gear_active > 0.0f ? gearOf(own, WRMineAP) : -1;
    if (weapon < 0 || minesOf(bot->getBotId(), bot->getSide(), false) >= weaponOf(own, weapon)->getUse().mine.most || nearestMine(bot->getSide(), false, aim) < 4.0f)
        return false;
    const double time = now();
    Mind& mind = minds[bot->getBotId()];
    if (mind.soldier != bot->getCurrentEquipment())
    {
        mind = Mind();
        mind.soldier = bot->getCurrentEquipment();
    }
    if (mind.has)
        return false;
    begins(bot, own, mind, ChoreMineAP, weapon, time);
    const Where where = {stand, aim};
    mind.job.at.assign(1, where);
    mind.job.keep = aim;
    mind.job.stays = mind.job.nest = true;
    mind.askedAt = -1.0;
    goesTo(mind.job, time);
    return true;
}

bool hasGearJob(Bot* bot) { return mindOf(bot) != 0; }

bool isAtGear(Bot* bot)
{
    const Mind* const mind = mindOf(bot);
    return mind && mind->job.step == StepUses;
}

const char* gearDoing(Bot* bot)
{
    const Mind* const mind = mindOf(bot);
    return mind ? choreName(mind->job.chore) : 0;
}

bool springsTrap(Bot* bot)
{
    const Mind* const mind = mindOf(bot);
    return mind && mind->job.chore == ChoreSpring;
}

bool lookAtGear(Bot* bot, Vec3& at)
{
    const Mind* const mind = mindOf(bot);
    if (!mind)
        return false;
    at = mind->job.aim;
    return true;
}

int gearPosture(Bot* bot)
{
    const Mind* const mind = mindOf(bot);
    return !mind || mind->job.chore == ChoreSpring ? -1 : mind->job.posture;
}

int gearToHold(Bot* bot)
{
    const Mind* const mind = mindOf(bot);
    IPIArmament* const arms = mind ? armsOf(selfOf(bot)) : 0;
    return !arms || mind->job.step != StepUses || mind->job.weapon == arms->getActiveWeapon() ? -1 : mind->job.weapon;
}

void useGear(Bot* bot)
{
    Mind* const mind = mindOf(bot);
    Information* const own = selfOf(bot);
    IPIArmament* const arms = armsOf(own);
    io::PlayerInput* const input = bot->getInput();
    WeaponInfo* const tool = mind && arms && mind->job.step == StepUses && arms->getActiveWeapon() == mind->job.weapon ? weaponOf(own, mind->job.weapon) : 0;
    if (!tool || !input)
        return;
    Job& job = mind->job;
    const double time = now();
    const io::PlayerInputMap fire = static_cast<io::PlayerInputMap>(tool->getWeaponFire());
    if (job.chore == ChoreWatch)
    {
        const int zoom = tool->getWeaponZoom();
        if (isKey(zoom))
            input->setInput(static_cast<io::PlayerInputMap>(zoom), job.other.at(time, !tool->isZoomed(), 0.15, 0.7) ? 1.0f : 0.0f);
        return;
    }
    if (job.rounds < 0)
        job.rounds = roundsOf(tool);
    if (job.chore == ChoreMineAT || job.chore == ChoreMineAP)
    {
        input->setInput(fire, job.fire.at(time, time - job.stepAt > 0.9 && tool->isReadyToFire(), 0.25, 1.0) ? 1.0f : 0.0f);
        return;
    }
    // A charge, or what sets it off: which of the two he holds is its state (BBPC4), and the other key changes that.
    const io::PlayerInputMap other = static_cast<io::PlayerInputMap>(tool->getWeaponAltFire());
    const bool wants = job.chore == ChoreSpring, holds = tool->getWeaponState() == 1;
    const bool may = time - job.stepAt > (wants ? 0.15 : 0.7);
    if (wants && !holds && job.fire.count > 0 && !job.fired)
    {
        // Set off: the game has put the next charge into his hands already.
        job.fired = true;
        job.stepAt = time;
    }
    if (job.fired)
    {
        input->setInput(fire, 0.0f);
        input->setInput(other, 0.0f);
        return;
    }
    if (wants != holds)
    {
        input->setInput(fire, 0.0f);
        input->setInput(other, job.other.at(time, may, 0.2, 0.6) ? 1.0f : 0.0f);
        return;
    }
    input->setInput(other, 0.0f);
    const bool down = job.fire.at(time, may && !job.fired, 0.2, wants ? 0.35 : 0.8);
    input->setInput(fire, down ? 1.0f : 0.0f);
    if (wants && !job.fired && !down && job.fire.count > 0)
    {
        job.fired = true;
        job.stepAt = time;
    }
}

float seesFurther(Bot* bot, const Vec3& at)
{
    const Mind* const mind = mindOf(bot);
    if (!mind || mind->job.chore != ChoreWatch || mind->job.step != StepUses || gearToHold(bot) >= 0)
        return 1.0f;
    const Mat4* const camera = static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation());
    const float x = at.x - camera->m[12], z = at.z - camera->m[14], metres = std::sqrt(x * x + z * z);
    return metres > 1.0f && (x * camera->m[8] + z * camera->m[10]) / metres > 0.985f ? 2.6f : 0.4f;       // ten degrees to each side
}

float reachThrough(Bot* bot, float times)
{
    const float bare = bot->getPlayer()->getViewDistance();
    return std::max(1.0f, std::min(times, static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector)->furthestSight() / std::max(bare, 1.0f)));
}

float viewReach(Bot* bot)
{
    const Mind* const mind = mindOf(bot);
    return mind && mind->job.chore == ChoreWatch && mind->job.step == StepUses && gearToHold(bot) < 0 ? reachThrough(bot, 1.6f) : 1.0f;
}

void forgetGear()
{
    minds.clear();
    mines.clear();
}

void mineLies(unsigned int id, bool vehicles, const Vec3& at)
{
    const std::map<unsigned int, Mine>::iterator known = mines.find(id);
    if (known != mines.end())
    {
        known->second.at = at;
        return;
    }
    Mine mine = {vehicles, at, kNobody, 0, now()};
    // Whose it is nobody says: of the one who has just put one down there.
    for (std::map<unsigned int, Mind>::const_iterator it = minds.begin(); it != minds.end(); ++it)
        if (it->second.has && (it->second.job.chore == ChoreMineAT || it->second.job.chore == ChoreMineAP) && flat(it->second.job.aim, at) < 3.5f)
        {
            Bot* const bot = IBotManager::instance->getBotFromId(it->first);
            mine.bot = it->first;
            mine.side = bot ? bot->getSide() : 0;
        }
    mines[id] = mine;
}

void mineGone(unsigned int id)
{
    const std::map<unsigned int, Mine>::iterator known = mines.find(id);
    if (known == mines.end())
        return;
    if (known->second.bot != kNobody)
        say(LogBot, "bot %u: his %s at %.0f/%.0f is gone after %.0f s", known->second.bot, known->second.vehicles ? "mine" : "claymore", known->second.at.x,
            known->second.at.z, now() - known->second.time);
    mines.erase(known);
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
