// [CHOSEN, not recovered] docs/bot-brain.md

#include "SoldierBrain.h"

#include <algorithm>
#include <map>

#include "BrainLog.h"
#include "BrainSettings.h"
#include "CoverMap.h"
#include "SquadBrain.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/BotNavigation.h"
#include "../AIBot/SensedObject.h"
#include "../AIBotActionPlan/BAPAIdle.h"
#include "../AIBotActionPlan/BAPAMoveToFinding.h"
#include "../AIBotActionPlan/BAPAResetControls.h"
#include "../AIBotActionPlan/BAPASetSensingAgentFocus.h"
#include "../AIBotActionPlan/BAPCombinerSerial.h"
#include "../AIBotActionPlan/BAPConTime.h"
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
#include "../AIBotBehaviourPattern/PlanGenerator.h"
#include "../AIKnowledge/IPIControlInfo.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/Information.h"
#include "../AIPlanInterpreter/BAPContext.h"
#include "../AIPlanInterpreter/BotScriptDebugger.h"
#include "../AIUtils/checkPointer.h"
#include "../Main/InformationManager.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

const int kPattern = 9001;                  // no plan generator has this id; 9000 is gadget's

enum Act {
    ActNone, ActDive, ActEvade, ActClose, ActRefuge, ActDuck, ActGo, ActFire, ActAssist, ActWatch, ActOriginal, kActs
};

const char* actName(int act)
{
    static const char* const names[kActs] = {"none", "dive", "evade a grenade", "close fight", "run for cover", "duck",
                                             "go to place", "fire", "help", "watch", "original"};
    return act >= 0 && act < kActs ? names[act] : "?";
}

// What each original behaviour is for.
enum Skill { SkillOther, SkillFire, SkillAvoid, SkillCover, SkillMove, SkillBoard, SkillHelp, SkillNever };

struct Mind
{
    unsigned int soldier = kNobody;         // a new one after each spawn
    bool ours = false;
    bool lent = false;                      // a gadget's plan runs: the body does as it says
    Act act = ActNone;
    int behaviour = -1;                     // the original one that does it, or -1 = our plan
    double next = 0.0;

    std::vector<Contact> threats;
    Hidden hidden = {false, false, false};
    double looked = -1000.0;
    Pressure pressure;
    double diveFrom = 0.0, diveUntil = 0.0, divingSince = -1000.0;

    Place place;                            // where he is to be
    bool hasPlace = false, arrived = false, refuge = false;
    int placeTask = -1;
    const char* placeWhy = "";
    double placeBy = 0.0, nextSearch = 0.0; // by when he has to be there
    float placeBest = 0.0f;                 // metres left: the least so far
    double placeBestAt = 0.0;
    Vec3 goal = {0.0f, 0.0f, 0.0f};         // of the running plan

    int pose = -1;                          // a Posture; -1 = as the plan asks
    double poseAt = -1000.0;
    bool running = false;
    Vec3 last = {0.0f, 0.0f, 0.0f};
    double stillSince = 0.0;

    double firstSaw = -1.0, lastSaw = -1000.0, fireSince = 0.0, duckUntil = 0.0;
    float sawAt = -1.0f;                    // metres to the nearest enemy soldier in sight
    unsigned int seen = kNobody;
};

std::map<unsigned int, Mind> minds;
double lastTime = 0.0;

Skill skillOf(BotBehaviour* behaviour)
{
    // The objects live as long as the bots' types: asked once.
    static std::map<BotBehaviour*, Skill> known;
    const std::map<BotBehaviour*, Skill>::const_iterator it = known.find(behaviour);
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
    else if (dynamic_cast<BBRevive*>(behaviour) || dynamic_cast<BBMedicAssist*>(behaviour)
             || dynamic_cast<BBBridgeRepair*>(behaviour) || dynamic_cast<BBDefuseMines*>(behaviour)
             || dynamic_cast<BBC4*>(behaviour))
        skill = SkillHelp;
    else if (dynamic_cast<BBSuicide*>(behaviour))
        skill = SkillNever;
    known[behaviour] = skill;
    return skill;
}

bool available(BotBehaviour* behaviour, Bot* bot)
{
    return behaviour && behaviour->getUrgency(bot) > 0.0f && behaviour->getPattern()
           && behaviour->getPattern()->isInitiated(bot);
}

bool isPlaced(const Task& task)
{
    return task.kind == TaskBound || task.kind == TaskCover || task.kind == TaskHold || task.kind == TaskCapture;
}

// ---- looking around

void look(BotMain* bot, Information* own, Mind& mind, double time)
{
    const Tuning& t = tuning();
    const Vec3 at = own->getPosition();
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
    const float way = flat(own->getPosition(), mind.place.at);
    mind.hasPlace = true;
    mind.refuge = false;
    mind.arrived = way < 1.6f;
    mind.placeTask = task;
    mind.placeWhy = why;
    mind.placeBy = time + way / 1.6 + 7.0;
    mind.placeBest = way;
    mind.placeBestAt = time;
}

// He stays where he is, for this task.
void stay(Mind& mind, Information* own, int task, const char* why, double time)
{
    mind.place = Place();
    mind.place.at = own->getPosition();
    take(mind, own, task, why, time);
}

void goTo(Mind& mind, Information* own, int task, const Vec3& at, const char* why, double time)
{
    mind.place = Place();
    mind.place.at = at;
    take(mind, own, task, why, time);
}

// Looks for the place a task asks for. True when that is settled, one way or another.
bool seek(BotMain* bot, Information* own, Mind& mind, const Task& task, const SquadPlan& plan, double time)
{
    const Tuning& t = tuning();
    const Vec3 at = own->getPosition();
    if (task.kind == TaskCover && (mind.threats.empty() || mind.hidden.crouched || mind.hidden.prone))
    {
        stay(mind, own, task.id, mind.threats.empty() ? "nothing to hide from" : "hidden already", time);
        return true;
    }
    if (time < mind.nextSearch || coverBusy())
        return false;
    mind.nextSearch = time + 0.5;

    CoverQuery query;
    query.bot = bot->getBotId();
    query.side = bot->getSide();
    query.own = own;
    query.threats = &mind.threats;
    query.watch = task.look;
    query.radius = t.Cover_searchRadius * 0.6f;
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
        query.centre = plan.objective;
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
        query.radius = t.Cover_searchRadius;        // further away, then
        any = findCover(query, t.Cover_worst, found);
    }
    if (any)
    {
        mind.place = found;
        take(mind, own, task.id, "cover", time);
        if (t.Log_every > 0.0f)
            say(LogBot, "bot %u: place for %s at %.0f/%.0f: %.0f m away, %.0f m gained, score %.2f, %s%s%s, %.0f%% of the way in sight",
                query.bot, taskName(task.kind), found.at.x, found.at.z, found.spot.way, found.spot.advance, found.score,
                found.spot.hidesCrouched ? "hides crouched" : found.spot.hidesProne ? "hides prone" : "open",
                found.spot.view ? ", sees" : "", found.spot.solid ? ", against something" : "",
                found.spot.exposedWay * 100.0f);
        return true;
    }
    // Nothing there: a short rush, his side of the place, or where he is.
    FootNavigator feet(own);
    Vec3 point = task.place, centre = plan.objective;
    if (task.kind == TaskBound)
        point = routeAt(plan.route, query.from + std::min(task.radius, 12.0f));
    const bool open = task.kind == TaskBound || task.kind == TaskHold || task.kind == TaskCapture;
    if (open && feet.settle(at, point))
        goTo(mind, own, task.id, point, task.kind == TaskBound ? "short rush, no cover found" : "its side, no cover found", time);
    else if (open && task.kind != TaskBound && feet.settle(at, centre))
        goTo(mind, own, task.id, centre, "the middle, no cover found", time);
    else
        stay(mind, own, task.id, "no cover found", time);
    if (t.Log_every > 0.0f)
        say(LogBot, "bot %u: %s: %s", query.bot, taskName(task.kind), mind.placeWhy);
    return true;
}

bool seekRefuge(BotMain* bot, Information* own, Mind& mind, double time)
{
    if (time < mind.nextSearch || coverBusy())
        return false;
    mind.nextSearch = time + 1.0;
    CoverQuery query;
    query.bot = bot->getBotId();
    query.side = bot->getSide();
    query.own = own;
    query.purpose = PurposeRefuge;
    query.radius = tuning().Cover_searchRadius * 0.8f;
    query.anchors.push_back(own->getPosition());
    query.threats = &mind.threats;
    Place found;
    if (mind.threats.empty() || !findCover(query, tuning().Cover_worst, found))
        return false;
    mind.place = found;
    take(mind, own, mind.placeTask, "refuge", time);
    mind.refuge = true;
    if (tuning().Log_every > 0.0f)
        say(LogBot, "bot %u: cover at %.0f/%.0f, %.0f m away, score %.2f, %s", query.bot, found.at.x, found.at.z,
            found.spot.way, found.score, found.spot.hidesCrouched ? "hides crouched" : "hides prone");
    return true;
}

// How the way to his place goes on.
void follow(BotMain* bot, Information* own, Mind& mind, const Task& task, double time)
{
    if (!mind.hasPlace || mind.arrived)
        return;
    const float left = flat(own->getPosition(), mind.place.at);
    const bool busy = mind.act != ActGo && mind.act != ActRefuge;       // he shoots, he lies flat: that is no delay
    if (left < mind.placeBest - 0.7f || busy)
    {
        mind.placeBest = std::min(left, mind.placeBest);
        mind.placeBestAt = time;
    }
    if (busy)
        mind.placeBy = std::max(mind.placeBy, time + left / 1.6 + 4.0);
    // The original walk stops when it thinks it is there, which may be a little before.
    if (left < 1.6f || (left < 3.0f && !busy && time - mind.stillSince > 1.5))
    {
        mind.arrived = true;
        mind.looked = -1000.0;              // what hides him here?
        if (mind.placeTask == task.id)
            report(bot, task.id, ReportDone, mind.placeWhy);
        return;
    }
    const bool stuck = time - mind.placeBestAt > 5.0;
    if (!stuck && time < mind.placeBy)
        return;
    say(LogBot, "bot %u: gives up the place %.0f/%.0f, %.0f m left: %s", bot->getBotId(), mind.place.at.x, mind.place.at.z,
        left, stuck ? "no way" : "it takes too long");
    if (mind.placeTask == task.id)
        report(bot, task.id, ReportFailed, stuck ? "no way" : "too long");
    stay(mind, own, mind.placeTask, "stays where he got", time);
    mind.nextSearch = time + tuning().Cover_pause;
}

// ---- posture

bool isShelled(const Mind& mind, double time)
{
    return time >= mind.diveFrom && time < mind.diveUntil && time - mind.divingSince < tuning().Dive_total;
}

// The lowest posture from which he has his target in a clear line; -1 = from none.
int firingPosture(Information* own, const Contact& target, float pressure, float still)
{
    const Vec3 at = own->getPosition();
    const Vec3 aim = above(target.place, target.soldier ? 0.9f : 1.5f);
    IAIObject* const him = objectOf(target);
    const bool low = flat(at, target.place) > tuning().Posture_proneRange && (pressure > 0.25f || still > 3.0f);
    if (low && clearLine(above(at, kFlat + 0.1f), aim, own->getAIObject(), him))
        return Prone;
    if (clearLine(above(at, kChest + 0.1f), aim, own->getAIObject(), him))
        return Crouching;
    return clearLine(above(at, kEyes), aim, own->getAIObject(), him) ? Standing : -1;
}

void choosePosture(BotMain* bot, Information* own, Mind& mind, float pressure, double time)
{
    const Tuning& t = tuning();
    PostureRules rules;
    rules.dangerRange = t.Posture_dangerRange;
    rules.crawlMetres = t.Posture_crawlMetres;
    rules.crawlPressure = t.Posture_crawlPressure;
    rules.proneRange = t.Posture_proneRange;
    rules.watchCrouchAfter = t.Posture_watchCrouchAfter;
    const Vec3 at = own->getPosition();
    PostureInput in;
    in.threat = mind.threats.empty() ? -1.0f : flat(mind.threats[0].place, at);
    in.hiddenStanding = mind.hidden.standing;
    in.hiddenCrouched = mind.hidden.crouched;
    in.hiddenProne = mind.hidden.prone;
    in.pressure = pressure;
    in.still = static_cast<float>(time - mind.stillSince);
    in.moving = mind.act == ActGo || mind.act == ActRefuge;
    in.toGo = mind.hasPlace ? flat(at, mind.place.at) : 0.0f;
    in.hiding = mind.act == ActDuck || (mind.act == ActWatch && !mind.threats.empty() && pressure > 0.3f);
    int wanted = -1;                        // as the plan asks
    const bool shelled = isShelled(mind, time);
    if (mind.act == ActDive || (shelled && (mind.act == ActFire || mind.act == ActClose)))
        wanted = Prone;
    else if (mind.act == ActFire || mind.act == ActClose)
    {
        wanted = mind.pose < 0 ? Standing : mind.pose;
        const unsigned int aimed = bot->getFiringTarget();
        const Contact* target = 0;
        for (std::size_t i = 0; i < mind.threats.size(); ++i)
            if (mind.threats[i].handle != kNobody && (!target || mind.threats[i].handle == aimed))
                target = &mind.threats[i];
        const int lowest = target ? firingPosture(own, *target, pressure, in.still) : -1;
        if (lowest >= 0)
            wanted = lowest;
    }
    else if (mind.act == ActOriginal && !mind.threats.empty())
    {
        in.moving = in.still < 1.0f;
        in.toGo = 30.0f;
        wanted = posture(in, rules);
    }
    else if (mind.act != ActEvade && mind.act != ActAssist && mind.act != ActOriginal)
        wanted = posture(in, rules);
    mind.running = in.moving && wanted >= 0 && sprints(in, rules, static_cast<Posture>(wanted));
    // Nobody changes posture twice a second; into the dirt at once.
    if (wanted != mind.pose && (mind.act == ActDive || shelled || time - mind.poseAt > 0.9))
    {
        mind.pose = wanted;
        mind.poseAt = time;
    }
    if (mind.pose >= 0)
        bot->requestSoldierPose(SPStanding, mind.act == ActDive || shelled);       // poseFor turns it into his own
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

void weigh(BotMain* bot, Information* own, const Mind& mind, const Task& task, float pressure,
           BotBehaviour* const* behaviours, int count, double time, Choices& choices)
{
    const Tuning& t = tuning();
    const Personality& person = personalityOf(bot->getBotId());
    const bool contact = !mind.threats.empty();

    int fire = -1, avoid = -1, help = -1, best = -1;
    float fireUrgency = 0.0f, helpUrgency = 0.0f, bestUrgency = 0.0f;
    for (int i = 0; i < count; ++i)
    {
        if (!available(behaviours[i], bot))
            continue;
        const float urgency = behaviours[i]->getUrgency(bot);
        const Skill skill = skillOf(behaviours[i]);
        if (skill == SkillFire && urgency > fireUrgency)
        {
            fire = i;
            fireUrgency = urgency;
        }
        if (skill == SkillAvoid)
            avoid = i;
        if (skill == SkillHelp && urgency > helpUrgency)
        {
            help = i;
            helpUrgency = urgency;
        }
        // What the original would do when nobody is around; with a contact only to walk on, or to help.
        const bool calm = skill == SkillMove || skill == SkillHelp
                          || (!contact && (skill == SkillOther || skill == SkillBoard));
        if (calm && urgency > bestUrgency)
        {
            best = i;
            bestUrgency = urgency;
        }
    }

    const float nerve = 0.25f + 0.45f * person.courage;
    const bool low = mind.hidden.crouched || mind.hidden.prone;
    const bool exposed = contact && !low;
    const bool fighting = mind.act == ActFire || mind.act == ActClose;
    const bool reacted = mind.firstSaw >= 0.0
                         && (time - mind.firstSaw >= difficultyOf(bot->getSide()).reaction || pressure > 0.1f);
    const bool canFire = fire >= 0 && reacted && time - mind.lastSaw < (fighting ? t.Fight_lostAfter : 1.2f);
    const bool onWay = mind.hasPlace && !mind.arrived;
    const bool going = onWay && !mind.refuge && mind.placeTask == task.id;

    // Survive. Flat on the ground he shoots back when he sees someone; a grenade makes him get up and run.
    Vec3 grenade = {0.0f, 0.0f, 0.0f};
    double left = 0.0;
    const bool fleeing = avoid >= 0 && bot->getBotNavigation()->getGrenadeWarning(grenade, left);
    if (fleeing)
        choices.add(ActEvade, LevelSurvive, 1.0f, "a grenade", avoid);
    const bool shelled = isShelled(mind, time) && !fleeing;
    if (shelled && !canFire)
        choices.add(ActDive, LevelSurvive, 0.97f, "a shell burst close by");
    if (shelled && canFire)
        choices.add(ActFire, LevelSurvive, 0.97f, "shelled, an enemy in sight", fire);
    if (canFire && mind.sawAt >= 0.0f && mind.sawAt < t.Danger_selfDefence)
        choices.add(ActClose, LevelSurvive, 0.9f, "an enemy is close", fire);
    if (onWay && mind.refuge)
        choices.add(ActRefuge, LevelSurvive, 0.8f, "on his way to cover");
    else if (exposed && !going)
        // Whoever turns his back on a man who sees him gets shot: then only under heavy fire.
        choices.add(ActRefuge, LevelSurvive, curve(pressure, canFire ? nerve + 0.25f : nerve, canFire ? 1.1f : 0.95f),
                    "under fire in the open");
    if (exposed && going && pressure > nerve + 0.25f && flat(mind.place.at, own->getPosition()) > 9.0f)
        choices.add(ActRefuge, LevelSurvive, curve(pressure, nerve, 0.95f), "under fire on the way, the place is far");
    if (low && pressure > nerve + 0.3f)
        choices.add(ActDuck, LevelSurvive, pressure, "too much fire");
    else if (exposed && !going && pressure > nerve + 0.15f
             && flat(mind.threats[0].place, own->getPosition()) > t.Posture_proneRange)
        choices.add(ActDive, LevelSurvive, pressure * 0.7f, "under fire, nothing to hide behind");

    // The task.
    if (time < mind.duckUntil && low)
        choices.add(ActDuck, LevelTask, 0.74f, "between two bursts");
    if (canFire)
        choices.add(ActFire, LevelTask, 0.68f + 0.04f * person.drive, "an enemy in sight", fire);
    if (isPlaced(task))
    {
        if (going)
            choices.add(ActGo, LevelTask,
                        (task.kind == TaskBound ? 0.8f : exposed ? 0.78f : 0.6f) * (0.9f + 0.1f * person.discipline),
                        mind.placeWhy);
        choices.add(ActWatch, LevelTask, 0.35f, taskName(task.kind));
    }
    else if (best >= 0)
        choices.add(ActOriginal, LevelTask, 0.45f, task.kind == TaskTravel ? "travel" : "no task", best);
    if (help >= 0 && pressure < 0.35f && !going && (mind.sawAt < 0.0f || mind.sawAt > 35.0f))
        choices.add(ActAssist, LevelTask, 0.66f, "someone needs him", help);
    choices.add(ActWatch, LevelRest, 0.3f, "nothing to do");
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
    mind.act = act;
    mind.behaviour = behaviour;
}

} // namespace

bool controls(BotMain* bot)
{
    const int side = static_cast<int>(tuning().Arbiter_side);
    return advanced(LayerBot) && tuning().Arbiter_active > 0.0f && (side == 0 || side == bot->getSide())
           && isFree(bot, selfOf(bot));
}

Verdict decide(BotMain* bot, BotScript* plan, BotBehaviour* const* behaviours, int count, int& behaviour)
{
    const double time = now();
    const unsigned int id = bot->getBotId();
    behaviour = -1;
    if (!advanced(LayerBot))
        return VerdictLegacy;
    if (time < lastTime - 1.0)
    {
        minds.clear();                      // the next map
        forgetCover();
        forgetWorld();
        forgetSquads();
    }
    lastTime = time;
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
        mind.last = own->getPosition();
        mind.stillSince = time;
    }
    mind.ours = true;

    const bool ours = plan && static_cast<BAPStatement*>(plan)->getPatternId() == kPattern;
    if (time < mind.next && mind.act != ActNone)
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
    if (mind.refuge && mind.arrived && pressure < 0.2f)
    {
        mind.refuge = false;                // it is over: back to the task
        mind.placeTask = -1;
    }
    if (!placed && mind.hasPlace && !mind.refuge)
        drop(mind, id);
    if (placed && !mind.refuge)
    {
        // A new task; or the threat has moved, and this place hides him no more.
        const bool shown = mind.arrived && task.kind != TaskBound && !mind.threats.empty() && !mind.hidden.crouched
                           && !mind.hidden.prone && mind.act != ActFire && time > mind.nextSearch + t.Cover_pause;
        if ((mind.placeTask != task.id || shown) && seek(bot, own, mind, task, squad, time) && mind.arrived)
            report(bot, task.id, ReportDone, mind.placeWhy);
    }

    Choices choices;
    weigh(bot, own, mind, task, pressure, behaviours, count, time, choices);
    int chosen = pick(choices.options, mind.act, t.Arbiter_inertia, t.Arbiter_floor);
    if (chosen >= 0 && choices.options[chosen].action == ActRefuge && !mind.refuge && !seekRefuge(bot, own, mind, time))
    {
        choices.options[chosen].score = 0.0f;       // no cover in reach: what comes next
        chosen = pick(choices.options, mind.act, t.Arbiter_inertia, t.Arbiter_floor);
    }
    if (chosen < 0)
        return VerdictLegacy;
    const Option option = choices.options[chosen];
    const bool same = option.action == mind.act && choices.behaviours[chosen] == mind.behaviour;
    change(bot, mind, option, choices.behaviours[chosen], choices.why[chosen], pressure, task, time);

    // Short exposures: up to shoot, then down again.
    const Personality& person = personalityOf(id);
    if (mind.act == ActFire && (mind.hidden.crouched || mind.hidden.prone) && pressure > 0.1f
        && time - mind.fireSince > t.Fight_expose * (0.7f + 0.6f * person.courage))
    {
        mind.duckUntil = time + t.Fight_duck * (0.6f + 0.8f * person.patience + 0.8f * pressure);
        mind.fireSince = time;
    }
    choosePosture(bot, own, mind, pressure, time);
    if (static_cast<int>(t.Log_follow) == static_cast<int>(id) || t.Log_follow >= 1000.0f)
        say(LogBot, "follow %u: %s at %.1f/%.1f/%.1f, posture %d asked %d, %s%.1f m left, %.2f m/s, plan %d, pressure %.2f, hides %d%d%d",
            id, actName(mind.act), mind.last.x, mind.last.y, mind.last.z, own->getSoldierPose(), mind.pose,
            mind.running ? "running, " : "", mind.hasPlace ? flat(own->getPosition(), mind.place.at) : 0.0f,
            own->getMobile() ? static_cast<float>(own->getMobile()->getSpeedMagnitude()) : 0.0f, ours ? 1 : 0, pressure, mind.hidden.standing ? 1 : 0,
            mind.hidden.crouched ? 1 : 0, mind.hidden.prone ? 1 : 0);

    behaviour = mind.behaviour;
    if (behaviour >= 0)
        return VerdictBehaviour;
    const bool moves = mind.act == ActGo || mind.act == ActRefuge;
    const bool elsewhere = moves && flat(mind.goal, mind.place.at) > 0.3f;
    return same && ours && !elsewhere ? VerdictKeep : VerdictNew;
}

BotScript* build(BotMain* bot)
{
    Mind& mind = minds[bot->getBotId()];
    Information* const own = selfOf(bot);
    if (!own || !own->getMobile() || !own->getControlInfo())
        return 0;
    if (bot->getDebugger())
        static_cast<BotScriptDebugger*>(bot->getDebugger())->clear();
    bot->getScriptContext()->clear();
    const Vec3 at = own->getPosition();
    const bool moves = (mind.act == ActGo || mind.act == ActRefuge) && mind.hasPlace;
    const Vec3 goal = moves ? mind.place.at : at;
    mind.goal = goal;
    Vec3 watch = !mind.threats.empty() ? mind.threats[0].place : taskOf(bot).look;
    if (flat(watch, goal) < 1.0f)
    {
        const Mat4& stands = own->getTransformation();
        watch.x = goal.x + stands.m[8] * 10.0f;
        watch.z = goal.z + stands.m[10] * 10.0f;
    }
    BAPCombinerSerial* const steps = checkPointer(new BAPCombinerSerial(kPattern, -1));
    if (moves)
    {
        const Vec3 way = {goal.x - at.x, goal.y - at.y, goal.z - at.z};
        const float speed = own->getMobile()->getMaxSpeed();
        steps->addStatement(checkPointer(new BAPASetSensingAgentFocus(0.5f, way, kPattern, false)));
        steps->addStatement(checkPointer(new BAPAMoveToFinding(bot, goal, speed, speed, 0,
                                                               own->getControlInfo()->getDriveControls(), kPattern, 1.0f,
                                                               0.0f)));
    }
    steps->addStatement(checkPointer(new BAPAResetControls(true, true, true, kPattern)));
    const Vec3 side = {watch.x - goal.x, 0.0f, watch.z - goal.z};
    steps->addStatement(checkPointer(new BAPASetSensingAgentFocus(0.5f, side, kPattern, false)));
    steps->addStatement(checkPointer(new BAPAIdle(checkPointer(new BAPConTime(8.0, false, false, false)), 0, kPattern)));
    return checkPointer(new BAPIWMoveTo(goal, steps, kPattern));
}

// ---- asked by the body

namespace {

const Mind* active(Bot* bot)
{
    if (!advanced(LayerBot))
        return 0;
    const std::map<unsigned int, Mind>::const_iterator it = minds.find(bot->getBotId());
    return it != minds.end() && it->second.ours && it->second.act != ActNone
                   && it->second.soldier == bot->getCurrentEquipment()
               ? &it->second : 0;
}

} // namespace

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

int poseFor(BotMain* bot, int pose)
{
    const Mind* const mind = active(bot);
    if (!mind || mind->lent || mind->pose < 0 || pose == SPSwimming)
        return pose;
    return mind->pose == Prone ? SPLying : mind->pose == Crouching ? SPCrouching : SPStanding;
}

const char* doing(Bot* bot)
{
    const Mind* const mind = active(bot);
    return !mind ? 0 : mind->lent ? "gadget" : actName(mind->act);
}

bool holdsPosition(Bot* bot)
{
    const Mind* const mind = active(bot);
    return mind && !mind->lent && (mind->act == ActFire || mind->act == ActClose);
}

bool drives(Bot* bot, bool& sprint)
{
    const Mind* const mind = active(bot);
    if (!mind || mind->lent || mind->pose < 0 || (mind->act != ActGo && mind->act != ActRefuge))
        return false;
    sprint = mind->running;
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

// ---- what happens to him

void shotNear(Bot* bot, float miss, const Vec3& from, bool hit)
{
    if (!active(bot))
        return;
    minds[bot->getBotId()].pressure.add(shotPressure(miss, hit), now(), tuning().Danger_halfLife);
    noteFire(bot, from);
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
        const float away = flat(own->getPosition(), at);
        const float seconds = diveTime(away, radius, t.Dive_range, t.Dive_longest);
        if (!(seconds > 0.0f))
            continue;
        if (time >= mind.diveUntil)
        {
            mind.diveFrom = time + difficultyOf(own->getSide()).reaction * 0.6;
            if (time - mind.diveUntil > 5.0)
                mind.divingSince = time;        // a new shelling; under a long one he gets up at last
            say(LogBot, "bot %u: a blast of %.0f m radius %.0f m away: flat for %.1f s", it->first, radius, away, seconds);
        }
        mind.diveUntil = std::max(mind.diveUntil, time + seconds);
        mind.pressure.add(0.35f * seconds / std::max(t.Dive_longest, 0.1f), time, t.Danger_halfLife);
        mind.next = std::min(mind.next, mind.diveFrom);
    }
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
