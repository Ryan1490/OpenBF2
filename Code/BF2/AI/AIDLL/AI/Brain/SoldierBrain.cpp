// [CHOSEN, not recovered] docs/bot-brain.md

#include "SoldierBrain.h"

#include <algorithm>
#include <chrono>
#include <map>
#include <typeinfo>

#include "BrainBody.h"
#include "CommanderBrain.h"
#include "BrainLog.h"
#include "BrainSettings.h"
#include "CoverMap.h"
#include "CrewBrain.h"
#include "Detour.h"
#include "SquadBrain.h"
#include "WorkBrain.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/BotNavigation.h"
#include "../AIBot/SensedObject.h"
#include "../AIBot/SensingAgent.h"
#include "../AIBotActionPlan/BAPCombinerParallel.h"
#include "../AIBotActionPlan/BAPIWMoveTo.h"
#include "../AIBotBehaviour/BBAvoid.h"
#include "../AIBotBehaviour/BBBridgeRepair.h"
#include "../AIBotBehaviour/BBC4.h"
#include "../AIBotBehaviour/BBChange.h"
#include "../AIBotBehaviour/BBDefuseMines.h"
#include "../AIBotBehaviour/BBFire.h"
#include "../AIBotBehaviour/BBMedicAssist.h"
#include "../AIBotBehaviour/BBMoveTo.h"
#include "../AIBotBehaviour/BBRevive.h"
#include "../AIBotBehaviour/BBSuicide.h"
#include "../AIBotBehaviour/BBTakeCover.h"
#include "../AIBotBehaviour/BBTakeCoverInfantry.h"
#include "../AIBotBehaviourPattern/BBPFire.h"
#include "../AIBotBehaviourPattern/PlanGenerator.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/IPIControlInfo.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIPlanInterpreter/BAPContext.h"
#include "../AIPlanInterpreter/BotScriptDebugger.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../AIUtils/checkPointer.h"
#include "../Main/InformationManager.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../AIInterface/BFKnowledge/IWeapon.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

enum Act {
    ActNone, ActDive, ActEvade, ActRefuge, ActDuck, ActFire, ActCharge, ActGo, ActAssist, ActBoard, ActWatch, ActOriginal, ActWork,
    kActs
};

const char* actName(int act)
{
    static const char* const names[kActs] = {"none", "dive", "evade a grenade", "run for cover", "duck", "fire",
                                             "plant a charge", "go to place", "help", "board", "watch", "original", "work"};
    return act >= 0 && act < kActs ? names[act] : "?";
}

// What each original behaviour is for.
enum Skill { SkillOther, SkillFire, SkillAvoid, SkillCover, SkillMove, SkillBoard, SkillHelp, SkillTrap, SkillNever };

// What the fire plan of the moment would shoot at, and with what.
struct Prey
{
    unsigned int handle = kNobody;
    Vec3 place = {0.0f, 0.0f, 0.0f};        // where he last saw it, on the ground
    float away = 1000.0f, reach = 0.0f;     // metres; of the weapon
    bool soldier = true;
    bool steady = false;                    // a machine gun or a scope: better lying down
    bool byHand = false;                    // a knife or a charge: the plan takes him there
    bool charge = false;
    bool loaded = true, thrown = false;
    float force = 0.0f;                     // of the weapon against him
    float best = 0.0f;                      // metres from which the weapon is at its best, 0 = the mod does not say
    Posture likes = Standing;               // what it is best fired from, the same
    double seen = -1000.0, shot = -1000.0;  // when he last saw him, and when the weapon last fired
};

struct Refused { Vec3 at; double until; };

struct Mind
{
    unsigned int soldier = kNobody;         // a new one after each spawn
    bool ours = false;
    bool lent = false;                      // a gadget's plan runs: the body does as it says
    Act act = ActNone;
    int behaviour = -1;                     // the original one that does it, or -1 = our plan
    double next = 0.0, since = 0.0;

    std::vector<Contact> threats;
    Hidden hidden = {false, false, false};
    double looked = -1000.0;
    Pressure pressure;
    double diveFrom = 0.0, diveUntil = 0.0, divingSince = -1000.0, blastAt = -1000.0;

    Place place;                            // where he is to be
    bool hasPlace = false, arrived = false, refuge = false;
    int placeTask = -1;
    const char* placeWhy = "";
    double nextSearch = 0.0;
    float placeBest = 0.0f;                 // metres left: the least so far
    double placeBestAt = 0.0;
    double barrageAt = -1000.0;             // when shells last kept him from going on
    std::vector<Refused> refusedPlaces;     // those he found no way to
    bool wasHeld = false;                   // his legs asked for a posture of their own

    bool walks = false;                     // the legs go to `to`, whatever the hands do
    Vec3 to = {0.0f, 0.0f, 0.0f};
    Vec3 step = {0.0f, 0.0f, 0.0f};         // of a close fight
    double stepUntil = 0.0;
    unsigned int steps = 0;
    bool running = false;

    int pose = -1;                          // a Posture; -1 = as the plan asks
    double poseAt = -1000.0;
    Vec3 last = {0.0f, 0.0f, 0.0f};
    double stillSince = 0.0;

    double firstSaw = -1.0, lastSaw = -1000.0, fireSince = 0.0, duckUntil = 0.0, chargeUntil = 0.0;
    float sawAt = -1.0f;                    // metres to the nearest enemy soldier in sight
    unsigned int seen = kNobody;
    Prey prey;
    unsigned int hunter = kNobody;          // a tank that has him in a clear line
    float hunterAway = 1000.0f, answer = 0.0f;
    bool hunterAims = false;
    double waitUntil = 0.0, chargeNot = 0.0, fireNot = 0.0;
    unsigned int fireNotAt = kNobody;       // until then not at this one; kNobody = at no one further than 20 m
    double exposedSince = -1.0, shortened = -1000.0;
    bool judged = true;                     // how well his place hides him has been written down
    float wayDone = 0.0f, wayShown = 0.0f;  // metres on the way to it; in sight of someone he knows of
    Vec3 wayFrom = {0.0f, 0.0f, 0.0f};
    unsigned int vehicle = kNobody, vehicleNot = kNobody;       // the one he is going to; one that he did not get to
    float vehicleBest = 0.0f;               // metres to it: the least so far
    double vehicleBestAt = 0.0, vehicleNotUntil = 0.0;
    int refused = -1;                       // a behaviour that made no plan
    double refusedUntil = 0.0, fireAsked = 0.0;
};

std::map<unsigned int, Mind> minds;
double lastTime = 0.0, tidyAt = 0.0;

Skill skillOf(BotBehaviour* behaviour)
{
    // By class, not by object: the next map may put another one at the same address.
    static std::map<const std::type_info*, Skill> known;
    const std::type_info* const type = &typeid(*behaviour);
    const std::map<const std::type_info*, Skill>::const_iterator it = known.find(type);
    if (it != known.end())
        return it->second;
    Skill skill = SkillOther;
    if (dynamic_cast<BBFire*>(behaviour))
        skill = SkillFire;
    else if (dynamic_cast<BBAvoid*>(behaviour))
        skill = SkillAvoid;
    else if (dynamic_cast<BBTakeCover*>(behaviour) || dynamic_cast<BBTakeCoverInfantry*>(behaviour))
        skill = SkillCover;
    else if (dynamic_cast<BBMoveTo*>(behaviour))
        skill = SkillMove;
    else if (dynamic_cast<BBChange*>(behaviour))
        skill = SkillBoard;
    else if (dynamic_cast<BBC4*>(behaviour))
        skill = SkillTrap;
    else if (dynamic_cast<BBRevive*>(behaviour) || dynamic_cast<BBMedicAssist*>(behaviour)
             || dynamic_cast<BBBridgeRepair*>(behaviour) || dynamic_cast<BBDefuseMines*>(behaviour))
        skill = SkillHelp;
    else if (dynamic_cast<BBSuicide*>(behaviour))
        skill = SkillNever;
    known[type] = skill;
    return skill;
}

bool available(BotBehaviour* behaviour, Bot* bot)
{
    return behaviour && behaviour->getUrgency(bot) > 0.0f && behaviour->getPattern()
           && behaviour->getPattern()->isInitiated(bot);
}

bool isPlaced(const Task& task)
{
    return task.kind == TaskTravel || task.kind == TaskBound || task.kind == TaskCover || task.kind == TaskHold
           || task.kind == TaskCapture || task.kind == TaskWork;
}

Prey preyOf(BotMain* bot, Information* own, BotBehaviour* fire)
{
    Prey prey;
    BBPFire* const pattern = dynamic_cast<BBPFire*>(fire->getPattern());
    if (!pattern)
        return prey;
    prey.handle = pattern->targetOf(bot->getBotId());
    Information* const info = informationManager->getInformation(prey.handle);
    if (!info)
        return prey;
    if (isGone(info))
    {
        prey.handle = kNobody;              // the original would go on shooting at the wreck
        return prey;
    }
    const SensedObject* const sensed = bot->getSensedObjectFromHandle(prey.handle);
    prey.soldier = info->isOfType(ITSoldier);
    prey.place = sensed && sensed->m_lastSeenTime > 0.0
                     ? above(sensed->m_lastSeenPosition, prey.soldier ? -kOrigin : 0.0f) : standsAt(info);
    prey.away = flat(prey.place, standsAt(own));
    prey.seen = sensed ? sensed->m_lastSeenTime : -1000.0;
    IPIArmament* const armament = own->getArmament();
    const int index = pattern->weaponOf(bot->getBotId());
    WeaponInfo* const weapon = index < 0 || index >= static_cast<int>(armament->getWeapons().size())
                                   ? 0 : WeaponInfoManager::m_instance->getInformation(armament->getWeapon(index));
    if (!weapon)
        return prey;
    prey.reach = weapon->getMaxRange();
    prey.loaded = weapon->getWeapon()->getCurrentAmmo() != 0;
    prey.shot = weapon->getWeapon()->getTimeOfFiring();
    prey.force = info->getPhysical() ? static_cast<float>(weapon->getStrength(info->getPhysical()->getStrengthType())) : 0.0f;
    if (MeshNavigator::serves())
    {
        prey.best = bestRange(weapon->getMinRange(), prey.reach, weapon->getOptimalRangePercentage());
        const SoldierPose pose = weapon->getFiringPose();
        prey.likes = pose == SPLying ? Prone : pose == SPCrouching ? Crouching : Standing;
    }
    prey.charge = weapon->getWeaponType() == 4;
    prey.thrown = weapon->getIsThrown();
    prey.byHand = prey.charge || prey.reach < 10.0f;
    prey.steady = weapon->getWeaponType() == 0 && !weapon->getIsThrown()
                  && (weapon->getMaxAmmoInMag() >= 60 || prey.reach >= 130.0f);
    return prey;
}

// ---- looking around

void look(BotMain* bot, Information* own, Mind& mind, double time)
{
    const Tuning& t = tuning();
    const Vec3 at = standsAt(own);
    if (flat(at, mind.last) > 0.6f)
    {
        mind.last = at;
        mind.stillSince = time;
    }
    noteSeen(bot);
    contactsOf(bot, at, mind.threats, t.Danger_contactAge, t.Danger_range, 3);
    if (time - mind.looked > 0.4)
    {
        mind.looked = time;
        mind.hidden = hiddenAt(at, own->getAIObject(), mind.threats);
        const float step = flat(at, mind.wayFrom);
        mind.wayFrom = at;
        if (mind.hasPlace && step < 8.0f)
        {
            mind.wayDone += step;
            mind.wayShown += !mind.threats.empty() && !mind.hidden.standing ? step : 0.0f;
        }
        mind.hunter = kNobody;
        for (std::size_t i = 0; i < mind.threats.size() && mind.hunter == kNobody && !mind.hidden.crouched; ++i)
        {
            const Contact& threat = mind.threats[i];
            const float away = flat(threat.place, at);
            if (!threat.armoured || time - threat.time > 5.0 || away > t.Armour_range
                || !clearLine(eyesOf(threat), above(at, kKneeHead), objectOf(threat), own->getAIObject()))
                continue;
            mind.hunter = threat.handle;
            mind.hunterAway = away;
            mind.hunterAims = aimsAt(informationManager->getInformation(threat.handle), at, 45.0f);
            mind.answer = answerTo(own, 2);
            mind.waitUntil = time + t.Armour_wait * (0.6f + 0.8f * personalityOf(bot->getBotId()).patience);
        }
        if (!mind.judged && mind.hasPlace && mind.arrived)
        {
            mind.judged = true;
            const Spot& spot = mind.place.spot;
            say(LogBot, "bot %u: there (%s): should hide %s, hides %s; %d threats, %.1f m from the spot; walked %.0f m, expected "
                        "%.0f, in sight %.0f m, expected %.0f", bot->getBotId(),
                mind.placeWhy, spot.hidesCrouched ? "crouched" : spot.hidesProne ? "prone" : "nothing",
                mind.threats.empty() ? "from nobody" : mind.hidden.crouched ? "crouched" : mind.hidden.prone ? "prone" : "nothing",
                static_cast<int>(mind.threats.size()), flat(at, mind.place.at), mind.wayDone, spot.way, mind.wayShown,
                spot.way * spot.exposedWay);
        }
    }
    mind.sawAt = nearestSeen(bot, at, mind.seen);
    bool sees = mind.sawAt >= 0.0f;
    for (std::size_t i = 0; i < mind.threats.size() && !sees; ++i)
        sees = seesNow(bot, mind.threats[i].handle);
    if (sees)
    {
        if (time - mind.lastSaw > 8.0)
            mind.firstSaw = time;
        mind.lastSaw = time;
    }
}

// ---- places

void drop(Mind& mind, unsigned int bot)
{
    if (mind.hasPlace)
        freeCover(bot);
    mind.hasPlace = mind.arrived = mind.refuge = false;
    mind.placeTask = -1;
}

void take(Mind& mind, Information* own, int task, const char* why, double time)
{
    const float way = metresTo(standsAt(own), mind.place.at);
    mind.hasPlace = true;
    mind.refuge = false;
    mind.arrived = way < tuning().Cover_there;
    mind.placeTask = task;
    mind.placeWhy = why;
    mind.placeBest = way;
    mind.placeBestAt = time;
    mind.wayDone = mind.wayShown = 0.0f;
}

// He stays where he is, for this task.
void stay(Mind& mind, Information* own, int task, const char* why, double time)
{
    mind.place = Place();
    mind.place.at = standsAt(own);
    take(mind, own, task, why, time);
}

void goTo(Mind& mind, Information* own, int task, const Vec3& at, const char* why, double time)
{
    mind.place = Place();
    mind.place.at = at;
    take(mind, own, task, why, time);
}

// Metres from which the gun in his hands is at its best, 0 = any.
float gunRange(Information* own)
{
    const int active = own->getArmament()->getActiveWeapon();
    WeaponInfo* const held = active < 0 || active >= static_cast<int>(own->getArmament()->getWeapons().size())
                                 ? 0 : WeaponInfoManager::m_instance->getInformation(own->getArmament()->getWeapon(active));
    return held && held->getWeaponType() == 0 && !held->getIsThrown() && held->getMaxRange() > 25.0f
               ? bestRange(held->getMinRange(), held->getMaxRange(), held->getOptimalRangePercentage()) : 0.0f;
}

CoverQuery askFor(BotMain* bot, Information* own, const Mind& mind, float radius)
{
    CoverQuery query;
    query.bot = bot->getBotId();
    query.side = bot->getSide();
    query.own = own;
    query.threats = &mind.threats;
    query.radius = radius;
    query.best = MeshNavigator::serves() ? gunRange(own) : 0.0f;
    for (std::size_t i = 0; i < mind.refusedPlaces.size(); ++i)
        if (now() < mind.refusedPlaces[i].until)
            query.refused.push_back(mind.refusedPlaces[i].at);
    const Vec3 speed = own->getMobile()->getSpeed();
    query.going.x = speed.x;
    query.going.y = speed.z;
    return query;
}

bool isRefused(const Mind& mind, int side, const Vec3& at)
{
    for (std::size_t i = 0; i < mind.refusedPlaces.size(); ++i)
        if (now() < mind.refusedPlaces[i].until && flat(mind.refusedPlaces[i].at, at) < 2.5f)
            return true;
    return isForsaken(side, at);
}

void refuse(Mind& mind, double time)
{
    while (!mind.refusedPlaces.empty() && mind.refusedPlaces.front().until < time)
        mind.refusedPlaces.erase(mind.refusedPlaces.begin());
    const Refused refused = {mind.place.at, time + 30.0};
    mind.refusedPlaces.push_back(refused);
}

// Out of the water: where his squad goes, or the nearest place, or at least on.
bool seekBank(BotMain* bot, Information* own, const Mind& mind, const SquadPlan& plan, Vec3& to)
{
    const Vec3 at = standsAt(own);
    const int side = bot->getSide();
    FootNavigator feet(own);
    // Not a boat that passes, nor the bridge over his head.
    const auto dry = [&](const Vec3& place) { return isLand(place) && !isRefused(mind, side, place); };
    if (plan.hasObjective && plan.route.size() > 1)
    {
        const float along = routeProgress(plan.route, at), there = ashore(plan.route, along, 150.0f, dry);
        to = routeAt(plan.route, there < 0.0f ? along + 30.0f : there + 2.0f);
        // Where no mesh leads up the bank, settle() takes him to the water before it.
        if (feet.settle(at, to) && (there < 0.0f || dry(to)) && flat(at, to) > 2.0f)
            return true;
    }
    for (float away = 4.0f; away < 60.0f; away *= 1.5f)
        for (int i = 0; i < 12; ++i)
        {
            const float angle = 2.0f * kPi * i / 12.0f;
            Vec3 place = {at.x + std::cos(angle) * away, at.y + 1.0f, at.z + std::sin(angle) * away};
            place.y = feet.ground(place.x, place.z, place.y);
            if (dry(place) && feet.reaches(at, place))
            {
                to = place;
                return true;
            }
        }
    return false;
}

// Looks for the place a task asks for. True when that is settled, one way or another.
bool seek(BotMain* bot, Information* own, Mind& mind, const Task& task, const SquadPlan& plan, double time)
{
    const Tuning& t = tuning();
    const Vec3 at = standsAt(own);
    if (task.kind == TaskTravel || task.kind == TaskWork)
    {
        goTo(mind, own, task.id, task.place, task.kind == TaskWork ? "to his work" : "travel", time);
        return true;
    }
    // Nobody waits in the water, whatever the others do.
    const bool afloat = swims(own);
    Vec3 bank = at;
    if (afloat && (task.kind == TaskCover || mind.placeTask == task.id) && seekBank(bot, own, mind, plan, bank))
    {
        goTo(mind, own, task.id, bank, "out of the water", time);
        mind.nextSearch = time + 1.0;
        return true;
    }
    if (task.kind == TaskCover && (mind.threats.empty() || mind.hidden.crouched || mind.hidden.prone))
    {
        stay(mind, own, task.id, mind.threats.empty() ? "nothing to hide from" : "hidden already", time);
        return true;
    }
    if (time < mind.nextSearch || coverBusy())
        return false;
    mind.nextSearch = time + 0.5;

    CoverQuery query = askFor(bot, own, mind, t.Cover_searchRadius * 0.6f);
    query.watch = task.look;
    if (task.kind == TaskBound)
    {
        query.purpose = PurposeBound;
        query.route = &plan.route;
        query.from = routeProgress(plan.route, at);
        query.wanted = task.radius;
        query.anchors.push_back(routeAt(plan.route, query.from + task.radius * 0.55f));
        query.anchors.push_back(task.place);
        query.anchors.push_back(routeAt(plan.route, query.from + task.radius * 1.3f));
    }
    else if (task.kind == TaskCover)
    {
        query.purpose = PurposeFire;
        query.anchors.push_back(at);
    }
    else                                    // hold, capture
    {
        query.purpose = PurposeHold;
        query.bounded = true;
        query.inSpace = task.kind == TaskCapture && plan.flag;
        query.centre = query.inSpace ? plan.pole : plan.objective;
        query.within = task.radius;
        query.anchors.push_back(plan.objective);
        query.anchors.push_back(task.place);
        if (flat(at, plan.objective) < task.radius)
            query.anchors.push_back(at);
    }
    Place found;
    bool any = findCover(query, t.Cover_worst, found);
    if (!any && !mind.threats.empty())
    {
        Place further;
        query.radius = t.Cover_searchRadius;        // further away, then
        any = findCover(query, t.Cover_worst, further);
        if (further.score > found.score)
            found = further;
    }
    // Nothing that hides him: the place, and the way to it, where he shows himself least.
    const bool poor = !any && found.score > 0.02f && task.kind != TaskCover;
    if (any || poor)
    {
        mind.place = found;
        take(mind, own, task.id, poor ? "the least open way" : "cover", time);
        if (t.Log_every > 0.0f)
            say(LogBot, "bot %u: place for %s at %.0f/%.0f: %.0f m away, %.0f m gained, score %.2f, %s%s%s, %.0f%% of the way in sight",
                query.bot, taskName(task.kind), found.at.x, found.at.z, found.spot.way, found.spot.advance, found.score,
                found.spot.hidesCrouched ? "hides crouched" : found.spot.hidesProne ? "hides prone" : "open",
                found.spot.view ? ", sees" : "", found.spot.solid ? ", against something" : "",
                found.spot.exposedWay * 100.0f);
        return true;
    }
    // Nothing there: straight on, his side of the place, or where he is.
    FootNavigator feet(own);
    Vec3 point = task.place, centre = plan.objective;
    const bool open = task.kind == TaskBound || task.kind == TaskHold || task.kind == TaskCapture;
    if (open && isWet(point, kWades) && seekBank(bot, own, mind, plan, bank))
        goTo(mind, own, task.id, bank, "across the water, no cover found", time);
    else if (open && feet.settle(at, point))
        goTo(mind, own, task.id, point, task.kind == TaskBound ? "straight on, no cover found" : "its side, no cover found", time);
    else if (open && task.kind != TaskBound && feet.settle(at, centre))
        goTo(mind, own, task.id, centre, "the middle, no cover found", time);
    else
    {
        if (open)                           // come down by parachute on a roof, say
            bot->getBotNavigation()->noWayOut();
        stay(mind, own, task.id, "no cover found", time);
    }
    if (t.Log_every > 0.0f)
        say(LogBot, "bot %u: %s: %s", query.bot, taskName(task.kind), mind.placeWhy);
    return true;
}

// On the way to a bound that shows him more than it should: a nearer place that hides him, if there is one ahead.
void shorten(BotMain* bot, Information* own, Mind& mind, const Task& task, const SquadPlan& plan, double time)
{
    const Vec3 at = standsAt(own);
    const float left = flat(at, mind.place.at);
    if (left < 14.0f || mind.placeTask != task.id)
        return;
    CoverQuery query = askFor(bot, own, mind, 13.0f);
    query.anchors.push_back(at);
    if (task.kind == TaskBound)
    {
        query.purpose = PurposeBound;
        query.route = &plan.route;
        query.from = routeProgress(plan.route, at);
        query.wanted = 8.0f;
        query.anchors.push_back(routeAt(plan.route, query.from + 9.0f));
    }
    Place found;
    if (!findCover(query, tuning().Cover_worst, found) || !(found.spot.hidesCrouched || found.spot.hidesProne)
        || found.spot.way > left * 0.7f)
        return;
    const double best = mind.placeBestAt;
    mind.place = found;
    take(mind, own, task.id, "the nearest cover on the way", time);
    mind.placeBestAt = best;
    if (tuning().Log_every > 0.0f)
        say(LogBot, "bot %u: in their sight for too long: cover at %.0f/%.0f, %.0f m away instead of %.0f", query.bot,
            found.at.x, found.at.z, found.spot.way, left);
}

bool seekRefuge(BotMain* bot, Information* own, Mind& mind, double time)
{
    if (time < mind.nextSearch || coverBusy())
        return false;
    mind.nextSearch = time + (mind.hunter != kNobody ? 0.4 : 1.0);
    CoverQuery query = askFor(bot, own, mind, tuning().Cover_searchRadius * 0.8f);
    query.purpose = PurposeRefuge;
    query.anchors.push_back(standsAt(own));
    const bool hunted = mind.hunter != kNobody;
    Place found;
    bool any = !mind.threats.empty() && findCover(query, tuning().Cover_worst, found);
    if (!any && hunted)
    {
        query.radius = tuning().Cover_searchRadius * 1.8f;
        any = findCover(query, tuning().Cover_worst * 0.5f, found);
    }
    if (!any && hunted)
    {
        // Nothing to hide behind: away from it, off to one side.
        const Contact* tank = 0;
        for (std::size_t i = 0; i < mind.threats.size(); ++i)
            if (mind.threats[i].handle == mind.hunter)
                tank = &mind.threats[i];
        const Vec3 at = standsAt(own);
        const float away = tank ? std::max(flat(tank->place, at), 1.0f) : 1.0f;
        const float x = tank ? (at.x - tank->place.x) / away : 1.0f, z = tank ? (at.z - tank->place.z) / away : 0.0f;
        const float left = chance(query.bot, static_cast<unsigned int>(time), 43) < 0.5f ? -1.0f : 1.0f;
        FootNavigator feet(own);
        for (int i = 0; i < 2 && !any; ++i)
        {
            const float side = i == 0 ? left : -left;
            Vec3 to = {at.x + x * 14.0f - z * side * 20.0f, at.y, at.z + z * 14.0f + x * side * 20.0f};
            any = feet.settle(at, to) && flat(at, to) > 10.0f && !isWet(to, kWades);
            found = Place();
            found.at = to;
            found.spot.way = flat(at, to);
        }
    }
    if (!any)
        return false;
    mind.place = found;
    take(mind, own, mind.placeTask, "refuge", time);
    mind.refuge = true;
    if (tuning().Log_every > 0.0f)
        say(LogBot, "bot %u: cover at %.0f/%.0f, %.0f m away, score %.2f, %s%s", query.bot, found.at.x, found.at.z,
            found.spot.way, found.score,
            found.spot.hidesCrouched ? "hides crouched" : found.spot.hidesProne ? "hides prone" : "open, away from the tank",
            hunted ? ", from a tank" : "");
    return true;
}

// How the way to his place goes on.
void follow(BotMain* bot, Information* own, Mind& mind, const Task& task, double time)
{
    if (!mind.hasPlace || mind.arrived)
        return;
    const float left = metresTo(standsAt(own), mind.place.at);
    const BotNavigation& feet = *bot->getBotNavigation();
    const bool busy = !mind.walks || time - mind.barrageAt < 0.5;       // he shoots, he lies flat, he waits: no delay
    if (left < mind.placeBest - 0.5f || busy)
    {
        mind.placeBest = std::min(left, mind.placeBest);
        mind.placeBestAt = time;
    }
    const bool waits = feet.nearsCrossing() || feet.takesLeap();
    if (left < tuning().Cover_there || (left < 2.5f && !busy && !waits && time - mind.stillSince > 0.7))
    {
        mind.arrived = true;
        if (swims(own))
            refuse(mind, time);             // and he still swims: nobody gets out there
        mind.looked = -1000.0;              // what hides him here?
        mind.judged = false;
        if (mind.placeTask == task.id)
            report(bot, task.id, ReportDone, mind.placeWhy);
        return;
    }
    // A way round takes him further off at first: as long as he moves he gets somewhere.
    const double patience = waits ? 8.0 : 2.0;                          // he gets onto it, or somebody else is on it
    const bool shut = isShut(bot->getBotId());
    const bool stuck = time - mind.stillSince > patience && time - mind.placeBestAt > patience;
    if (!shut && !stuck && time - mind.placeBestAt < 8.0 + left * 0.15)
        return;
    say(LogBot, "bot %u: gives up the place %.0f/%.0f, %.0f m left: %s", bot->getBotId(), mind.place.at.x, mind.place.at.z,
        left, shut ? "no way there" : stuck ? "does not get on" : "gets no nearer");
    forsake(bot->getSide(), mind.place.at, bot->getBotId());
    refuse(mind, time);
    if (mind.placeTask == task.id)
        report(bot, task.id, ReportFailed, "no way");
    stay(mind, own, mind.placeTask, "stays where he got", time);
}

// ---- legs

// In a close fight he steps aside every second or so: hard to hit, and round the corner of what is in the way.
void stepAside(BotMain* bot, Information* own, Mind& mind, double time)
{
    const Vec3 at = standsAt(own);
    if (time < mind.stepUntil)
        return;
    ++mind.steps;
    const unsigned int id = bot->getBotId();
    const float away = std::max(mind.prey.away, 1.0f);
    const float x = (mind.prey.place.x - at.x) / away, z = (mind.prey.place.z - at.z) / away;
    const float left = chance(id, mind.steps, 31) < 0.5f ? -1.0f : 1.0f;
    const float metres = 1.6f + 2.2f * chance(id, mind.steps, 37);
    // Closer with what is no good from here.
    const float on = away < 7.0f ? -0.8f : mind.prey.best > 0.0f && away > mind.prey.best ? 1.5f : 1.2f * personalityOf(id).courage;
    FootNavigator feet(own);
    mind.step = at;
    for (int i = 0; i < 2; ++i)
    {
        const float side = i == 0 ? left : -left;
        const Vec3 to = {at.x - z * side * metres + x * on, at.y, at.z + x * side * metres + z * on};
        Vec3 end = at;
        feet.straight(at, to, end);
        if (flat(at, end) > 0.9f)
        {
            mind.step = end;
            break;
        }
    }
    mind.stepUntil = time + 0.5 + metres / 3.5 + 0.5 * chance(id, mind.steps, 41);
}

void setLegs(BotMain* bot, Information* own, Mind& mind, const Task& task, double time)
{
    const Tuning& t = tuning();
    const bool onWay = mind.hasPlace && !mind.arrived;
    mind.walks = false;
    if (mind.act == ActGo || mind.act == ActRefuge)
    {
        mind.walks = onWay;
        mind.to = mind.place.at;
    }
    else if (mind.act == ActFire && !mind.prey.byHand)
    {
        // On the way to somewhere he shoots as he walks; close by he does not stand still for it.
        if (onWay && task.kind != TaskCover && mind.prey.away < t.Fight_walking)
        {
            mind.walks = true;
            mind.to = mind.place.at;
        }
        else if (mind.prey.soldier && mind.prey.away < t.Fight_close && !mind.hidden.crouched)
        {
            stepAside(bot, own, mind, time);
            mind.walks = true;
            mind.to = mind.step;
        }
    }
}

// ---- posture

bool isShelled(const Mind& mind, double time)
{
    return time >= mind.diveFrom && time < mind.diveUntil && time - mind.divingSince < tuning().Dive_total;
}

// From `wanted` upwards, the first posture from which he has his target in a clear line.
int seeingPosture(Information* own, const Prey& prey, int wanted)
{
    const Vec3 at = standsAt(own);
    const Vec3 aim = above(prey.place, prey.soldier ? 0.9f : 1.5f);
    Information* const info = informationManager->getInformation(prey.handle);
    IAIObject* const him = info ? info->getAIObject() : 0;
    if (wanted == Prone && clearLine(above(at, kFlatEyes), aim, own->getAIObject(), him))
        return Prone;
    if (wanted != Standing && clearLine(above(at, kKneeEyes), aim, own->getAIObject(), him))
        return Crouching;
    return Standing;
}

void choosePosture(BotMain* bot, Information* own, Mind& mind, float pressure, double time)
{
    if (swims(own))
    {
        mind.pose = -1;
        mind.wasHeld = false;
        return;
    }
    const Tuning& t = tuning();
    PostureRules rules;
    rules.dangerRange = t.Posture_dangerRange;
    rules.crouchFrom = t.Posture_crouchFrom;
    rules.lieFrom = t.Posture_lieFrom;
    rules.sneakMetres = t.Posture_sneakMetres;
    rules.watchCrouchAfter = t.Posture_watchCrouchAfter;
    const Vec3 at = standsAt(own);
    PostureInput in;
    in.threat = mind.threats.empty() ? -1.0f : flat(mind.threats[0].place, at);
    in.hiddenStanding = mind.hidden.standing;
    in.hiddenCrouched = mind.hidden.crouched;
    in.hiddenProne = mind.hidden.prone;
    in.pressure = pressure;
    in.still = static_cast<float>(time - mind.stillSince);
    in.moving = mind.walks && time - mind.barrageAt > 0.5;
    in.toGo = mind.hasPlace ? flat(at, mind.place.at) : 0.0f;
    in.hiding = mind.act == ActDuck || (mind.act == ActWatch && !mind.threats.empty() && pressure > 0.3f);
    for (std::size_t i = 0; i < mind.threats.size(); ++i)
        in.armour = in.armour || mind.threats[i].armoured;
    int wanted = -1;                        // as the plan asks
    const bool shelled = isShelled(mind, time) && mind.hunter == kNobody;
    if (mind.act == ActDive || (shelled && mind.act == ActFire && !mind.prey.byHand))
        wanted = Prone;
    else if (mind.act == ActCharge || (mind.act == ActFire && mind.prey.byHand))
        wanted = -1;
    else if (mind.act == ActFire && mind.walks)
        wanted = Standing;
    else if (mind.act == ActFire)
    {
        // Nobody lies down for a few shots on his way.
        const float still = mind.hasPlace && !mind.arrived ? 0.0f : in.still;
        wanted = seeingPosture(own, mind.prey, firingPosture(mind.prey.away, mind.hidden.crouched, mind.prey.steady, in.armour, still,
                                                             firedFrom(rules, mind.prey.likes)));
    }
    else if (mind.act == ActGo || mind.act == ActRefuge || mind.act == ActDuck || mind.act == ActWatch)
        wanted = posture(in, rules);
    // Nobody changes posture twice a second; into the dirt at once.
    const bool atOnce = mind.act == ActDive || shelled || (mind.walks && wanted == Standing);
    if (wanted != mind.pose && (atOnce || time - mind.poseAt > 0.9))
    {
        mind.pose = wanted;
        mind.poseAt = time;
    }
    // What holds him comes before any plan, also one of the original; and he has to get up again after it.
    const bool held = poseForWay(bot->getBotId()) >= 0;
    if (mind.pose >= 0 || held || mind.wasHeld)
        bot->requestSoldierPose(SPStanding, atOnce || held);        // poseFor turns it into his own
    mind.wasHeld = held;
}

// ---- options

struct Choices
{
    std::vector<Option> options;
    std::vector<int> behaviours;            // for each option: the original behaviour, or -1
    std::vector<const char*> why;
    void add(Act act, Level level, float score, const char* reason, int behaviour = -1)
    {
        const Option option = {act, level, clamp01(score)};
        options.push_back(option);
        behaviours.push_back(behaviour);
        why.push_back(reason);
    }
};

// Whether the vehicle he could board is worth the walk.
float boarding(BotMain* bot, Information* own, const Mind& mind, BotBehaviour* board, const SquadPlan& plan, float pressure,
               double time)
{
    const unsigned int handle = board->targetOf(bot->getBotId());
    Information* const vehicle = informationManager->getInformation(handle);
    if (!vehicle || (handle == mind.vehicleNot && time < mind.vehicleNotUntil) || keepsOff(bot, vehicle))
        return 0.0f;
    const float away = flat(vehicle->getPosition(), standsAt(own));
    const float threat = mind.threats.empty() ? 1000.0f : flat(mind.threats[0].place, standsAt(own));
    if (!mayBoard(away, pressure, mind.sawAt, threat, mind.act == ActBoard))
        return 0.0f;
    // A gun that stands there is for whoever stays, or for one beside it with an enemy about; against aircraft, for anyone.
    Information* const whole = vehicle->isPrimary() ? vehicle : informationManager->getInformation(vehicle->getPrimaryObject(bot->getSide()));
    if (crewsServe() && whole && !whole->getMobile() && !(vehicle->getArmament() && vehicle->getArmament()->isAntiAircraft() == 1)
        && (plan.mode == SquadHold ? away > 25.0f : away > 10.0f || mind.threats.empty()))
        return 0.0f;
    const float left = plan.hasObjective ? plan.length - routeProgress(plan.route, standsAt(own)) : 200.0f;
    const float furthest = std::max(std::min(left * 0.6f, tuning().Board_furthest), 12.0f);
    return 0.88f * curve(away, furthest * 1.4f, furthest);
}

void weigh(BotMain* bot, Information* own, Mind& mind, const Task& task, const SquadPlan& plan, float pressure,
           BotBehaviour* const* behaviours, int count, double time, Choices& choices)
{
    const Tuning& t = tuning();
    const Personality& person = personalityOf(bot->getBotId());
    const bool contact = !mind.threats.empty();

    int fire = -1, avoid = -1, help = -1, board = -1, trap = -1, best = -1;
    float fireUrgency = 0.0f, helpUrgency = 0.0f, bestUrgency = 0.0f;
    for (int i = 0; i < count; ++i)
    {
        if (!behaviours[i] || (i == mind.refused && time < mind.refusedUntil))
            continue;
        const Skill skill = skillOf(behaviours[i]);
        // Someone new in sight: the original looks for a target once a second, he does not wait for that.
        if (skill == SkillFire && mind.sawAt >= 0.0f && time > mind.fireAsked + 0.35
            && (!available(behaviours[i], bot)
                || !seesNow(bot, static_cast<BBPFire*>(behaviours[i]->getPattern())->targetOf(bot->getBotId()))))
        {
            mind.fireAsked = time;
            behaviours[i]->calculateUrgency(bot, true, 1.0f);
        }
        // A seat was promised to him: nor does he for that.
        if (skill == SkillBoard && task.kind == TaskBoard && (!available(behaviours[i], bot) || behaviours[i]->targetOf(bot->getBotId()) != task.object))
            behaviours[i]->calculateUrgency(bot, true, 1.0f);
        if (!available(behaviours[i], bot))
            continue;
        const float urgency = behaviours[i]->getUrgency(bot);
        if (skill == SkillFire && urgency > fireUrgency)
        {
            fire = i;
            fireUrgency = urgency;
        }
        if (skill == SkillAvoid)
            avoid = i;
        if (skill == SkillBoard)
            board = i;
        if (skill == SkillTrap)
            trap = i;
        if (skill == SkillHelp && urgency > helpUrgency)
        {
            help = i;
            helpUrgency = urgency;
        }
        if ((skill == SkillMove || skill == SkillOther) && urgency > bestUrgency)
        {
            best = i;
            bestUrgency = urgency;
        }
    }
    mind.prey = fire >= 0 ? preyOf(bot, own, behaviours[fire]) : Prey();
    const Prey& prey = mind.prey;

    const float nerve = 0.25f + 0.45f * person.courage;
    const bool low = mind.hidden.crouched || mind.hidden.prone;
    const bool exposed = contact && !low;
    const bool fighting = mind.act == ActFire;
    const bool reacted = mind.firstSaw >= 0.0
                         && (time - mind.firstSaw >= difficultyOf(bot->getSide()).reaction || pressure > 0.1f);
    const bool canFire = fire >= 0 && reacted && prey.handle != kNobody && !prey.charge
                         && time - prey.seen < (fighting ? t.Fight_lostAfter : 1.2f)
                         && (prey.byHand || prey.away < prey.reach * 1.05f)
                         && (time > mind.fireNot || prey.away < (mind.fireNotAt == kNobody ? t.Fight_walking : 20.0f)
                             || (mind.fireNotAt != kNobody && mind.fireNotAt != prey.handle));
    const bool plants = fire >= 0 && prey.charge && brain::plants(bot, informationManager->getInformation(prey.handle));
    const bool hunted = mind.hunter != kNobody;
    // A launcher that is loaded: worth a shot, best from behind something or when the tank looks elsewhere.
    const bool strikes = canFire && !prey.soldier && prey.loaded && prey.force >= t.Armour_answer;
    const bool onWay = mind.hasPlace && !mind.arrived;
    const bool going = onWay && !mind.refuge && mind.placeTask == task.id;

    // Survive. Flat on the ground he shoots back when he sees someone; a grenade makes him get up and run.
    Vec3 grenade = {0.0f, 0.0f, 0.0f};
    double left = 0.0;
    const bool fleeing = avoid >= 0 && bot->getBotNavigation()->getGrenadeWarning(grenade, left);
    if (fleeing)
        choices.add(ActEvade, LevelSurvive, 1.0f, "a grenade", avoid);
    if (plants)
        choices.add(ActCharge, hunted || bot->isC4Placed() ? LevelSurvive : LevelTask, 0.95f, "a charge for a vehicle", fire);
    if (hunted && !fleeing)
    {
        // A tank has him: out of its sight at a run. Nobody lies down or stands there for it.
        const bool soon = going && mind.place.spot.hidesCrouched && flat(mind.place.at, standsAt(own)) < 22.0f;
        const float run = strikes && (low || !mind.hunterAims || mind.hunterAway > 45.0f) ? 0.8f : 0.94f;
        if (strikes)
            choices.add(ActFire, LevelSurvive, 0.87f, "a launcher for the tank", fire);
        if (soon)
            choices.add(ActGo, LevelSurvive, run, "a tank has him in its sights, cover is near");
        else
            choices.add(ActRefuge, LevelSurvive, run, "a tank has him in its sights");
    }
    const bool shelled = isShelled(mind, time) && !fleeing && !hunted;
    if (shelled && !canFire)
        choices.add(ActDive, LevelSurvive, 0.97f, "a shell burst close by");
    if (shelled && canFire)
        choices.add(ActFire, LevelSurvive, 0.97f, "shelled, an enemy in sight", fire);
    if (canFire && mind.sawAt >= 0.0f && mind.sawAt < t.Danger_selfDefence)
        choices.add(ActFire, LevelSurvive, 0.9f, "an enemy is close", fire);
    if (onWay && mind.refuge)
        choices.add(ActRefuge, LevelSurvive, 0.8f, "on his way to cover");
    else if (exposed && !going)
        // Whoever turns his back on a man who sees him gets shot: then only under heavy fire.
        choices.add(ActRefuge, LevelSurvive, curve(pressure, canFire ? nerve + 0.25f : nerve, canFire ? 1.1f : 0.95f),
                    "under fire in the open");
    if (exposed && going && pressure > nerve + 0.25f && flat(mind.place.at, standsAt(own)) > 12.0f)
        choices.add(ActRefuge, LevelSurvive, curve(pressure, nerve, 0.95f), "under fire on the way, the place is far");
    if (low && pressure > nerve + 0.3f)
        choices.add(ActDuck, LevelSurvive, pressure, "too much fire");
    else if (exposed && !going && pressure > nerve + 0.15f
             && flat(mind.threats[0].place, standsAt(own)) > t.Posture_lieFrom)
        choices.add(ActDive, LevelSurvive, pressure * 0.7f, "under fire, nothing to hide behind");

    // The task.
    if (time < mind.duckUntil && low)
        choices.add(ActDuck, LevelTask, 0.74f, "between two bursts");
    if (time < mind.waitUntil && low && !hunted)
        choices.add(strikes ? ActFire : ActDuck, LevelTask, 0.85f, strikes ? "a launcher for the tank" : "a tank is about",
                    strikes ? fire : -1);
    // On his way: a few shots at whoever shows himself, unless he is under heavy fire, then on.
    const bool stops = canFire && going && prey.away < stopsWithin(t.Fight_stop, prey.soldier ? prey.best : 0.0f) && pressure < nerve + 0.2f;
    if (canFire)
        choices.add(ActFire, LevelTask, stops ? 0.86f : 0.68f + 0.04f * person.drive,
                    stops ? "a few shots on the way" : "an enemy in sight", fire);
    if (board >= 0 && task.kind == TaskBoard)
        choices.add(ActBoard, LevelTask, 0.9f, "his seat", board);
    else if (board >= 0)
        choices.add(ActBoard, LevelTask, boarding(bot, own, mind, behaviours[board], plan, pressure, time), "a vehicle", board);
    if (isPlaced(task))
    {
        if (going)
            choices.add(ActGo, LevelTask,
                        (task.kind == TaskBound || task.kind == TaskTravel ? 0.8f : exposed ? 0.78f : 0.6f)
                            * (0.9f + 0.1f * person.discipline),
                        mind.placeWhy);
        if (task.kind == TaskWork && isAtWork(bot) && !going)
            choices.add(ActWork, LevelTask, 0.9f, "his work");
        choices.add(ActWatch, LevelTask, 0.35f, taskName(task.kind));
    }
    else if (best >= 0)
        choices.add(ActOriginal, LevelTask, 0.45f, "no task", best);
    if (help >= 0 && pressure < 0.35f && (mind.sawAt < 0.0f || mind.sawAt > 35.0f))
        choices.add(ActAssist, LevelTask, going ? 0.82f : 0.66f, "someone needs him", help);
    if (trap >= 0 && task.kind == TaskHold && !contact)
        choices.add(ActAssist, LevelTask, 0.5f, "a trap for whoever comes", trap);
    choices.add(ActWatch, LevelRest, 0.3f, "nothing to do");
    // No weapon in the water and no cover, and nobody stays there: only what takes him on.
    for (std::size_t i = 0; swims(own) && i < choices.options.size(); ++i)
    {
        const int act = choices.options[i].action;
        if (act != ActGo && act != ActRefuge && act != ActBoard && act != ActOriginal && choices.options[i].level != LevelRest)
            choices.options[i].score = 0.0f;
    }
    // A poor judge takes the second best at times. To save his skin he needs no judgement.
    const float doubt = (1.0f - difficultyOf(bot->getSide()).judgement) * 0.3f;
    for (std::size_t i = 0; i < choices.options.size(); ++i)
        if (choices.options[i].level != LevelSurvive)
            choices.options[i].score *= 1.0f - doubt * chance(bot->getBotId(), choices.options[i].action,
                                                              static_cast<unsigned int>(time / 5.0));
}

void change(BotMain* bot, Mind& mind, const Option& option, int behaviour, const char* why, float pressure,
            const Task& task, double time)
{
    const Act act = static_cast<Act>(option.action);
    if (tuning().Log_every > 0.0f && (act != mind.act || behaviour != mind.behaviour))
    {
        char with[24] = "";
        if (behaviour >= 0)
            std::snprintf(with, sizeof(with), " (behaviour %d)", behaviour);
        say(LogBot, "bot %u: %s -> %s%s [%s %.2f] %s; task %s, %d threats, nearest %.0f m, pressure %.2f, %s",
            bot->getBotId(), actName(mind.act), actName(act), with, levelName(option.level), option.score, why,
            taskName(task.kind), static_cast<int>(mind.threats.size()),
            mind.threats.empty() ? -1.0f : flat(mind.threats[0].place, mind.last), pressure,
            mind.threats.empty() ? "calm" : mind.hidden.crouched ? "in cover" : mind.hidden.prone ? "in low cover" : "in the open");
    }
    if (act == ActFire && mind.act != ActFire)
        mind.fireSince = time;
    if (act == ActCharge && mind.act != ActCharge)
        mind.chargeUntil = time + 18.0;
    if (act != ActCharge && mind.act == ActCharge)
        mind.chargeNot = time + 12.0;
    if (act != mind.act)
        mind.since = time;
    mind.act = act;
    mind.behaviour = behaviour;
}

// Seconds he may get no nearer to a vehicle before he gives it up. The way round a building leads away from it at first, the further
// the longer: while he walks and it stands there, he is on his way.
double patienceOf(BotMain* bot, const Mind& mind, Information* vehicle, double time)
{
    if (!crewsServe() || time - mind.stillSince >= 3.0)
        return 6.0;
    const bool stands = !vehicle->getMobile() || vehicle->getMobile()->getSpeedMagnitude() < 2.0f;
    return hasSeat(bot) ? 30.0 : stands ? std::min(6.0 + mind.vehicleBest / 3.0, 30.0) : 6.0;
}

// On his way to a vehicle and no nearer for a while: it stands where he cannot go, or nobody lets him in.
void followVehicle(BotMain* bot, Information* own, Mind& mind, BotBehaviour* const* behaviours, double time)
{
    const unsigned int handle = mind.act == ActBoard ? behaviours[mind.behaviour]->targetOf(bot->getBotId()) : kNobody;
    Information* const vehicle = handle == kNobody ? 0 : informationManager->getInformation(handle);
    const float away = vehicle ? flat(vehicle->getPosition(), standsAt(own)) : 0.0f;
    if (handle != mind.vehicle || away < mind.vehicleBest - 1.0f)
    {
        if (vehicle && handle != mind.vehicle && tuning().Log_every > 0.0f)
            say(LogBot, "bot %u: goes to %s, %.0f m away", bot->getBotId(), vehicle->getName().c_str(), away);
        if (vehicle && handle != mind.vehicle)
            setsOutFor(bot, handle, time + std::min(4.0f + away / 2.0f, 40.0f));
        mind.vehicle = handle;
        mind.vehicleBest = away;
        mind.vehicleBestAt = time;
    }
    else if (vehicle && (time - mind.vehicleBestAt > patienceOf(bot, mind, vehicle, time) || isShut(bot->getBotId())))
    {
        mind.vehicleNot = handle;
        mind.vehicleNotUntil = time + 30.0;
        mind.vehicle = kNobody;
        say(LogBot, "bot %u: gives up the vehicle %s, %.0f m away: %s", bot->getBotId(), vehicle->getName().c_str(), away,
            isShut(bot->getBotId()) ? "no way there" : "gets no nearer");
        missesSeat(bot, "does not get to it");
        setsOutFor(bot, kNobody, 0.0);
    }
}

// For BotStats.log: an enemy soldier in sight, and what kept him from shooting.
void noteHeld(int side, const Mind& mind, const Choices& choices, double time)
{
    if (mind.sawAt < 0.0f)
        return;
    HeldStats& held = heldStats(side);
    ++held.all;
    if (mind.act == ActFire || mind.act == ActCharge)
    {
        ++held.why[HeldNot];
        return;
    }
    for (std::size_t i = 0; i < choices.options.size(); ++i)
        if (choices.options[i].action == ActFire || choices.options[i].action == ActCharge)
        {
            ++held.why[HeldOther];          // he could, and did something else
            ++held.instead[mind.act];
            return;
        }
    const Prey& prey = mind.prey;
    const bool reacted = mind.firstSaw >= 0.0 && time - mind.firstSaw >= difficultyOf(side).reaction;
    ++held.why[prey.handle == kNobody ? HeldNoTarget : !reacted ? HeldReaction : time - prey.seen >= 1.2 ? HeldSight
               : prey.away >= prey.reach * 1.05f ? HeldRange : HeldPause];
}

} // namespace

bool leads(Bot* bot)
{
    const int side = static_cast<int>(tuning().Arbiter_side);
    return advanced(LayerBot) && tuning().Arbiter_active > 0.0f && (side == 0 || side == bot->getSide());
}

bool controls(BotMain* bot) { return leads(bot) && isFree(bot, selfOf(bot)); }

namespace {

// Microseconds spent deciding, for BotStats.log.
struct Stopwatch
{
    std::chrono::steady_clock::time_point began = std::chrono::steady_clock::now();
    ~Stopwatch()
    {
        const double spent = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - began).count();
        ThinkStats& stats = thinkStats();
        const double time = now();
        if (time != stats.frame)
        {
            stats.worst = std::max(stats.worst, stats.ofFrame);
            stats.frame = time;
            stats.ofFrame = 0.0;
        }
        stats.ofFrame += spent;
        stats.microseconds += spent;
    }
};

} // namespace

HeldStats& heldStats(int side)
{
    static HeldStats stats[3];
    return stats[side < 0 || side > 2 ? 0 : side];
}

ThinkStats& thinkStats()
{
    static ThinkStats stats;
    return stats;
}

Verdict decide(BotMain* bot, BotScript* plan, BotBehaviour* const* behaviours, int count, int& behaviour)
{
    const Stopwatch watch;
    restLegs(bot);
    const double time = now();
    const unsigned int id = bot->getBotId();
    behaviour = -1;
    if (!advanced(LayerBot))
        return VerdictLegacy;
    thinkCrews();
    if (time < lastTime - 1.0)
    {
        minds.clear();                      // the next map
        forgetCover();
        forgetDetours();
        forgetWorld();
        forgetSquads();
    }
    lastTime = time;
    if (time > tidyAt || time < tidyAt - 2.0)
    {
        tidyAt = time + 0.5;
        tidyWorld();
    }
    Mind& mind = minds[id];
    if (!controls(bot))
    {
        if (mind.ours)
        {
            freeCover(id);
            mind = Mind();
        }
        return VerdictLegacy;
    }
    Information* const own = selfOf(bot);
    if (mind.soldier != bot->getCurrentEquipment())
    {
        freeCover(id);
        mind = Mind();
        mind.soldier = bot->getCurrentEquipment();
        mind.last = standsAt(own);
        mind.stillSince = time;
    }
    mind.ours = true;

    // Who has come to the edge of a roof jumps (docs/navmesh.md): that takes him out of their sight sooner than any cover up there.
    const bool ours = plan && static_cast<BAPStatement*>(plan)->getPatternId() == kPattern;
    if ((time < mind.next || bot->getBotNavigation()->takesLeap()) && mind.act != ActNone)
    {
        behaviour = mind.behaviour;
        return mind.behaviour >= 0 ? VerdictBehaviour : ours ? VerdictKeep : VerdictNew;
    }
    const Tuning& t = tuning();
    mind.next = time + t.Arbiter_interval;

    look(bot, own, mind, time);
    const float pressure = mind.pressure.at(time, t.Danger_halfLife);
    const SquadPlan& squad = squadPlan(bot, own);
    const Task task = taskOf(bot);
    const bool placed = isPlaced(task);

    follow(bot, own, mind, task, time);
    const bool low = mind.hidden.crouched || mind.hidden.prone;
    if (mind.refuge && mind.arrived && (!low || (pressure < 0.2f && time > mind.waitUntil)))
    {
        mind.refuge = false;                // it is over, or it hides nobody: back to the task, or to another one
        mind.placeTask = -1;
    }
    if (!placed && mind.hasPlace && !mind.refuge)
        drop(mind, id);
    if (placed && !mind.refuge)
    {
        // A new task; or the threat has moved, and this place hides him no more.
        const bool shown = mind.arrived && task.kind != TaskBound && task.kind != TaskTravel && !mind.threats.empty()
                           && !mind.hidden.crouched && !mind.hidden.prone && mind.act != ActFire
                           && time > mind.nextSearch + t.Cover_pause;
        const bool floats = swims(own) && (!mind.hasPlace || mind.arrived) && time > mind.nextSearch;
        if ((mind.placeTask != task.id || shown || floats) && seek(bot, own, mind, task, squad, time) && mind.arrived)
            report(bot, task.id, ReportDone, mind.placeWhy);
    }

    // Longer in their sight than he meant to be: the nearest cover on his way will do.
    if (mind.threats.empty() || low || !mind.walks)
        mind.exposedSince = -1.0;
    else if (mind.exposedSince < 0.0)
        mind.exposedSince = time;
    if (mind.exposedSince >= 0.0 && time - mind.exposedSince > t.Cover_patience && time - mind.shortened > 2.0
        && mind.act == ActGo && mind.hasPlace && !mind.arrived && !coverBusy())
    {
        mind.shortened = time;
        shorten(bot, own, mind, task, squad, time);
    }

    Choices choices;
    weigh(bot, own, mind, task, squad, pressure, behaviours, count, time, choices);
    int chosen = pick(choices.options, mind.act, t.Arbiter_inertia, t.Arbiter_floor);
    if (chosen >= 0 && choices.options[chosen].action == ActRefuge && !mind.refuge && !seekRefuge(bot, own, mind, time))
    {
        choices.options[chosen].score = 0.0f;       // no cover in reach: what comes next
        chosen = pick(choices.options, mind.act, t.Arbiter_inertia, t.Arbiter_floor);
    }
    if (chosen < 0)
        return VerdictLegacy;
    change(bot, mind, choices.options[chosen], choices.behaviours[chosen], choices.why[chosen], pressure, task, time);
    noteHeld(bot->getSide(), mind, choices, time);
    followVehicle(bot, own, mind, behaviours, time);

    // Short exposures: up to shoot, then down again. A launcher takes longer.
    const Personality& person = personalityOf(id);
    if (mind.act == ActFire && (mind.hidden.crouched || mind.hidden.prone) && pressure > 0.1f
        && time - mind.fireSince > t.Fight_expose * (0.7f + 0.6f * person.courage) * (mind.prey.soldier ? 1.0f : 2.2f))
    {
        mind.duckUntil = time + t.Fight_duck * (0.6f + 0.8f * person.patience + 0.8f * pressure);
        mind.fireSince = time;
    }
    // Aiming at someone and no shot: something is in the way, or he is too far. Not for long.
    if (mind.act == ActFire && !mind.prey.byHand && mind.prey.loaded
        && time - std::max(mind.since, mind.prey.shot) > t.Fight_noShot * (mind.prey.thrown ? 2.0f : mind.prey.soldier ? 1.0f : 2.5f))
    {
        mind.fireNot = time + 4.0;
        mind.fireNotAt = mind.prey.handle;
        const int active = own->getArmament()->getActiveWeapon();
        WeaponInfo* const held = active < 0 ? 0 : WeaponInfoManager::m_instance->getInformation(own->getArmament()->getWeapon(active));
        Information* const him = informationManager->getInformation(mind.prey.handle);
        const int stands = own->getSoldierPose();
        const float eyes = stands == SPLying ? kFlatEyes : stands == SPCrouching ? kKneeEyes : kEyes;
        say(LogBot, "bot %u: aims at %s %.0f m away and gets no shot: holds %s, %d left, %s; seen %.1f s ago, %s", id,
            mind.prey.soldier ? "a man" : "a vehicle", mind.prey.away, held ? held->getName().c_str() : "nothing",
            held ? held->getWeapon()->getCurrentAmmo() : 0, held && held->getWeapon()->isReadyToFire() ? "ready" : "not ready",
            time - mind.prey.seen,
            him && clearLine(above(mind.last, eyes), above(standsAt(him), mind.prey.soldier ? 0.9f : 1.5f), own->getAIObject(),
                             him->getAIObject()) ? "a clear line" : "no clear line");
    }
    // In the open, on his way somewhere: no longer than a few shots.
    if (mind.act == ActFire && !mind.prey.byHand && mind.hasPlace && !mind.arrived && !mind.threats.empty()
        && !mind.hidden.crouched && !mind.hidden.prone && mind.prey.away >= t.Fight_walking
        && time - mind.fireSince > t.Fight_burst * (0.7f + 0.6f * person.courage) * (mind.prey.soldier ? 1.0f : 2.2f))
    {
        mind.fireNot = time + 1.5 + 2.0 * person.patience;
        mind.fireNotAt = kNobody;
        mind.fireSince = time;
    }
    setLegs(bot, own, mind, task, time);
    choosePosture(bot, own, mind, pressure, time);
    if (static_cast<int>(t.Log_follow) == static_cast<int>(id) || t.Log_follow >= 1000.0f)
        say(LogBot, "follow %u: %s at %.1f/%.1f/%.1f, posture %d asked %d, %s%s%.1f m left, %.2f m/s, plan %d, pressure %.2f, hides %d%d%d, "
                    "to %.1f/%.1f, %s: %s",
            id, actName(mind.act), mind.last.x, mind.last.y, mind.last.z, own->getSoldierPose(), mind.pose,
            mind.walks ? "walks, " : "", mind.running ? "running, " : "",
            mind.hasPlace ? flat(standsAt(own), mind.place.at) : 0.0f,
            own->getMobile() ? static_cast<float>(own->getMobile()->getSpeedMagnitude()) : 0.0f, ours ? 1 : 0, pressure,
            mind.hidden.standing ? 1 : 0, mind.hidden.crouched ? 1 : 0, mind.hidden.prone ? 1 : 0, mind.to.x, mind.to.z,
            taskName(task.kind), !mind.hasPlace ? "no place" : mind.arrived ? "there" : mind.placeWhy);

    behaviour = mind.behaviour;
    return behaviour >= 0 ? VerdictBehaviour : ours ? VerdictKeep : VerdictNew;
}

// One plan for everything he does by himself: legs and eyes ask every frame.
BotScript* build(BotMain* bot)
{
    Information* const own = selfOf(bot);
    if (!own || !own->getMobile() || !own->getControlInfo())
        return 0;
    if (bot->getDebugger())
        static_cast<BotScriptDebugger*>(bot->getDebugger())->clear();
    bot->getScriptContext()->clear();
    BAPCombinerParallel* const block = checkPointer(new BAPCombinerParallel(kPattern, true, -1, true));
    block->addStatement(walkAsTold(bot, kPattern));
    block->addStatement(keepGun(kPattern));
    block->addStatement(useTools(kPattern));
    return checkPointer(new BAPIWMoveTo(standsAt(own), block, kPattern));
}

// ---- asked by the body

namespace {

Mind* active(Bot* bot)
{
    if (!advanced(LayerBot))
        return 0;
    const std::map<unsigned int, Mind>::iterator it = minds.find(bot->getBotId());
    return it != minds.end() && it->second.ours && it->second.act != ActNone
                   && it->second.soldier == bot->getCurrentEquipment()
               ? &it->second : 0;
}

// The plans of the original that he runs walk by themselves.
bool ledByPlan(const Mind& mind)
{
    return mind.act == ActAssist || mind.act == ActBoard || mind.act == ActOriginal || mind.act == ActCharge
           || (mind.act == ActFire && mind.prey.byHand);
}

} // namespace

bool isWorking(Bot* bot)
{
    const Mind* const mind = active(bot);
    return mind && mind->act == ActWork;
}

bool isIdle(BotMain* bot)
{
    const Mind* const mind = active(bot);
    return mind && (mind->act == ActWatch || mind->act == ActOriginal);
}

void lend(BotMain* bot, bool lent)
{
    const std::map<unsigned int, Mind>::iterator it = minds.find(bot->getBotId());
    if (it != minds.end())
        it->second.lent = lent;
}

unsigned int aimedAt(BotMain* bot)
{
    const Mind* const mind = active(bot);
    return mind && mind->act == ActFire ? mind->prey.handle : kNobody;
}

bool isLent(BotMain* bot)
{
    const std::map<unsigned int, Mind>::const_iterator it = minds.find(bot->getBotId());
    return it != minds.end() && it->second.ours && it->second.lent;
}

void refused(BotMain* bot, int behaviour)
{
    const std::map<unsigned int, Mind>::iterator it = minds.find(bot->getBotId());
    if (it == minds.end())
        return;
    it->second.refused = behaviour;
    it->second.refusedUntil = now() + 1.0;
    it->second.next = 0.0;
}

int poseFor(BotMain* bot, int pose)
{
    const Mind* const mind = active(bot);
    if (!mind || mind->lent || pose == SPSwimming)
        return pose;
    const int wanted = poseForWay(bot->getBotId());             // something holds him, whatever he was doing
    if (wanted >= 0)
        return static_cast<SoldierPose>(wanted);
    const int room = bot->getBotNavigation()->poseOnWay();      // a low roof, or a ladder
    if (room >= 0 && !(room == SPCrouching && mind->pose == Prone))
        return room;
    if (mind->pose < 0)
        return pose;
    return mind->pose == Prone ? SPLying : mind->pose == Crouching ? SPCrouching : SPStanding;
}

const char* doing(Bot* bot)
{
    const Mind* const mind = active(bot);
    return !mind ? 0 : mind->lent ? "gadget" : actName(mind->act);
}

bool knowsThreat(Bot* bot)
{
    const Mind* const mind = active(bot);
    return mind && !mind->threats.empty();
}

bool knows(Bot* bot, unsigned int enemy)
{
    const Mind* const mind = active(bot);
    for (std::size_t i = 0; mind && i < mind->threats.size(); ++i)
        if (mind->threats[i].handle == enemy)
            return true;
    return false;
}

std::string doingWhat(Bot* bot)
{
    const Mind* const mind = active(bot);
    if (!mind || mind->lent)
        return mind ? "gadget" : "";
    std::string text = actName(mind->act);
    if (mind->act == ActFire)
    {
        const float away = mind->prey.away;
        text += mind->prey.charge ? " charge" : mind->prey.byHand ? " knife" : mind->prey.soldier ? " man" : " vehicle";
        text += away < 25.0f ? " <25" : away < 60.0f ? " <60" : away < 100.0f ? " <100" : " far";
    }
    else if (mind->act == ActWatch || mind->act == ActGo)
        text += std::string(" ") + taskName(taskOf(static_cast<BotMain*>(bot)).kind);
    return text;
}

bool leadsLegs(Bot* bot)
{
    const Mind* const mind = active(bot);
    return mind && !mind->lent && !ledByPlan(*mind);
}

bool walksTo(Bot* bot, Vec3& to)
{
    const Mind* const mind = active(bot);
    if (!mind || mind->lent || !mind->walks)
        return false;
    to = mind->to;
    return true;
}

void shelledAhead(Bot* bot)
{
    Mind* const mind = active(bot);
    if (mind)
        mind->barrageAt = now();
}

bool awaitsShells(Bot* bot)
{
    const Mind* const mind = active(bot);
    return mind && now() - mind->barrageAt < 0.5;
}

bool drives(Bot* bot, bool& sprint)
{
    Mind* const mind = active(bot);
    if (!mind || mind->lent || mind->act == ActEvade)
        return false;
    Information* const own = selfOf(bot);
    const Vec3 to = mind->walks ? mind->to : bot->getBotNavigation()->getGoal();
    const bool may = (mind->act != ActFire || mind->prey.byHand) && (mind->walks || ledByPlan(*mind)) && mind->pose != Crouching
                     && mind->pose != Prone;
    const bool pressed = !mind->threats.empty() && !mind->hidden.standing;
    PaceRules rules;
    rules.least = tuning().Pace_least;
    rules.reserve = tuning().Pace_reserve;
    rules.fresh = tuning().Pace_fresh;
    const Vec3 at = standsAt(own);
    mind->running = may && hurries(flat(at, to), own->getMobile()->getSprintStamina(), mind->running, pressed, rules);
    sprint = mind->running && bot->getBotNavigation()->poseOnWay() < 0 && !turnsOnDetour(bot->getBotId(), at)
             && !bot->getBotNavigation()->turnsSoon(at, own->getMobile()->getSpeed(), tuning().Pace_turns);
    if (sprint)
    {
        // The walk stops running 4 m before this point.
        bot->getSensingAgent()->setSprintFocusTarget(0xFFFFFFFFu);
        bot->getSensingAgent()->setSprintFocus(to);
    }
    return true;
}

bool gaze(Bot* bot, Vec3& direction)
{
    const Mind* const mind = active(bot);
    if (mind && bot->getBotNavigation()->looksAlongWay(direction))
        return true;                        // whatever he is about: without his eyes on it he never gets onto it
    if (!mind || mind->lent || mind->act == ActEvade)
        return false;
    Information* const own = selfOf(bot);
    const Tuning& t = tuning();
    const double time = now();
    const unsigned int id = bot->getBotId();
    const Vec3 at = standsAt(own);
    Vec3 wall = at;
    if (mind->act == ActWork && lookAtWork(bot, wall))
    {
        const float metres = std::max(flat(at, wall), 0.3f);
        direction.x = (wall.x - at.x) / metres;
        direction.y = std::max(-0.6f, std::min((wall.y - at.y - kEyes) / metres, 0.6f));
        direction.z = (wall.z - at.z) / metres;
        return true;
    }
    const Contact* threat = 0;
    for (std::size_t i = 0; i < mind->threats.size() && !threat; ++i)
        if (time - mind->threats[i].time < 8.0)
            threat = &mind->threats[i];
    const Vec2& way = bot->getSensingAgent()->getMoveDirection();
    const Vec3 speed = own->getMobile()->getSpeed();
    const bool moves = speed.x * speed.x + speed.z * speed.z > 1.0f && (way.x != 0.0f || way.y != 0.0f)
                       && (mind->walks || ledByPlan(*mind));
    const float wide = t.Eyes_aside * kPi / 180.0f;
    float angle, height = 0.0f;
    if (threat)
        height = (threat->place.y + (threat->soldier ? 1.1f : 1.8f) - at.y - kEyes) / std::max(flat(at, threat->place), 3.0f);
    if (moves)
    {
        const float ahead = std::atan2(way.y, way.x);
        angle = threat ? turnedTo(ahead, std::atan2(threat->place.z - at.z, threat->place.x - at.x), wide)
                       : ahead + glance(id, time, t.Eyes_every, 0.7f, wide);
    }
    else if (threat)
        angle = std::atan2(threat->place.z - at.z, threat->place.x - at.x);
    else
    {
        const Vec3 watched = taskOf(static_cast<BotMain*>(bot)).look;
        const Mat4& stands = own->getTransformation();
        const bool any = flat(watched, at) > 3.0f && (watched.x != 0.0f || watched.z != 0.0f);
        const float sector = any ? std::atan2(watched.z - at.z, watched.x - at.x) : std::atan2(stands.m[10], stands.m[8]);
        angle = any ? sector + sweep(id, time, t.Eyes_every * 0.7f, wide * 1.3f) : sector;
    }
    direction.x = std::cos(angle);
    direction.y = std::max(-0.6f, std::min(height, 0.6f));
    direction.z = std::sin(angle);
    return true;
}

float aimSkill(Bot* bot, float skill)
{
    if (!advanced(LayerBot) || !difficultyChosen(bot->getSide()))
        return skill;
    const float own = skillOfAccuracy(difficultyOf(bot->getSide()).accuracy);
    Information* const equipment = informationManager->getInformation(bot->getCurrentEquipment());
    return equipment && equipment->isOfType(ITSoldier) ? own : clamp01(own);
}

float turnSkill(Bot* bot, float skill)
{
    return clamp01(aimSkill(bot, skill));
}

bool notices(Bot* bot, unsigned int handle, Information* target, float metres)
{
    const Mind* const mind = active(bot);
    if (!mind || metres < 12.0f || !target->isOfType(ITSoldier))
        return true;
    const Tuning& t = tuning();
    const int pose = target->getSoldierPose();
    float range = pose == SPLying ? t.Sight_prone : pose == SPCrouching ? t.Sight_crouched : t.Sight_standing;
    if (target->getMobile() && target->getMobile()->getSpeedMagnitude() < 0.6f)
        range *= t.Sight_still;
    for (std::size_t i = 0; i < mind->threats.size(); ++i)
    {
        if (mind->threats[i].handle == handle)
            return true;                    // he knows where to look
        if (flat(mind->threats[i].place, target->getPosition()) < 12.0f)
            range *= 1.5f;
    }
    range *= difficultyOf(bot->getSide()).perception;
    const double look = now() / t.Sight_look;
    return chance(bot->getBotId(), handle, static_cast<unsigned int>(look)) < noticeChance(metres, range);
}

bool plants(Bot* bot, Information* target)
{
    const Mind* const mind = active(bot);
    if (!mind || bot->isC4Placed())
        return true;
    Information* const own = selfOf(bot);
    const double time = now();
    if (isGone(target) || !own || time < mind->chargeNot)
        return false;
    const Vec3 at = standsAt(own);
    const float away = flat(target->getPosition(), at);
    const bool runs = mind->act == ActCharge;
    if (runs && time > mind->chargeUntil)
        return false;
    const bool unseen = away < 14.0f || !aimsAt(target, at, 55.0f);
    return unseen && away < tuning().Armour_charge * (runs ? 1.5f : 1.0f)
           && mind->pressure.at(time, tuning().Danger_halfLife) < 0.6f;
}

float targetFactor(Bot* bot, const SensedObject* target)
{
    const Mind* const mind = active(bot);
    if (!mind || !target)
        return -1.0f;
    const double time = now();
    if (time < mind->fireNot && mind->fireNotAt == target->m_handle)
        return 0.02f;
    return (target->m_flags & SensedObject::SENSE_SEEN) && time - target->m_lastSeenTime < 1.2 ? 1.0f : 0.05f;
}

int gunToHold(Bot* bot)
{
    const Mind* const mind = active(bot);
    Information* const own = selfOf(bot);
    const bool may = mind && own && !mind->lent && !ledByPlan(*mind) && mind->act != ActFire && !swims(own)
                     && tuning().Fight_keepGun > 0.0f;
    IPIArmament* const armament = may ? own->getArmament() : 0;
    if (!armament)
        return -1;
    if (mind->act == ActWork)
        return toolToHold(bot);
    const int active = armament->getActiveWeapon(), count = static_cast<int>(armament->getWeapons().size());
    float bestWorth = 0.0f, activeWorth = 0.0f;
    int best = -1;
    for (int i = 0; i < count; ++i)
    {
        WeaponInfo* const weapon = WeaponInfoManager::m_instance->getInformation(armament->getWeapon(i));
        if (!weapon || weapon->getWeaponType() != 0 || weapon->getIsThrown() || weapon->getAmmo() == 0
            || weapon->getWeaponActivate() == io::PINone || weapon->getMaxRange() < 15.0f)
            continue;
        // A launcher is for tanks; while it is being loaded he keeps it in his hands.
        const float men = static_cast<float>(weapon->getStrength(0)), heavy = static_cast<float>(weapon->getStrength(2));
        const float worth = heavy > men && i == active && weapon->getWeapon()->getCurrentAmmo() == 0 ? 1000.0f : men;
        if (i == active)
            activeWorth = worth;
        if (worth > bestWorth)
        {
            bestWorth = worth;
            best = i;
        }
    }
    return best == active || activeWorth >= bestWorth * 0.7f ? -1 : best;
}

// ---- what happens to him

void shotNear(Bot* bot, float miss, const Vec3& from, bool hit)
{
    if (!active(bot))
        return;
    minds[bot->getBotId()].pressure.add(shotPressure(miss, hit), now(), tuning().Danger_halfLife);
    noteFire(bot, from);
}

const char* busyFor(BotMain* bot, float away, bool called)
{
    const Mind* const mind = active(bot);
    if (!mind || mind->lent)
        return "not himself";
    if (swims(selfOf(bot)))
        return "swims";
    if (mind->refuge || mind->act == ActDive || mind->act == ActDuck || mind->act == ActRefuge || mind->act == ActEvade || mind->hunter != kNobody)
        return "hides";
    if (mind->act == ActFire || mind->act == ActCharge)
        return "fights";
    if (mind->act == ActAssist)
        return "helps somebody";
    if (mind->act == ActBoard && !called)
        return "goes to something else";
    if (taskOf(bot).kind == TaskCapture && !called)
        return "takes the flag";
    const float threat = mind->threats.empty() ? 1000.0f : flat(mind->threats[0].place, mind->last);
    return mayBoard(away, mind->pressure.at(now(), tuning().Danger_halfLife), mind->sawAt, threat, called) ? 0 : "an enemy is about";
}

float pressureOn(Bot* bot)
{
    const Mind* const mind = active(bot);
    return mind ? mind->pressure.at(now(), tuning().Danger_halfLife) : 0.0f;
}

float enemyInSight(Bot* bot)
{
    const Mind* const mind = active(bot);
    return mind ? mind->sawAt : -1.0f;
}

void explosion(const Vec3& at, float radius)
{
    const Tuning& t = tuning();
    if (!advanced(LayerBot) || radius < t.Dive_smallestBlast)
        return;
    const double time = now();
    for (std::map<unsigned int, Mind>::iterator it = minds.begin(); it != minds.end(); ++it)
    {
        Mind& mind = it->second;
        Information* const own = mind.ours ? informationManager->getInformation(mind.soldier) : 0;
        if (!isOnFoot(own))
            continue;
        const float away = flat(standsAt(own), at);
        const float seconds = diveTime(away, radius, t.Dive_range, t.Dive_longest);
        if (!(seconds > 0.0f))
            continue;
        mind.pressure.add(0.35f * seconds / std::max(t.Dive_longest, 0.1f), time, t.Danger_halfLife);
        const bool another = time - mind.blastAt < 5.0;
        mind.blastAt = time;
        if (!throwsDown(away, radius, another))
            continue;
        if (time >= mind.diveUntil)
        {
            mind.diveFrom = time + difficultyOf(own->getSide()).reaction * 0.6;
            if (time - mind.diveUntil > 5.0)
                mind.divingSince = time;        // a new shelling; under a long one he gets up at last
            say(LogBot, "bot %u: a blast of %.0f m radius %.0f m away: flat for %.1f s", it->first, radius, away, seconds);
        }
        mind.diveUntil = std::max(mind.diveUntil, time + seconds);
        mind.next = std::min(mind.next, mind.diveFrom);
    }
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
