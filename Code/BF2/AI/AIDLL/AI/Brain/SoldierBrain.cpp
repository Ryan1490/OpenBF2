// [CHOSEN, not recovered] docs/bot-brain.md

#include "SoldierBrain.h"

#include <algorithm>
#include <chrono>
#include <map>
#include <typeinfo>

#include "BrainBody.h"
#include "CommanderBrain.h"
#include "BrainLog.h"
#include "BrainObserver.h"
#include "BrainSettings.h"
#include "CoverMap.h"
#include "CoverStance.h"
#include "RoomBrain.h"
#include "RoomRules.h"
#include "SniperRules.h"
#include "CrewBrain.h"
#include "Detour.h"
#include "GearBrain.h"
#include "EarBrain.h"
#include "HuntBrain.h"
#include "ThrowBrain.h"
#include "Lookouts.h"
#include "Nests.h"
#include "CloseBrain.h"
#include "SniperBrain.h"
#include "HuntRules.h"
#include "RopeBrain.h"
#include "GearRules.h"
#include "SquadBrain.h"
#include "ToolUse.h"
#include "WorkBrain.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/BotNavigation.h"
#include "../AIBot/GadgetUse.h"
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
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"
#include "../../../AIInterface/BFKnowledge/AIPlayerFactory.h"
#include "../../../AIInterface/BFKnowledge/BFGameEffector.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../AIInterface/BFKnowledge/IWeapon.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

enum Act {
    ActNone, ActDive, ActEvade, ActRefuge, ActDuck, ActFire, ActCharge, ActGo, ActAssist, ActBoard, ActWatch, ActOriginal, ActWork,
    ActPeek, ActSuppress, ActBlind, ActSnipe, ActClose,
    kActs
};

const char* actName(int act)
{
    static const char* const names[kActs] = {"none", "dive", "evade a grenade", "run for cover", "duck", "fire",
                                             "plant a charge", "go to place", "help", "board", "watch", "original", "work",
                                             "peek", "keep heads down", "blinded", "aim through the scope", "shoot it out"};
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
    bool precise = false;                   // a sniper's rifle: he aims it by himself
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
    int side = 0;
    Vec3 clearOf = {0.0f, 0.0f, 0.0f};      // charges of his own side are about to go off there: out of their reach
    float clearMetres = 0.0f;
    double clearUntil = -1.0;
    const char* clearWhy = "charges of ours go off here";
    bool shells = false;                    // it is artillery that he runs from
    bool inRoom = false;                    // docs/bot-brain.md, "Inside a house"
    RoomPost room;
    double roomAt = 0.0;
    double shelledSince = -1.0, outAt = -1000.0, roofUntil = -1.0;
    Vec3 roofAt = {0.0f, 0.0f, 0.0f};
    double takenAt = -1000.0, againAt = -1.0;   // when he set out for his place; when he looks for a better one for a new order
    Vec3 shelledAt = {0.0f, 0.0f, 0.0f};
    bool waitsShells = false;               // his way leads into it: not now
    double throwUntil = -1.0;               // he has pressed, and what he throws is still in his hand
    bool holdsBack = false;                 // the second button is down for a softer throw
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
    bool afterBoat = false;                 // he swims, and goes to a boat instead of his place
    Hunt hunt;                              // he goes round to whoever does not show himself any more
    double boatAsked = 0.0, boatNot = 0.0;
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
    unsigned int chargeAt = kNobody;        // the vehicle he runs to with a charge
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

    Stance stance;                          // docs/bot-soldiers.md: how he uses what he hides behind
    bool behind = false;                    // he is there, hidden or a step out of it
    bool out = false;                       // his turn to look
    double turnAt = 0.0, edgeAt = 0.0;      // when that changes; when he last looked for the end of what hides him
    unsigned int turns = 0;

    double suppressFrom = 0.0, suppressUntil = -1.0, suppressNot = 0.0, burstAt = 0.0, thingNot = 0.0, thingLeftUntil = 0.0;
    unsigned int thing = 0, thingLeft = 0;  // what the mod pointed out: shot at last, and given up
    float thingHealth = 0.0f;
    int thingBursts = 0;
    double thingSince = 0.0, thingAsked = -100.0;      // it lost something last, and he was at it last
    float thingRadius = 0.0f;
    bool exact = false;                     // at a thing he sees, not at where somebody was: he does not spread it
    Vec3 fireAt = {0.0f, 0.0f, 0.0f}, fireOn = {0.0f, 0.0f, 0.0f};      // where he was, and where this burst goes
    bool covers = false, belt = false, single = false, pulls = false;
    int burstRounds = 0;
    double reloadAt = 0.0;
    bool reloads = false;

    double viewUntil = -1.0;                // until then he looks `viewTurn` past where he would: there is a wall there
    float viewTurn = 0.0f, viewFor = 0.0f;
    Vec3 viewAt = {0.0f, 0.0f, 0.0f};

    double startledAt = -1000.0, startledUntil = -1.0;          // somebody close by whom he only hears

    double blindSince = -1000.0, blindUntil = -1000.0;
    float ahead = 0.0f, shoulder = 0.0f, lookOff = 0.0f;       // where his way goes, as his eyes follow it; the side he looks over
    double aheadAt = -1000.0;
    const char* looksAt = "";
    Turn yaw, pitch;                        // how his head turns
    double lookedAt = -1000.0;
    Vec3 looks = {0.0f, 0.0f, 0.0f};
    bool lookNow = false;                   // he aims, or his way asks for it: as told, and at once
    unsigned int tank = kNobody;            // the nearest one he knows of, and whether its gun is on him
    float tankAway = 1000.0f, tankReach = 0.0f;                 // metres to it, and how far his launcher goes
    bool hurry = false;                                         // he is to be there at once, whoever shoots (docs/squads.md, "Orders")
    bool tankAims = false;
    double tankOut = 0.0;                   // when he comes out from behind his cover for it
    float blindFaces = 0.0f;                // where he looked when it came
    double wallDue = -1.0, wallOn = -1.0, wallOff = -1000.0;     // he has a wall to lean on; his back is to it; no longer
    double joltUntil = -1000.0;             // he was hit: his hands are not steady
    double gassed = -1000.0;                // when he last stood in tear gas
    Vec3 gas = {0.0f, 0.0f, 0.0f};
    float gasReach = 0.0f;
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
    prey.reach = reachOf(bot, weapon);
    prey.loaded = weapon->getWeapon()->getCurrentAmmo() != 0;
    prey.shot = weapon->getWeapon()->getTimeOfFiring();
    prey.force = info->getPhysical() ? static_cast<float>(weapon->getStrength(info->getPhysical()->getStrengthType())) : 0.0f;
    if (MeshNavigator::serves())
    {
        prey.best = bestRange(weapon->getMinRange(), weapon->getMaxRange(), weapon->getOptimalRangePercentage());
        const SoldierPose pose = weapon->getFiringPose();
        prey.likes = pose == SPLying ? Prone : pose == SPCrouching ? Crouching : Standing;
    }
    prey.charge = weapon->getWeaponType() == 4;
    prey.thrown = weapon->getIsThrown();
    prey.byHand = prey.charge || prey.reach < 10.0f;
    prey.precise = index == snipersRifle(bot);
    prey.steady = weapon->getWeaponType() == 0 && !weapon->getIsThrown()
                  && (weapon->getMaxAmmoInMag() >= 60 || weapon->getMaxRange() >= 130.0f);
    return prey;
}

// ---- blinded

bool isBlinded(const Mind& mind, double time) { return time < mind.blindUntil; }

void blinds(Mind& mind, Information* own, double time)
{
    if (isBlinded(mind, time) || !own)
        return;
    const Mat4& faces = own->getTransformation();
    mind.blindFaces = std::atan2(faces.m[10], faces.m[8]);
}

// For the statistics: how long it takes him to lean on the wall that he has come to, and how often he leaves it for a moment.
void countWall(Mind& mind, Bot* bot, bool leans, bool has, double time)
{
    if (!has)
        mind.wallDue = -1.0;
    else if (mind.wallDue < 0.0)
        mind.wallDue = time;
    if (leans == (mind.wallOn >= 0.0))
        return;
    WallStats& s = wallStats(bot->getSide());
    if (leans)
    {
        const bool again = time - mind.wallOff < 3.0;
        ++(again ? s.again : s.times);
        if (!again && mind.wallDue >= 0.0)
            s.waited += time - mind.wallDue;
        mind.wallOn = time;
        return;
    }
    s.seconds += time - mind.wallOn;
    mind.wallOn = -1.0;
    mind.wallOff = time;
}
bool isGassed(const Mind& mind, double time) { return time - mind.gassed < 2.0; }

bool gasAround(Bot* bot, const Vec3& at, Vec3& middle, float& reach)
{
    IAIGameEffector* const effector = static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector);
    return effector && effector->gasAt(at, bot && bot->getPlayer() ? bot->getPlayer()->getPlayer() : 0, middle, reach);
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
    if (mind.hunt.on && !mind.hunt.looks)   // he keeps the place in mind longer than the others
    {
        bool known = false;
        for (std::size_t i = 0; i < mind.threats.size() && !known; ++i)
            known = flat(mind.threats[i].place, mind.hunt.man.place) < 4.0f
                    || (mind.hunt.man.handle != kNobody && mind.threats[i].handle == mind.hunt.man.handle);
        if (!known)
            mind.threats.insert(mind.threats.begin(), mind.hunt.man);
        if (mind.threats.size() > 3)
            mind.threats.resize(3);
    }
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
        mind.tank = kNobody;
        for (std::size_t i = 0; i < mind.threats.size(); ++i)
        {
            const Contact& threat = mind.threats[i];
            const float away = flat(threat.place, at);
            if (!threat.armoured || threat.fell || time - threat.time > 8.0 || away > 220.0f || (mind.tank != kNobody && away > mind.tankAway))
                continue;
            mind.tank = threat.handle;
            mind.tankAway = away;
        }
        if (mind.tank != kNobody)
        {
            mind.tankAims = aimsAt(informationManager->getInformation(mind.tank), at, 45.0f);
            mind.answer = answerTo(own, 2);
            mind.tankReach = reachOfAnswer(own, 2);
        }
        mind.hunter = kNobody;
        for (std::size_t i = 0; i < mind.threats.size() && mind.hunter == kNobody && !mind.hidden.crouched; ++i)
        {
            const Contact& threat = mind.threats[i];
            const float away = flat(threat.place, at);
            if (!threat.armoured || time - threat.time > 5.0 || away > t.Armour_range
                || !clearLine(eyesOf(threat), above(at, kKneeHead), objectOf(threat), own->getAIObject()))
                continue;
            const bool aims = aimsAt(informationManager->getInformation(threat.handle), at, 45.0f);
            if (!mindsTank(aims, away, mind.hasPlace && !mind.arrived && !mind.refuge))
                continue;
            mind.hunter = threat.handle;
            mind.hunterAway = away;
            mind.hunterAims = aims;
            mind.answer = answerTo(own, 2);
            mind.waitUntil = time + t.Armour_wait * (0.6f + 0.8f * personalityOf(bot->getBotId()).patience);
            mind.tankOut = time + outForTank(aims, personalityOf(bot->getBotId()).courage);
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
    if (gasAround(bot, above(at, 1.2f), mind.gas, mind.gasReach))
        mind.gassed = time;
    mind.sawAt = isBlinded(mind, time) ? -1.0f : nearestSeen(bot, at, mind.seen);
    bool sees = mind.sawAt >= 0.0f;
    for (std::size_t i = 0; i < mind.threats.size() && !sees; ++i)
        sees = seesNow(bot, mind.threats[i].handle);
    if (sees)
    {
        if (time - mind.lastSaw > 8.0)
            mind.firstSaw = time;
        mind.lastSaw = time;
    }
    if (sees)
        mind.hunt.idle = time;

    listen(bot, own);
    const Clue* const clue = mind.sawAt < 0.0f && time - mind.lastSaw > 1.5 && mind.pressure.at(time, t.Danger_halfLife) < 0.35f ? clueFor(bot, true) : 0;
    if (clue && bot->getPlayer())
    {
        const Mat4& eyes = *static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation());
        const float aside = wrapped(std::atan2(clue->place.z - at.z, clue->place.x - at.x) - std::atan2(eyes.m[10], eyes.m[8]));
        if (startles(clue->heard, aside, time, mind.startledAt, t.Hear_near))
        {
            mind.startledAt = time;
            mind.startledUntil = time + 1.4 + 0.8 * chance(bot->getBotId(), static_cast<unsigned int>(time), 121);
            ++earStats(bot->getSide()).startled;
            if (t.Log_every > 0.0f)
                say(LogBot, "bot %u: stops and turns round, %.0f degrees: %s %.0f m away", bot->getBotId(), aside * 57.2958f, noiseName(clue->heard.what),
                    clue->heard.away);
        }
    }
    if (sees && mind.startledUntil > 0.0)
    {
        earStats(bot->getSide()).found += time - mind.startledAt < 5.0 ? 1 : 0;
        mind.startledUntil = -1.0;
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
    mind.takenAt = time;
    mind.againAt = -1.0;
    mind.inRoom = false;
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
    // The deck of a ship that lies there is no ground, but his way leads up to it: the foot of a ladder, a dock at its stern.
    const auto aboard = [&](const Vec3& place)
    {
        Vec3 on = place;
        return dry(place) || (!isWet(place, 0.2f) && !isRefused(mind, side, place) && feet.settle(at, on) && flat(on, place) < 1.0f && std::fabs(on.y - place.y) < 1.5f);
    };
    if (plan.hasObjective && plan.route.size() > 1)
    {
        const float along = routeProgress(plan.route, at), there = ashore(plan.route, along, 150.0f, aboard);
        to = routeAt(plan.route, there < 0.0f ? along + 30.0f : there + 2.0f);
        // Where no mesh leads up the bank, settle() takes him to the water before it.
        if (feet.settle(at, to) && (there < 0.0f || aboard(to)) && (flat(at, to) > 2.0f || std::fabs(at.y - to.y) > 2.5f))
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

// Where nothing hides him and the place itself is out of reach from here: some way on along the route of his squad, up a ladder too.
bool goesOn(Information* own, const Task& task, const SquadPlan& plan, Vec3& to)
{
    const Vec3 at = standsAt(own);
    FootNavigator feet(own);
    const IAITerrain* const terrain = static_cast<const IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
    const float along = routeProgress(plan.route, at), end = routeLength(plan.route);
    for (float on = along + std::max(task.radius * 0.55f, 8.0f); plan.route.size() > 1 && on < along + 90.0f; on += 5.0f)
    {
        Vec3 place = routeAt(plan.route, std::min(on, end));
        if (plan.route.size() == 2)         // as the crow flies until the way is known: that goes through the air
            place.y = terrain->getTerrainAltitude(place.x, place.z);
        to = place;
        if (feet.settle(at, to) && flat(to, place) < 3.0f && std::fabs(to.y - place.y) < 2.5f && (flat(at, to) > 3.0f || std::fabs(at.y - to.y) > 2.5f))
            return true;
        if (on >= end)
            break;
    }
    // Nothing but water ahead: on with it. Nobody waits in there.
    to = routeAt(plan.route, std::min(along + std::max(task.radius, 20.0f), end));
    return plan.route.size() > 2 && swims(own) && flat(at, to) > 3.0f;
}

// In the water a boat of ours takes him further than his arms do, wherever he is going.
bool toBoat(BotMain* bot, Information* own, Mind& mind, const Task& task, double time)
{
    unsigned int seat = kNobody;
    Vec3 there = {0.0f, 0.0f, 0.0f};
    if (!crewsServe() || !swims(own) || isPosted(bot) || time < mind.boatNot || !boatFor(bot, seat, there))
        return false;
    setsOutFor(bot, seat, time + 15.0);
    if (sayDue(0xB0A70000u | bot->getBotId(), 10.0))
        say(LogBot, "bot %u: swims to a boat of ours, %.0f m away", bot->getBotId(), flat(standsAt(own), there));
    if (!isPlaced(task))
        return true;                        // on his own he goes there as to any vehicle
    if (!mind.afterBoat || mind.placeTask != task.id || flat(mind.place.at, there) > 1.5f)
        goTo(mind, own, task.id, there, "to the boat", time);
    return true;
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
    if (task.nest)
    {
        goTo(mind, own, task.id, task.place, "to his nest", time);          // docs/bot-snipers.md: there, not somewhere about
        return true;
    }
    // Nobody waits in the water, whatever the others do.
    Vec3 bank = at;
    if (swims(own) && (task.kind == TaskCover || mind.placeTask == task.id) && seekBank(bot, own, mind, plan, bank))
    {
        goTo(mind, own, task.id, bank, "out of the water", time);
        mind.nextSearch = time + 1.0;
        return true;
    }
    if (task.kind == TaskCover && (mind.threats.empty() || mind.hidden.crouched || mind.hidden.prone))
    {
        Vec3 edge = at;
        CoverQuery query = askFor(bot, own, mind, 6.0f);
        if (!mind.threats.empty() && !coverBusy() && coverEdge(query, mind.threats, edge) && flat(at, edge) > 0.5f)
            goTo(mind, own, task.id, edge, "to the end of what hides him", time);
        else
            stay(mind, own, task.id, mind.threats.empty() ? "nothing to hide from" : "hidden already", time);
        return true;
    }
    if (time < mind.nextSearch || coverBusy())
        return false;
    mind.nextSearch = time + 0.5;

    // Some of them into the houses there: to hold the place, or on the last bounds to it.
    const bool holds = task.kind == TaskHold, comes = task.kind == TaskBound && flat(plan.objective, at) < 70.0f;
    if (t.Room_posts > 0.0f && (holds || comes) && plan.hasObjective && !task.high && mind.hunter == kNobody && !swims(own)
        && chance(bot->getBotId(), static_cast<unsigned int>(std::fabs(plan.objective.x) + std::fabs(plan.objective.z)), 179) < t.Room_share)
    {
        if (holds && isInHouse(bot, at, time))
        {
            mind.roomAt = 0.0;              // he is in it already: to a door or a window, not back to where he came in
            stay(mind, own, task.id, "in the house", time);
            return true;
        }
        const Vec3 centre = holds ? plan.objective : routeAt(plan.route, routeProgress(plan.route, at) + task.radius * 0.55f);
        Vec3 house = at;
        if (houseFor(bot, own, plan.objective, centre, holds ? std::max(task.radius, 25.0f) : 16.0f, holds ? 45.0f : 26.0f, time, house))
        {
            goTo(mind, own, task.id, house, "into a house", time);
            return true;
        }
    }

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
        query.centre = task.high ? task.place : query.inSpace ? plan.pole : plan.objective;
        query.within = task.radius;
        if (!task.high)
            query.anchors.push_back(plan.objective);
        query.anchors.push_back(task.place);
        if (flat(at, query.centre) < task.radius && (!task.high || std::fabs(at.y - task.place.y) < 1.5f))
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
    if (task.high && !((any || poor) && found.spot.view))
    {
        goTo(mind, own, task.id, task.place, "up there, from where one sees", time);         // a place that hides him from everything is none for him
        return true;
    }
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
    else if (open && goesOn(own, task, plan, point))
        goTo(mind, own, task.id, point, "on along the way, no cover found", time);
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

std::vector<Barrage> barrages;

// The salvo that comes down where he stands; in a house there is none.
const Barrage* underBarrage(const Vec3& at, double time, float reach)
{
    for (std::size_t i = 0; i < barrages.size(); ++i)
        if (barrages[i].lasts(time) && flat(at, barrages[i].middle) < reach)
            return isShelter(at) ? 0 : &barrages[i];
    return 0;
}

bool isRoofed(const Vec3& at, double time)
{
    for (std::size_t i = 0; i < barrages.size(); ++i)
        if (barrages[i].lasts(time) && flat(at, barrages[i].middle) < tuning().Dive_clear)
            return isShelter(at);
    return false;
}

// Out of the reach of the charges of his own side, on the side he is on, or the next where he can stand.
bool getsClear(Information* own, Mind& mind, double time)
{
    static const float turns[] = {0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 1.6f, -1.6f, 2.4f, -2.4f};
    const Vec3 at = standsAt(own);
    const float from = std::atan2(at.z - mind.clearOf.z, at.x - mind.clearOf.x);
    FootNavigator feet(own);
    // Into a house, when one is nearer than the edge of it.
    if (mind.shells)
        for (int i = 0; i < 36; ++i)
        {
            const float angle = from + 0.5235988f * (i % 12), metres = 4.0f + 5.0f * (i / 12);
            Vec3 to = {at.x + std::cos(angle) * metres, at.y, at.z + std::sin(angle) * metres};
            if (!takesRoof(metres, mind.clearMetres - flat(at, mind.clearOf)) || !feet.settle(at, to) || flat(to, at) > metres + 2.0f
                || !isShelter(to))
                continue;
            mind.place = Place();
            mind.place.at = to;
            mind.place.spot.way = metresTo(at, to);
            take(mind, own, mind.placeTask, "under a roof, out of the artillery", time);
            mind.refuge = true;
            return true;
        }
    for (std::size_t i = 0; i < sizeof(turns) / sizeof(turns[0]); ++i)
    {
        const float angle = from + turns[i], metres = mind.clearMetres + 4.0f;
        Vec3 to = {mind.clearOf.x + std::cos(angle) * metres, at.y, mind.clearOf.z + std::sin(angle) * metres};
        if (!feet.settle(at, to) || flat(to, mind.clearOf) < mind.clearMetres + 0.5f)
            continue;
        mind.place = Place();
        mind.place.at = to;
        mind.place.spot.way = metresTo(at, to);
        take(mind, own, mind.placeTask, mind.clearWhy, time);
        mind.refuge = true;
        return true;
    }
    return false;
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
        if (mind.afterBoat || mind.hunt.on)
            return;                         // beside the boat, or whoever hides: not at the place his squad gave him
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
    if (mind.hunt.on)
    {
        refuse(mind, time);
        stopHunt(bot, mind.hunt, "cannot get there");
        mind.placeTask = -1;
        return;
    }
    if (mind.afterBoat)
    {
        mind.afterBoat = false;             // the boat drives off, or lies where he does not get: on to where he was going
        mind.boatNot = time + 20.0;
        mind.placeTask = -1;
        return;
    }
    forsake(bot->getSide(), mind.place.at, bot->getBotId());
    refuse(mind, time);
    if (mind.placeTask == task.id)
        report(bot, task.id, ReportFailed, "no way");
    stay(mind, own, mind.placeTask, "stays where he got", time);
}

// ---- behind it

// What he hides from there: whoever presses him most, or the side he watches.
bool facesWhat(const Mind& mind, const Task& task, const Vec3& at, Contact& against)
{
    if (mind.inRoom && mind.sawAt < 0.0f && flat(at, mind.room.stand) < 2.5f)
    {
        against = Contact();                // through that door they come
        against.place = mind.room.beyond;
        against.sure = false;
        return true;
    }
    if (!mind.threats.empty())
    {
        against = mind.threats[0];
        return true;
    }
    against = Contact();
    against.place = task.look;
    against.sure = false;
    return flat(task.look, at) > 5.0f && (task.look.x != 0.0f || task.look.z != 0.0f);
}

const float kNear = 5.5f;                   // metres from the place that hides him to the wall he uses: CoverStance.cpp

// He knows of a tank, and has what it takes.
bool huntsTank(const Mind& mind) { return tuning().Armour_hunts > 0.0f && mind.tank != kNobody && mind.answer >= tuning().Armour_answer; }
// And it is near enough for it.
bool getsTank(const Mind& mind) { return huntsTank(mind) && mind.tankAway < mind.tankReach * 1.05f; }

void settleBehind(BotMain* bot, Information* own, Mind& mind, const Task& task, float pressure, double time)
{
    const Vec3 at = standsAt(own);
    const unsigned int id = bot->getBotId();
    Contact against;
    const bool leaves = mind.act == ActBoard || mind.act == ActAssist || mind.act == ActRefuge || mind.act == ActEvade;
    if (!mind.hasPlace || !mind.arrived || leaves || swims(own) || !facesWhat(mind, task, at, against))
    {
        mind.stance = Stance();
        mind.behind = mind.out = false;
        return;
    }
    const Stance& now_ = mind.stance;
    const float x = against.place.x - now_.home.x, z = against.place.z - now_.home.z;
    const float turned = std::fabs(wrapped(std::atan2(z, x) - std::atan2(now_.against.z - now_.home.z, now_.against.x - now_.home.x)));
    // The place he came to, also when the wall he has gone on to is a few steps from it.
    const Vec3 home = flat(at, mind.place.at) < 2.3f ? mind.place.at : now_.looked >= 0.0 && flat(at, now_.home) < 2.3f ? now_.from : at;
    const bool other = now_.looked < 0.0 || flat(now_.from, home) > 0.6f;
    if (other || (turned > 0.3f && time - now_.looked > 0.5) || time - now_.looked > 5.0)
    {
        const StanceKind before = mind.stance.kind;
        mind.stance = stanceAt(own, home, against, chance(id, mind.turns, 101), tuning().Cover_poses > 0.0f ? bot->getPlayer()->leansFor() : 0.0f);
        if (tuning().Log_every > 0.0f && (other || before != mind.stance.kind))
        {
            const Stance& s = mind.stance;
            char back[80] = "";
            if (s.wall.has)
                std::snprintf(back, sizeof(back), ", his back to %s wall %.2f m off that faces %.0f", s.wall.high ? "a" : "a low", s.wall.metres, s.wall.faces * 180.0f / kPi);
            say(LogBot, "bot %u: behind it, %s%s, %.1f m to the side%s%s, waits looking %.0f degrees off %s%s; at %.1f/%.1f/%.1f against %.0f/%.0f/%.0f", id, stanceName(s.kind),
                s.kind != StanceNone ? "" : mind.hidden.crouched || mind.hidden.standing ? " (it hides him, no end near)" : " (in the open)",
                flat(s.home, s.out), s.lean != 0.0f ? " and leans" : "", back, std::fabs(wrapped(s.open - std::atan2(z, x))) * 180.0f / kPi,
                mind.threats.empty() ? "his side" : "them", s.blind ? ", a wall all around" : "", s.home.x, s.home.y, s.home.z, against.place.x,
                against.place.y, against.place.z);
        }
        if (other)
        {
            mind.out = false;
            mind.turnAt = time + 0.4 + 0.8 * chance(id, mind.turns, 103);
        }
    }
    // They have moved, or he has come to the middle of a long wall: along it to where it ends.
    if (mind.stance.kind == StanceNone && !mind.inRoom && !mind.threats.empty() && (mind.hidden.standing || mind.hidden.crouched) && time > mind.edgeAt + 2.0
        && task.kind != TaskWork && !task.nest && mind.hunter == kNobody && pressure < 0.6f && !coverBusy())
    {
        mind.edgeAt = time;
        Vec3 edge = at;
        CoverQuery query = askFor(bot, own, mind, 7.0f);
        if ((task.kind == TaskHold || task.kind == TaskCapture) && task.radius > 1.0f)
        {
            query.bounded = true;
            query.centre = squadPlan(bot, own).objective;
            query.within = task.radius;
        }
        if (coverEdge(query, mind.threats, edge) && flat(edge, at) > 0.5f && !isRefused(mind, bot->getSide(), edge))
        {
            const bool refuge = mind.refuge;
            goTo(mind, own, mind.placeTask, edge, "to the end of what hides him", time);
            mind.refuge = refuge;
            mind.behind = mind.out = false;
            return;
        }
    }
    mind.behind = mind.stance.kind != StanceNone && flat(at, mind.stance.home) < kNear;
    if (!mind.behind || !(tuning().Cover_peeks > 0.0f))
    {
        mind.out = false;
        return;
    }
    const Personality& person = personalityOf(id);
    PeekFacts facts;
    facts.contact = !mind.threats.empty();
    facts.unseen = facts.contact ? static_cast<float>(time - mind.threats[0].time) : 100.0f;
    facts.pressure = pressure;
    facts.patience = person.patience;
    facts.courage = person.courage;
    const bool hot = pressure > 0.35f + 0.45f * person.courage || mind.hunter != kNobody;
    if (getsTank(mind) && !hot && !mind.out && time >= mind.tankOut)
    {
        mind.out = true;                    // for a shot at it, and in again
        mind.turnAt = time + 3.5;
        mind.tankOut = time + 3.5 + outForTank(mind.tankAims, person.courage);
    }
    if (task.nest && !hot && time >= mind.turnAt)
        mind.out = true;                    // docs/bot-snipers.md: he is there to look, and down again when they shoot at him
    else if (mind.out ? hot || time >= mind.turnAt : time >= mind.turnAt && !hot)
    {
        mind.out = !mind.out;
        const float turn = chance(id, ++mind.turns, 109);
        if (mind.inRoom && mind.sawAt < 0.0f)
        {
            const Clue* const clue = clueFor(bot, true);
            const bool steps = clue && time - clue->heard.last < 4.0;
            mind.turnAt = time + (mind.out ? glanceOut(steps, pressure, turn) : glanceIn(steps, pressure, turn, tuning().Room_looks));
        }
        else
            mind.turnAt = time + (mind.out ? looksOut(facts, turn) : staysIn(facts, turn));
    }
}

// Back behind it, for so long.
void goesIn(Mind& mind, double until)
{
    mind.out = false;
    mind.turnAt = std::max(mind.turnAt, until);
}

// ---- fire at where one was

// What he fights men with, whatever he holds now; -1 without it.
int gunOf(Information* own)
{
    int best = -1;
    float most = 0.0f;
    for (int i = 0; i < countOfWeapons(own); ++i)
    {
        WeaponInfo* const one = weaponOf(own, i);
        if (!one || one->getWeaponType() != 0 || one->getIsThrown() || one->getAmmo() == 0 || one->getWeaponActivate() == io::PINone
            || one->getMaxRange() < 15.0f || !(static_cast<float>(one->getStrength(0)) > most))
            continue;
        most = static_cast<float>(one->getStrength(0));
        best = i;
    }
    return best;
}

bool isFriendNear(Bot* bot, const Vec3& from, const Vec3& to, float metres)
{
    const float x = to.x - from.x, y = to.y - from.y, z = to.z - from.z, length = std::sqrt(x * x + y * y + z * z);
    if (length < 1.0f)
        return false;
    const std::vector<IAIPlayer*>& all = static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)->getAllPlayers();
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        IAIPlayer* const one = all[i];
        IAIObject* const object = one && one != bot->getPlayer() && one->getSide() == bot->getSide() && one->getIsAlive() ? one->getCurrentVehicle() : 0;
        if (!object)
            continue;
        const Vec3& at = object->getPosition();
        const float along = ((at.x - from.x) * x + (at.y - from.y) * y + (at.z - from.z) * z) / length;
        if (along < 0.5f || along > length + 4.0f)
            continue;
        const float share = along / length;
        const float dx = from.x + x * share - at.x, dy = from.y + y * share - at.y, dz = from.z + z * share - at.z;
        if (dx * dx + dy * dy + dz * dz < metres * metres * (1.0f + along * 0.02f))
            return true;
    }
    return false;
}

// Whether it is worth it now, and at whom.
// A thing of theirs that the mod points out (armor.aiTarget 1, or a radar beacon with radarAITarget 1): he sees it before him, and nobody of his own is
// near the line to it. What his rifle does nothing to he leaves alone after a while.
bool shootsThing(BotMain* bot, Information* own, Mind& mind, double time)
{
    const float within = tuning().Object_within;
    if (!(within > 0.0f) || time < mind.thingNot || !bot->getPlayer())
        return false;
    mind.thingNot = time + 0.7 + 0.3 * chance(bot->getBotId(), mind.turns, 127);
    WeaponInfo* const gun = weaponOf(own, gunOf(own));
    if (!gun || gun->getExplosionRadius() > 0.0f || roundsOf(gun) < 4)
        return false;
    std::vector<ThingToShoot> things;
    IAIGameEffector* const effector = static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector);
    effector->thingsNear(bot->getPlayerId(), std::min(within, gun->getMaxRange()), things);
    const Vec3 at = standsAt(own), eyes = above(mind.behind ? mind.stance.eyes : at, mind.behind && mind.stance.shows == Crouching ? kKneeEyes : kEyes);
    const float* const looks = static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation())->m;
    for (std::size_t i = 0; i < things.size(); ++i)
    {
        const ThingToShoot& thing = things[i];
        const Vec3& one = thing.at;
        const float x = one.x - eyes.x, y = one.y - eyes.y, z = one.z - eyes.z, away = std::sqrt(x * x + y * y + z * z);
        Vec3 hit = one;
        if ((thing.id == mind.thingLeft && time < mind.thingLeftUntil) || away < 1.0f || x * looks[8] + y * looks[9] + z * looks[10] < 0.64f * away
            || (hitsBefore(eyes, one, own->getAIObject(), hit) && flat(hit, one) + std::fabs(hit.y - one.y) > 0.35f + thing.radius)
            || effector->smokeHides(eyes, one) || isFriendNear(bot, eyes, one, 1.6f))
            continue;
        if (thing.id != mind.thing || thing.health < mind.thingHealth - 0.01f)
            mind.thingBursts = 0;
        if (mind.thingBursts == 0 || time - mind.thingAsked > 4.0)
            mind.thingSince = mind.thingBursts == 0 && thing.id == mind.thing && thing.health >= mind.thingHealth - 0.01f && time - mind.thingAsked <= 4.0 ? mind.thingSince : time;
        mind.thingAsked = time;
        mind.thingRadius = thing.radius;
        mind.thing = thing.id;
        mind.thingHealth = thing.health;
        if (leavesThing(mind.thingBursts, time - mind.thingSince))
        {
            mind.thingLeft = thing.id;
            mind.thingLeftUntil = time + 60.0;
            say(LogBot, "bot %u: leaves %s alone: his %s does nothing to it", bot->getBotId(), thing.name.c_str(), gun->getName().c_str());
            continue;
        }
        mind.suppressFrom = mind.burstAt = time;
        mind.suppressUntil = time + 1.4;
        mind.suppressNot = std::max(mind.suppressNot, time + 1.4);
        mind.fireAt = mind.fireOn = one;
        mind.covers = mind.belt = mind.pulls = false;
        mind.exact = true;
        say(LogBot, "bot %u: fires at %s, %.0f m away, %.0f left of it, with %s", bot->getBotId(), thing.name.c_str(), away, thing.health, gun->getName().c_str());
        return true;
    }
    return false;
}

bool suppresses(BotMain* bot, Information* own, Mind& mind, float pressure, double time)
{
    if (time < mind.suppressUntil)
        return true;
    mind.exact = false;
    if (pressure < 0.5f && mind.sawAt < 0.0f && shootsThing(bot, own, mind, time))
        return true;
    if (!(tuning().Suppress_active > 0.0f) || time < mind.suppressNot || pressure > 0.6f
        || mind.sawAt >= 0.0f || (mind.hasPlace && !mind.arrived))
        return false;
    std::vector<Contact> aims = mind.threats;
    Contact round;
    const bool flanked = mateGoesTo(bot, round);
    if (flanked)
        aims.insert(aims.begin(), round);
    if (aims.empty())
        return false;
    mind.suppressNot = time + 0.45;         // asked again then
    WeaponInfo* const gun = weaponOf(own, gunOf(own));
    if (!gun)
        return false;
    const WeaponRole role = gun->getUse().role;
    SuppressGun fits;
    fits.belt = role == WRSupport || (gun->getMaxAmmoInMag() >= 60 && gun->getMaxRange() > 60.0f);
    fits.fit = (role == WRUndeclared || role == WRDefault || role == WRSupport) && gun->getMaxAmmoInMag() >= 15 && gun->getMaxRange() >= 40.0f
               && !gadget::sniper(bot, gun);
    fits.range = gun->getMaxRange();
    const unsigned int id = bot->getBotId();
    const Vec3 at = standsAt(own);
    const bool covers = coversOthers(bot);
    const Vec3 from = above(mind.behind ? mind.stance.eyes : at, mind.behind && mind.stance.shows == Crouching ? kKneeEyes : kEyes);
    for (std::size_t i = 0; i < aims.size(); ++i)
    {
        const Contact& threat = aims[i];
        if (!threat.soldier && threat.armoured)
            continue;
        SuppressFacts facts;
        facts.unseen = static_cast<float>(time - threat.time);
        facts.away = flat(threat.place, at);
        facts.sure = threat.sure;
        facts.flanked = flanked && i == 0;
        facts.covers = covers || facts.flanked;
        const Vec3 aim = above(threat.place, threat.soldier ? 1.15f : 1.6f);
        Vec3 hit = aim;
        // Into what he has gone behind: that is close to him, not close to the muzzle.
        const bool stopped = hitsBefore(from, aim, own->getAIObject(), hit);
        facts.clear = !stopped || (flat(hit, aim) < 4.0f && flat(hit, from) > 5.0f);
        if (!facts.clear)
            continue;
        facts.blocked = isFriendNear(bot, from, aim, 1.3f);
        facts.left = static_cast<float>(roundsOf(gun)) / std::max(gun->getMaxAmmoInMag(), 1);
        facts.heat = gun->usesHeat() ? gun->getHeat() : 0.0f;
        const float seconds = suppressFor(facts, fits, gun->getUse().suppress.shortest, gun->getUse().suppress.longest, personalityOf(id).discipline);
        if (!(seconds > 0.0f))
            continue;
        mind.suppressFrom = time;
        mind.suppressUntil = time + seconds;
        mind.suppressNot = time + seconds + (facts.covers || fits.belt ? 1.2 : 4.0) + 3.0 * chance(id, mind.turns, 113);
        mind.fireAt = mind.fireOn = aim;
        mind.covers = facts.covers;
        mind.belt = fits.belt;
        mind.burstAt = time;
        mind.pulls = false;
        if (tuning().Log_every > 0.0f)
            say(LogBot, "bot %u: fires at where %s was, %.0f m away, %.1f s ago, for %.1f s with %s%s%s", id, threat.sure ? "one" : "fire came from, somebody",
                facts.away, facts.unseen, seconds, gun->getName().c_str(), facts.flanked ? ", one goes round to him" : covers ? ", the others move" : "", stopped ? ", into his cover" : "");
        return true;
    }
    return false;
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

// He has a place behind something, with or without an edge to look round.
bool backsUp(const Mind& mind, const Vec3& at)
{
    return mind.behind || (mind.arrived && mind.stance.looked > 0.0 && mind.stance.wall.has && flat(at, mind.stance.home) < kNear);
}

void setLegs(BotMain* bot, Information* own, Mind& mind, const Task& task, double time)
{
    const Tuning& t = tuning();
    const bool onWay = mind.hasPlace && !mind.arrived;
    mind.walks = false;
    const bool shows = mind.act == ActPeek || mind.act == ActSuppress || mind.act == ActSnipe || mind.act == ActClose || (mind.act == ActFire && !mind.prey.byHand);
    if (mind.act == ActBlind)
    {
        const bool gas = isGassed(mind, time);
        // Out of the gas the shortest way that does not lead to them; blinded, a few steps back at most.
        const Vec3 at = standsAt(own);
        if (time >= mind.stepUntil)
        {
            mind.stepUntil = time + (gas ? 1.5 : 60.0);
            mind.step = at;
            float best = 1e9f;
            FootNavigator feet(own);
            for (int i = 0; i < 12; ++i)
            {
                const float angle = 0.5235988f * i, metres = gas ? mind.gasReach + 2.5f : 2.2f;
                const Vec3& round = gas ? mind.gas : at;
                Vec3 to = {round.x + std::cos(angle) * metres, at.y, round.z + std::sin(angle) * metres};
                if (gas ? !feet.settle(at, to) : !feet.straight(at, Vec3(to), to))
                    continue;
                const float near = mind.threats.empty() ? 50.0f : std::min(flat(mind.threats[0].place, to), 50.0f);
                const float cost = flat(at, to) - near * 0.3f;
                if (cost < best)
                {
                    best = cost;
                    mind.step = to;
                }
            }
        }
        mind.walks = flat(at, mind.behind && !gas ? mind.stance.home : mind.step) > 0.4f;
        mind.to = mind.behind && !gas ? mind.stance.home : mind.step;
    }
    else if (mind.act == ActGo || mind.act == ActRefuge)
    {
        mind.walks = onWay;
        mind.to = mind.place.at;
    }
    else if ((mind.behind && (shows || mind.act == ActWork)) || (backsUp(mind, standsAt(own)) && (mind.act == ActDuck || mind.act == ActWatch)))
    {
        // A step out past the edge, and back.
        const Vec3& to = shows ? mind.stance.out : mind.stance.home;
        mind.walks = (mind.stance.kind == StanceLeft || mind.stance.kind == StanceRight || mind.stance.wall.has || flat(standsAt(own), to) > 0.5f)
                     && flat(standsAt(own), to) > 0.13f && mind.act != ActWork;
        mind.to = to;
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
    in.lies = mind.pose == Prone;
    in.hiding = mind.act == ActDuck || (mind.act == ActWatch && !mind.threats.empty() && pressure > 0.3f);
    for (std::size_t i = 0; i < mind.threats.size(); ++i)
        in.armour = in.armour || mind.threats[i].armoured;
    int wanted = -1;                        // as the plan asks
    const bool shelled = isShelled(mind, time) && mind.hunter == kNobody;
    const bool aside = mind.stance.kind == StanceLeft || mind.stance.kind == StanceRight;
    if (mind.act == ActDive || (shelled && mind.act == ActFire && !mind.prey.byHand))
        wanted = Prone;
    else if (mind.act == ActBlind)
        wanted = mind.walks && isGassed(mind, time) ? Standing : Crouching;
    else if (mind.behind && (mind.act == ActPeek || mind.act == ActSuppress || (aside && mind.act == ActFire && !mind.prey.byHand)))
        wanted = mind.act == ActFire ? seeingPosture(own, mind.prey, mind.stance.shows) : mind.stance.shows;
    else if (mind.act == ActSnipe)
        wanted = aimPosture(bot);
    else if (mind.act == ActClose || (mind.act == ActRefuge && mind.shells))
        wanted = Standing;                  // he has to come round to him, fast
    else if (mind.act == ActSuppress)
        wanted = in.threat > rules.lieFrom && mind.belt ? Prone : Crouching;
    else if (mind.behind && mind.stance.hides == Standing && pressure < 0.35f && (mind.act == ActDuck || mind.act == ActWatch))
        // Upright with his back to a high wall, or down on a knee: each as he likes.
        wanted = chance(bot->getBotId(), static_cast<unsigned int>(std::fabs(mind.stance.home.x) * 3.0f), 107) < 0.6f ? Standing : Crouching;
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
    else if (mind.act == ActWork)
        wanted = gearPosture(bot);
    else if (mind.act == ActGo || mind.act == ActRefuge || mind.act == ActDuck || mind.act == ActWatch)
        wanted = posture(in, rules);
    // Up there he is seen from afar: down on a knee, as long as he still sees what he is there for.
    const Task task = taskOf(bot);
    if (task.high && mind.arrived && !mind.walks && wanted == Standing && (mind.act == ActWatch || mind.act == ActPeek || mind.act == ActDuck)
        && clearLine(above(at, kKneeEyes), task.look, own->getAIObject()))
        wanted = Crouching;
    // Nobody changes posture twice a second; into the dirt at once.
    const bool atOnce = mind.act == ActDive || shelled || (mind.walks && wanted == Standing && !mind.behind);
    if (wanted != mind.pose && (atOnce || time - mind.poseAt > (mind.behind ? 0.45 : 0.9)))
    {
        if (task.high && mind.arrived && !mind.walks && wanted >= 0 && tuning().Log_every > 0.0f)
            say(LogBot, "bot %u: keeps the lookout, %s, at %.0f/%.0f/%.0f, looks to %.0f/%.0f", bot->getBotId(), postureName(wanted), at.x, at.y, at.z,
                task.look.x, task.look.z);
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
    if (!vehicle || (handle == mind.vehicleNot && time < mind.vehicleNotUntil) || keepsOff(bot, vehicle) || isPosted(bot)
        || static_cast<float>(bot->getPlayer()->getId()) == tuning().Observer_holds)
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
        // Nor for the boat that he swims to.
        if (skill == SkillBoard && mind.afterBoat && task.kind != TaskBoard && wantedSeat(bot->getBotId()) != kNobody
            && (!available(behaviours[i], bot) || behaviours[i]->targetOf(bot->getBotId()) != wantedSeat(bot->getBotId())))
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
    const bool low = mind.hidden.crouched || mind.hidden.prone || mind.behind;     // or a step away from it
    const bool exposed = contact && !low;
    const bool blind = isBlinded(mind, time), gassed = isGassed(mind, time);
    const bool fighting = mind.act == ActFire;
    const bool reacted = mind.firstSaw >= 0.0
                         && (time - mind.firstSaw >= difficultyOf(bot->getSide()).reaction || pressure > 0.1f);
    // docs/bot-snipers.md: with his rifle he aims by himself; from the hip only at arm's length.
    const bool snipes = reacted && time >= mind.startledUntil && !blind && !gassed && !swims(own)
                        && (!task.nest || !mind.hasPlace || mind.arrived || (low && pressure < 0.35f) || aimsOnTheWay(mind.sawAt, pressure)) && marksOne(bot, own, pressure, mind.arrived || !mind.hasPlace, exposed && pressure > 0.1f);
    const bool canFire = fire >= 0 && reacted && prey.handle != kNobody && !prey.charge && !blind
                         && !(prey.precise && prey.away > 12.0f)
                         && (!gassed || prey.away < t.Blind_gas)
                         && time - prey.seen < (fighting ? t.Fight_lostAfter : 1.2f)
                         && (prey.byHand || prey.away < prey.reach * 1.05f)
                         && (time > mind.fireNot || prey.away < (mind.fireNotAt == kNobody ? t.Fight_walking : 20.0f)
                             || (mind.fireNotAt != kNobody && mind.fireNotAt != prey.handle));
    const bool plants = fire >= 0 && prey.charge && !blind && !gassed && brain::plants(bot, informationManager->getInformation(prey.handle));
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
    // Blinded he is behind something or on his knees; out of the gas he runs, whoever sees him.
    if (gassed && !fleeing)
        choices.add(ActBlind, LevelSurvive, 0.96f, "tear gas");
    else if (blind && !fleeing && !(mind.shells && onWay && mind.refuge))
        choices.add(ActBlind, LevelSurvive, 0.98f, "a flash");
    // From under the artillery he runs, stunned or not, whoever shoots at him.
    const bool runs = mind.shells && onWay && mind.refuge && !fleeing;
    if (runs && !isShelled(mind, time))
        choices.add(ActRefuge, LevelSurvive, 1.5f, "out from under the artillery");
    if (plants)
        choices.add(ActCharge, hunted || bot->isC4Placed() || mind.act == ActCharge ? LevelSurvive : LevelTask, mind.act == ActCharge ? 0.96f : 0.95f, "a charge for a vehicle", fire);     // on his way there he does not turn back for bullets
    if (hunted && !fleeing)
    {
        // A tank has him: out of its sight at a run. Nobody lies down or stands there for it.
        const bool soon = going && mind.place.spot.hidesCrouched && runsOn(flat(mind.place.at, standsAt(own)), pressure);
        const float run = strikes && (low || !mind.hunterAims || mind.hunterAway > 45.0f) ? 0.8f : 0.94f;
        if (strikes)
            choices.add(ActFire, LevelSurvive, 0.87f, "a launcher for the tank", fire);
        if (soon)
            choices.add(ActGo, LevelSurvive, run, "a tank has him in its sights, cover is near");
        else
            choices.add(ActRefuge, LevelSurvive, run, "a tank has him in its sights");
    }
    const bool shelled = isShelled(mind, time) && !fleeing && !hunted;
    if (shelled && (!canFire || runs))
        choices.add(ActDive, LevelSurvive, 0.97f, "a shell burst close by");
    if (shelled && canFire && !runs)
        choices.add(ActFire, LevelSurvive, 0.97f, "shelled, an enemy in sight", fire);
    // Somebody stands before him: whoever turns his back on him now, or ducks, is dead.
    const bool close = reacted && !swims(own) && !fleeing && !hunted && fightsClose(bot, own, blind || time < mind.startledUntil - 0.4, time);
    if (close)
        choices.add(ActClose, LevelSurvive, 0.999f, "a man right before him");
    // Under a heavy machine gun he is down first, whoever stands there: only at arm's length does he shoot it out.
    const bool scope = snipes && !fleeing && !hunted && !shelled && pressure < nerve + 0.25f;
    if (scope && mind.sawAt < t.Danger_selfDefence && !(mind.sawAt >= 0.0f && mind.sawAt < t.Sniper_close))
        choices.add(ActSnipe, LevelSurvive, 0.92f, "one in his scope");
    else if (canFire && mind.sawAt >= 0.0f && mind.sawAt < t.Danger_selfDefence)
        choices.add(ActFire, LevelSurvive, 0.9f - (mind.sawAt > 12.0f ? 0.35f * curve(pressure, 0.75f, 1.0f) : 0.0f), "an enemy is close", fire);
    if (springsTrap(bot) && !fleeing)
        choices.add(ActWork, LevelSurvive, 0.93f, "somebody is on his charge");
    if (onWay && mind.refuge)
        choices.add(ActRefuge, LevelSurvive, 0.8f, "on his way to cover");
    else if (exposed && !going && !close)
        // Whoever turns his back on a man who sees him gets shot: then only under heavy fire.
        choices.add(ActRefuge, LevelSurvive, curve(pressure, canFire ? nerve + 0.25f : nerve, canFire ? 1.1f : 0.95f),
                    "under fire in the open");
    if (exposed && going && !task.hurry && !close && pressure > nerve + 0.25f && flat(mind.place.at, standsAt(own)) > 12.0f)
        choices.add(ActRefuge, LevelSurvive, curve(pressure, nerve, 0.95f), "under fire on the way, the place is far");
    // Only lying hides him here: he does not wait for them to come round, he crawls to where he can kneel.
    const bool flatOnly = mind.hidden.prone && !mind.hidden.crouched && !mind.hidden.standing && !mind.behind && !swims(own);
    if (flatOnly && !onWay && !hunted && !fleeing && mind.act == ActDuck && time - mind.since > 2.0 && pressure > 0.3f)
        choices.add(ActRefuge, LevelSurvive, std::max(pressure, 0.6f) + 0.1f, "crawls out of their fire");
    if (low && !runs && !(task.hurry && going) && pressure > ducksFrom(nerve, mind.act == ActDuck) && ducksOnWay(onWay ? flat(mind.place.at, standsAt(own)) : -1.0f)
        && !(flatOnly && onWay && flat(mind.place.at, standsAt(own)) < 13.0f))
        choices.add(ActDuck, LevelSurvive, pressure, "too much fire");
    else if (exposed && !going && pressure > nerve + 0.15f
             && flat(mind.threats[0].place, standsAt(own)) > t.Posture_lieFrom)
        choices.add(ActDive, LevelSurvive, pressure * 0.7f, "under fire, nothing to hide behind");

    // The task.
    if (time < mind.startledUntil && mind.sawAt < 0.0f && !blind && !gassed && !fleeing && !hunted && !swims(own))
        choices.add(ActWatch, LevelTask, 0.88f, "somebody close by");
    if (time < mind.duckUntil && low)
        choices.add(ActDuck, LevelTask, 0.74f, "between two bursts");
    // Before anything else he is about: a launcher that is loaded, and a tank that does not have him.
    const bool hunts = getsTank(mind);
    if (hunts && strikes && !hunted && !fleeing && !shelled && strikesNow(mind.tankAims, mind.tankAway, low) && (low || pressure < nerve + 0.3f))
        choices.add(ActFire, LevelSurvive, 0.88f, "a launcher for a tank that does not have him", fire);
    if (time < mind.waitUntil && low && !hunted && !(hunts && (!mind.tankAims || (mind.behind && mind.out))))
        choices.add(strikes ? ActFire : ActDuck, LevelTask, 0.85f, strikes ? "a launcher for the tank" : "a tank is about",
                    strikes ? fire : -1);
    // On his way: a few shots at whoever shows himself, unless he is under heavy fire, then on.
    const bool stops = canFire && going && !task.hurry && !(task.nest && prey.away > 30.0f && pressure < 0.15f) && prey.away < stopsWithin(t.Fight_stop, prey.soldier ? prey.best : 0.0f) && pressure < nerve + 0.2f;
    if (canFire && !(task.nest && going && !stops))
        choices.add(ActFire, LevelTask, stops ? 0.86f : 0.68f + 0.04f * person.drive,
                    stops ? "a few shots on the way" : "an enemy in sight", fire);
    // On his way he shoots at whoever is a danger to him; in his place at anybody he sees.
    if (scope)
        choices.add(ActSnipe, LevelTask, onWay ? 0.87f : 0.93f, onWay ? "a shot on the way" : "one in his scope");
    if (board >= 0 && task.kind == TaskBoard)
        choices.add(ActBoard, LevelTask, mind.waitsShells ? 0.0f : 0.9f, "his seat", board);
    else if (board >= 0 && mind.afterBoat && behaviours[board]->targetOf(bot->getBotId()) == wantedSeat(bot->getBotId()))
        choices.add(ActBoard, LevelTask, 0.9f, "the boat beside him", board);
    else if (board >= 0 && !task.nest && !(task.high && isPlaced(task)))       // who keeps something in sight from there stays there
        choices.add(ActBoard, LevelTask, boarding(bot, own, mind, behaviours[board], plan, pressure, time), "a vehicle", board);
    if (isPlaced(task))
    {
        if (going)
            choices.add(ActGo, LevelTask,
                        (task.hurry ? 0.95f : task.kind == TaskBound || task.kind == TaskTravel || mind.hunt.on ? 0.8f : task.kind == TaskWork ? 0.87f : exposed ? 0.78f : 0.6f)
                            * (0.9f + 0.1f * person.discipline),
                        mind.placeWhy);
        if (task.kind == TaskWork && isAtWork(bot) && !going)
            choices.add(ActWork, LevelTask, 0.9f, "his work");
        choices.add(ActWatch, LevelTask, mind.waitsShells ? 0.84f : 0.35f, mind.waitsShells ? "artillery on his way" : taskName(task.kind));
        if (mind.sawAt < 0.0f && !blind && !gassed && gadget::throws(bot))
            choices.add(ActWatch, LevelTask, 0.86f, "a throw first");
        else if (!blind && !gassed && pressure < 0.4f && gadget::lobsAtGroup(bot))
            choices.add(ActWatch, LevelTask, 0.9f, "a shell for all of them");
    }
    else if (best >= 0)
        choices.add(ActOriginal, LevelTask, 0.45f, "no task", best);
    if (!canFire && !blind && !gassed && !fleeing && suppresses(bot, own, mind, pressure, time))
        choices.add(ActSuppress, LevelTask, mind.exact ? 0.87f : mind.covers ? 0.82f : 0.7f, mind.exact ? "a thing to shoot at" : mind.covers ? "the others move" : "where one was");
    if (mind.behind && mind.out && !canFire && !hunted)
        choices.add(ActPeek, LevelTask, hunts ? 0.88f : contact || mind.inRoom ? 0.68f : 0.42f, hunts ? "out for a shot at the tank" : contact ? "a look at them" : "on watch");
    if (help >= 0 && !task.nest && pressure < 0.35f && (mind.sawAt < 0.0f || mind.sawAt > 35.0f))
        choices.add(ActAssist, LevelTask, mind.waitsShells ? 0.0f : going ? 0.82f : 0.66f, "someone needs him", help);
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
    {
        mind.chargeUntil = time + 18.0;
        mind.chargeAt = mind.prey.handle;
    }
    if (act != ActCharge && mind.act == ActCharge)
    {
        Information* const it = informationManager->getInformation(mind.prey.handle);
        say(LogBot, "bot %u: his charge: over after %.1f s, %s, %.0f m from %s: %s", bot->getBotId(), time - mind.since, bot->isC4Placed() ? "it is on" : "not laid",
            it ? flat(it->getPosition(), mind.last) : -1.0f, it ? it->getName().c_str() : "nothing", why);
    }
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
void noteHeld(BotMain* bot, Information* own, const Mind& mind, const Choices& choices, double time)
{
    if (mind.sawAt < 0.0f)
        return;
    const int side = bot->getSide();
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
    WeaponInfo* const gun = prey.handle == kNobody ? weaponOf(own, gunOf(own)) : 0;
    ++held.why[gun && mind.sawAt > reachOf(bot, gun) ? HeldRange : prey.handle == kNobody ? HeldNoTarget : !reacted ? HeldReaction : time - prey.seen >= 1.2 ? HeldSight
               : prey.away >= prey.reach * 1.05f ? HeldRange : HeldPause];
}

// The same for a tank, and one who has a launcher.
void noteTank(BotMain* bot, const Mind& mind)
{
    if (mind.tank == kNobody || mind.answer < tuning().Armour_answer || mind.tankAway > mind.tankReach * 1.2f)
        return;                             // too far off to count
    TankStats& s = tankStats(bot->getSide());
    ++s.all;
    const Prey& prey = mind.prey;
    const bool him = prey.handle != kNobody && !prey.soldier;
    ++s.why[mind.act == ActFire && him ? TankShot : mind.act == ActRefuge ? TankRuns : mind.act == ActDuck ? TankDucks : !seesNow(bot, mind.tank, 1.2) ? TankHidden
            : prey.handle != kNobody && prey.soldier ? TankMan : him && !prey.loaded ? TankReload : him && prey.away >= prey.reach * 1.05f ? TankFar
            : mind.act == ActGo ? TankGoes : TankElse];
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

TankStats& tankStats(int side)
{
    static TankStats stats[3];
    return stats[side == 1 || side == 2 ? side : 0];
}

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
        forgetHunts();
        forgetThrows();
        forgetDetours();
        forgetClues();
        forgetLookouts();
        forgetNests();
        forgetSnipers();
        forgetClose();
        forgetRooms();
        forgetWorld();
        forgetSquads();
    }
    lastTime = time;
    if (time > tidyAt || time < tidyAt - 2.0)
    {
        tidyAt = time + 0.5;
        tidyWorld();
        watchRopes();
    }
    searchLookouts(selfOf(bot));
    searchNests(selfOf(bot));
    searchHouses(selfOf(bot));
    Mind& mind = minds[id];
    if (!controls(bot))
    {
        if (mind.ours)
        {
            dropHunt(id);
            freeCover(id);
            mind = Mind();
            bot->getPlayer()->setCoverPose(coverpose::Pose());
        }
        return VerdictLegacy;
    }
    Information* const own = selfOf(bot);
    if (mind.soldier != bot->getCurrentEquipment())
    {
        dropHunt(id);
        freeCover(id);
        mind = Mind();
        mind.soldier = bot->getCurrentEquipment();
        mind.last = standsAt(own);
        mind.stillSince = time;
    }
    mind.ours = true;
    mind.side = bot->getSide();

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
    mind.hurry = task.hurry;

    follow(bot, own, mind, task, time);
    settleBehind(bot, own, mind, task, pressure, time);
    const bool low = mind.hidden.crouched || mind.hidden.prone || mind.behind;
    // In the house he ran into he is safe, also a step from where the walls were counted.
    const bool housed = time < mind.roofUntil && flat(standsAt(own), mind.roofAt) < 4.0f;
    const float reach = barrageReach(mind.shells, time - mind.outAt, t.Dive_clear);
    if (const Barrage* const salvo = swims(own) || housed ? 0 : underBarrage(standsAt(own), time, reach))
    {
        if (!mind.shells || time > mind.clearUntil)
            say(LogBot, "bot %u: artillery: out of here, %.0f m from the middle of it", id, flat(standsAt(own), salvo->middle));
        mind.clearOf = salvo->middle;
        mind.clearMetres = barrageReach(true, 0.0, t.Dive_clear);
        mind.clearUntil = salvo->last + 9.0;
        mind.clearWhy = "out from under the artillery";
        mind.shells = true;
    }
    const bool clears = time < mind.clearUntil && flat(standsAt(own), mind.clearOf) < mind.clearMetres;
    if (mind.shells && mind.shelledSince < 0.0)
    {
        mind.shelledSince = time;
        mind.shelledAt = standsAt(own);
    }
    const bool roofed = mind.shells && clears && !underBarrage(standsAt(own), time, barrageReach(true, 0.0, t.Dive_clear));
    if (mind.shells && (!clears || roofed))
    {
        say(LogBot, "bot %u: artillery: %s after %.1f s, %.0f m from where it caught him", id, roofed ? "under a roof" : "out of it", time - mind.shelledSince,
            flat(standsAt(own), mind.shelledAt));
        mind.shells = false;
        mind.shelledSince = -1.0;
        mind.outAt = time;
        if (roofed)
        {
            mind.roofAt = standsAt(own);
            mind.roofUntil = time + 15.0;
        }
    }
    const bool waited = mind.waitsShells;
    // Under a roof he stays until it is over.
    mind.waitsShells = housed || isRoofed(standsAt(own), time);
    // Nor does he go in for his order, or a seat, when he has only just got out.
    for (std::size_t i = 0; i < barrages.size() && !clears && placed; ++i)
        mind.waitsShells = mind.waitsShells || (barrages[i].lasts(time) && flat(standsAt(own), barrages[i].middle) < t.Dive_clear + 25.0f && flat(task.place, barrages[i].middle) < t.Dive_clear);
    for (std::size_t i = 0; i < barrages.size() && !clears && mind.hasPlace && !mind.arrived; ++i)
        mind.waitsShells = mind.waitsShells || (barrages[i].lasts(time) && entersBarrage(standsAt(own), mind.place.at, barrages[i].middle, t.Dive_clear));
    if (mind.waitsShells && !waited)
        say(LogBot, "bot %u: artillery: his way leads into it, he waits", id);
    const bool toRoof = mind.shells && mind.refuge && !mind.arrived && isShelter(mind.place.at);
    if (clears && !toRoof && (!mind.refuge || mind.arrived || flat(mind.place.at, mind.clearOf) < mind.clearMetres))
        getsClear(own, mind, time);
    if (mind.refuge && mind.arrived && time > mind.clearUntil && (!low || (pressure < 0.2f && time > mind.waitUntil)))
    {
        mind.refuge = false;                // it is over, or it hides nobody: back to the task, or to another one
        mind.placeTask = -1;
    }
    if (!placed && mind.hasPlace && !mind.refuge)
        drop(mind, id);
    if (time > mind.boatAsked && (mind.afterBoat || (!mind.refuge && swims(own))))
    {
        mind.boatAsked = time + 1.0;
        const bool was = mind.afterBoat;
        mind.afterBoat = !mind.refuge && toBoat(bot, own, mind, task, time);
        if (was && !mind.afterBoat)
            mind.placeTask = -1;            // it is full, or gone, or he has ground under his feet
    }
    if (mind.hunt.on && !mind.refuge && (task.kind == TaskHold || task.kind == TaskCapture))
        mind.placeTask = task.id;           // the same order, given again
    if (mind.hunt.on)
    {
        const bool sees = mind.hunt.tank ? seesNow(bot, mind.hunt.man.handle, 1.2) : mind.sawAt >= 0.0f;
        if (huntEnds(bot, mind.hunt, mind.arrived, sees, mind.refuge || (mind.placeTask != task.id && !mind.hunt.tank)))
            mind.placeTask = -1;            // back to where his task has him
    }
    else if ((task.kind == TaskHold || task.kind == TaskCapture) && !task.nest && squad.told != MissionWatch && mind.hasPlace && !mind.refuge && !mind.afterBoat
             && mind.placeTask == task.id && mind.hunter == kNobody && mind.sawAt < 0.0f && time > mind.suppressUntil)
    {
        const bool takes = task.kind == TaskCapture && squad.flag;
        Place beside;
        if (goesHunting(bot, askFor(bot, own, mind, 7.0f), takes ? squad.pole : squad.objective, takes ? task.radius : 0.0f, mind.arrived, pressure, mind.hunt, beside)
            || (squad.flag && goesLooking(bot, own, squad.pole, squad.radius, pressure, mind.hunt, beside)))
        {
            mind.place = beside;
            take(mind, own, task.id, "to one who hides", time);
        }
    }
    // With a launcher, and a tank he cannot shoot at from here: to where he can.
    if (placed && !mind.hunt.on && !mind.refuge && !mind.afterBoat && huntsTank(mind) && mind.hunter == kNobody && !task.nest && task.kind != TaskCapture && !swims(own)
        && !hasGearJob(bot) && mind.sawAt < 0.0f && !clears && !mind.waitsShells && !(getsTank(mind) && seesNow(bot, mind.tank, 1.5)))
        for (std::size_t i = 0; i < mind.threats.size() && !mind.hunt.on; ++i)
        {
            Place beside;
            if (mind.threats[i].handle != mind.tank || !goesAfterTank(bot, askFor(bot, own, mind, 12.0f), mind.threats[i], mind.tankReach, pressure, mind.hunt, beside))
                continue;
            mind.place = beside;
            take(mind, own, task.id, "for a shot at a tank", time);
            mind.tankOut = 0.0;             // out as soon as he is there
        }
    if (placed && !mind.refuge && !mind.afterBoat && !mind.hunt.on)
    {
        // A new task; or the threat has moved, and this place hides him no more.
        const bool shown = mind.arrived && task.kind != TaskBound && task.kind != TaskTravel && !mind.threats.empty()
                           && !low && mind.act != ActFire && !mind.inRoom
                           && time > mind.nextSearch + t.Cover_pause;
        const bool floats = swims(own) && (!mind.hasPlace || mind.arrived) && time > mind.nextSearch;
        // With a new order he does not turn on his heel: a moment on to where he goes, then he looks for a place for it.
        if (mind.placeTask != task.id && mind.hasPlace && !mind.arrived && !swims(own) && (task.kind == TaskBound || task.kind == TaskHold || task.kind == TaskCover || task.kind == TaskTravel)
            && goesOnFirst(time - mind.takenAt, flat(mind.place.at, standsAt(own)), pressure))
        {
            mind.placeTask = task.id;
            mind.againAt = mind.takenAt + 2.5;
        }
        const bool again = mind.againAt >= 0.0 && (time > mind.againAt || mind.arrived) && mind.placeTask == task.id;       // until he has found one
        if ((mind.placeTask != task.id || shown || floats || again) && seek(bot, own, mind, task, squad, time) && mind.arrived)
            report(bot, task.id, ReportDone, mind.placeWhy);
    }

    // In a house: beside a door or a window that nobody watches.
    const bool stays = task.kind == TaskHold || task.kind == TaskCapture || task.kind == TaskCover || (task.kind == TaskBound && time - mind.stillSince > 1.5);
    if (placed && stays && !task.nest && mind.hasPlace && mind.arrived && !mind.refuge && !mind.afterBoat && !mind.hunt.on && mind.placeTask == task.id
        && mind.sawAt < 0.0f && pressure < 0.35f && mind.hunter == kNobody && !swims(own) && time > mind.roomAt && !hasGearJob(bot) && !coverBusy())
    {
        RoomWish wish;
        const bool covers = squad.told == MissionWatch;         // his post, and not the place that he covers
        wish.look = mind.threats.empty() ? task.look : mind.threats[0].place;
        // Only who holds a place or takes a flag is bound to it; on his way he uses the house he is in.
        if ((task.kind == TaskHold || task.kind == TaskCapture) && task.radius > 1.0f)
        {
            const bool takes = task.kind == TaskCapture && squad.flag;
            wish.centre = takes ? squad.pole : covers ? task.place : squad.objective;
            wish.within = takes || covers ? task.radius : std::max(task.radius, 32.0f);       // the houses about it are his ground as well
        }
        RoomPost post;
        const RoomAnswer answer = findPost(bot, own, wish, time, post);
        mind.roomAt = time + (answer == RoomPosted ? 5.0 : answer == RoomTaken ? 4.0 : 3.0) * (0.8 + 0.4 * chance(id, static_cast<unsigned int>(time), 173));
        if (answer == RoomPosted)
        {
            if (flat(post.stand, standsAt(own)) > 0.7f && (!mind.inRoom || flat(post.stand, mind.room.stand) > 0.7f))
                goTo(mind, own, task.id, post.stand, post.door ? "beside the door" : "beside the window", time);
            mind.room = post;
            mind.inRoom = true;
        }
    }

    // Longer in their sight than he meant to be: the nearest cover on his way will do.
    if (mind.threats.empty() || low || !mind.walks || mind.hunt.on)         // whoever goes round to one has to get into his sight
        mind.exposedSince = -1.0;
    else if (mind.exposedSince < 0.0)
        mind.exposedSince = time;
    if (mind.exposedSince >= 0.0 && time - mind.exposedSince > t.Cover_patience && time - mind.shortened > 2.0
        && mind.act == ActGo && mind.hasPlace && !mind.arrived && !task.nest && !coverBusy())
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
    noteHeld(bot, own, mind, choices, time);
    noteTank(bot, mind);
    followVehicle(bot, own, mind, behaviours, time);

    // Short exposures: up to shoot, then down again. A launcher takes longer.
    const Personality& person = personalityOf(id);
    if (mind.act == ActFire && low && pressure > 0.1f
        && time - mind.fireSince > t.Fight_expose * (0.7f + 0.6f * person.courage) * (mind.prey.soldier ? 1.0f : 2.2f))
    {
        mind.duckUntil = time + t.Fight_duck * (0.6f + 0.8f * person.patience + 0.8f * pressure);
        mind.fireSince = time;
        goesIn(mind, mind.duckUntil);
    }
    if (mind.act != ActSuppress && mind.suppressUntil > time)
        mind.suppressUntil = time;          // something better to do
    if (mind.act == ActSuppress && mind.suppressUntil - time < 0.25)
        goesIn(mind, time + 0.8);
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
        && !low && mind.prey.away >= t.Fight_walking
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
                    "to %.1f/%.1f, %s: %s; %s%s, %d in the gun of %d",
            id, actName(mind.act), mind.last.x, mind.last.y, mind.last.z, own->getSoldierPose(), mind.pose,
            mind.walks ? "walks, " : "", mind.running ? "running, " : "",
            mind.hasPlace ? flat(standsAt(own), mind.place.at) : 0.0f,
            own->getMobile() ? static_cast<float>(own->getMobile()->getSpeedMagnitude()) : 0.0f, ours ? 1 : 0, pressure,
            mind.hidden.standing ? 1 : 0, mind.hidden.crouched ? 1 : 0, mind.hidden.prone ? 1 : 0, mind.to.x, mind.to.z,
            taskName(task.kind), !mind.hasPlace ? "no place" : mind.arrived ? "there" : mind.placeWhy, stanceName(mind.stance.kind),
            mind.out ? ", out" : "", weaponOf(own, gunOf(own)) ? loadedOf(weaponOf(own, gunOf(own))) : -1,
            weaponOf(own, gunOf(own)) ? weaponOf(own, gunOf(own))->getMaxAmmoInMag() : -1);

    showsPose(bot);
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

bool mayThrow(BotMain* bot)
{
    const Mind* const mind = active(bot);
    return mind && (mind->act == ActGo || mind->act == ActSuppress || mind->act == ActPeek || mind->act == ActDuck || (mind->act == ActFire && pressureOn(bot) < 0.4f));
}

bool isIdle(BotMain* bot)
{
    const Mind* const mind = active(bot);
    return mind && (mind->act == ActWatch || mind->act == ActOriginal);
}

bool clearOut(Bot* bot, const Vec3& of, float metres)
{
    Mind* const mind = active(bot);
    if (!mind)
        return false;
    mind->clearOf = of;
    mind->clearMetres = metres;
    mind->clearUntil = now() + 4.0;
    mind->clearWhy = "charges of ours go off here";
    mind->shells = false;
    return true;
}

bool oursComeBy(Bot* bot, const Vec3& point, float radius)
{
    const double time = now();              // whoever has not looked round for a while is dead
    for (std::map<unsigned int, Mind>::const_iterator it = minds.begin(); it != minds.end(); ++it)
        if (it->first != bot->getBotId() && it->second.ours && it->second.side == bot->getSide() && it->second.hasPlace && !it->second.arrived
            && time - it->second.looked < 2.0 && std::fabs(it->second.last.y - point.y) < 6.0f && comesBy(it->second.last, it->second.place.at, point, radius, 22.0f))
            return true;
    return false;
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

std::string looksSay(Bot* bot)
{
    const Mind* const mind = active(bot);
    char text[96] = "";
    if (mind && now() - mind->aheadAt < 0.2)
        std::snprintf(text, sizeof(text), ", on his way, looks at %s, %.0f degrees off it", mind->looksAt, mind->lookOff * 180.0f / kPi);
    return text;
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
    if (mind->act == ActWork && gearDoing(bot))
        text = gearDoing(bot);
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

float gunReach(Information* own) { return own->getArmament() ? gunRange(own) : 0.0f; }

std::string howBehind(Bot* bot)
{
    const Mind* const mind = active(bot);
    if (!mind || !mind->hasPlace)
        return ", no place";
    if (!mind->arrived)
        return ", on his way";
    return std::string(", ") + (mind->stance.looked < 0.0 ? "not looked" : stanceName(mind->stance.kind)) + (mind->stance.wall.has && !mind->out ? ", his back to it" : mind->stance.blind ? ", walled in" : "")
           + (mind->out ? ", out" : "");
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
                     && mind->pose != Prone && mind->act != ActBlind && !mind->behind;
    const bool pressed = mind->hurry || (!mind->threats.empty() && !mind->hidden.standing);
    PaceRules rules;
    rules.least = tuning().Pace_least;
    rules.reserve = tuning().Pace_reserve;
    rules.fresh = tuning().Pace_fresh;
    const Vec3 at = standsAt(own);
    // With somebody close by whom he only hears he walks, his gun up.
    const Clue* const clue = !pressed && mind->sawAt < 0.0f && mind->act != ActRefuge ? clueFor(bot, true) : 0;
    const bool wary = clue && clue->heard.away < tuning().Hear_near && now() - clue->heard.last < 2.0;
    mind->running = may && ((mind->shells && own->getMobile()->getSprintStamina() > 0.02f)
                            || (!wary && hurries(flat(at, to), own->getMobile()->getSprintStamina(), mind->running, pressed, rules)));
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

namespace {

// Nobody stares at a wall an arm's length away: the nearest direction to that one in which there is something to see.
float openView(Bot* bot, Mind& mind, Information* own, const Vec3& at, float eyes, float angle, double time)
{
    const float turned = std::remainder(angle - mind.viewFor, 2.0f * kPi);
    if (time < mind.viewUntil && std::fabs(turned) < 0.3f && flat(at, mind.viewAt) < 0.6f)
        return angle + mind.viewTurn;
    const Vec3 from = above(at, eyes);
    const auto sees = [&](float to, float metres) {
        const Vec3 end = {from.x + std::cos(to) * metres, from.y, from.z + std::sin(to) * metres};
        return clearLine(from, end, own->getAIObject());
    };
    static const float turns[] = {0.0f, 0.35f, -0.35f, 0.7f, -0.7f, 1.1f, -1.1f, 1.6f, -1.6f, 2.2f, -2.2f, 3.1f};
    const float first = bot->getBotId() & 1 ? 1.0f : -1.0f;
    mind.viewTurn = 0.0f;
    bool found = false;
    for (int pass = 0; pass < 2 && !found; ++pass)
        for (std::size_t i = 0; i < sizeof(turns) / sizeof(turns[0]) && !found; ++i)
            if (sees(angle + turns[i] * first, pass ? 3.0f : 8.0f))
            {
                mind.viewTurn = turns[i] * first;
                found = true;
            }
    mind.viewFor = angle;
    mind.viewAt = at;
    mind.viewUntil = time + 0.8 + 0.5 * chance(bot->getBotId(), static_cast<unsigned int>(time * 2.0), 109);
    return angle + mind.viewTurn;
}

} // namespace

// In his nest and nobody about: through his scope at one way to the flag after the other.
static bool watchesFromNest(const Mind& mind, Bot* bot)
{
    return (mind.act == ActWatch || mind.act == ActPeek) && mind.arrived && !mind.walks && !(mind.sawAt >= 0.0f && mind.sawAt < tuning().Sniper_close) && isInNest(bot);
}

// Where he means to look.
static bool meansToLook(Bot* bot, Vec3& direction)
{
    Mind* const mind = active(bot);
    if (mind)
        mind->lookNow = mind->act == ActWork || mind->act == ActSnipe || mind->act == ActClose || bot->getBotNavigation()->looksAlongWay(direction);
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
    if (mind->act == ActWork && looksAtRope(bot, direction))
        return true;                        // docs/bot-soldiers.md: up a wall, steeper than anybody looks at anything else
    if (mind->act == ActWork && lookAtWork(bot, wall))
    {
        const float metres = std::max(flat(at, wall), 0.3f);
        direction.x = (wall.x - at.x) / metres;
        direction.y = std::max(-0.6f, std::min((wall.y - at.y - kEyes) / metres, 0.6f));
        direction.z = (wall.z - at.z) / metres;
        return true;
    }
    // His eyes where they are, whatever posture he is in.
    const int stands = own->getSoldierPose();
    const float eyes = stands == SPLying ? kFlatEyes : stands == SPCrouching ? kKneeEyes : kEyes;
    const auto towards = [&](const Vec3& point, float turn) {
        const float metres = std::max(flat(at, point), 0.5f), to = std::atan2(point.z - at.z, point.x - at.x) + turn;
        direction.x = std::cos(to);
        direction.y = std::max(-0.6f, std::min((point.y - at.y - eyes) / metres, 0.6f));
        direction.z = std::sin(to);
        return true;
    };
    if (mind->act == ActBlind)
    {
        // He has nothing to look at: his head goes from side to side.
        const float to = gropes(mind->blindFaces, id, time);
        direction.x = std::cos(to);
        direction.y = -0.25f;
        direction.z = std::sin(to);
        return true;
    }
    if (mind->act == ActSuppress)
        return towards(mind->fireOn, 0.0f);
    if (mind->act == ActSnipe && aimLook(bot, direction))
        return true;
    if (mind->act == ActClose && closeLook(bot, direction))
        return true;
    if (watchesFromNest(*mind, bot) && time >= mind->startledUntil && scanLook(bot, direction))
        return true;
    const Clue* const clue = mind->act == ActFire ? 0 : clueFor(bot);
    const float noise = clue ? std::atan2(clue->place.z - at.z, clue->place.x - at.x) : 0.0f;
    if (clue && time < mind->startledUntil)
    {
        const float to = openView(bot, *mind, own, at, eyes, noise, time);
        direction.x = std::cos(to);
        direction.y = std::max(-0.6f, std::min((clue->place.y + 1.2f - at.y - eyes) / std::max(clue->heard.away, 3.0f), 0.6f));
        direction.z = std::sin(to);
        return true;
    }
    if (mind->arrived && mind->stance.looked > 0.0 && t.Cover_eyes > 0.0f && (mind->act == ActPeek || mind->act == ActDuck || mind->act == ActWatch))
    {
        // Out of it he looks at them; behind it past its edge, where one may come round, and never at the wall.
        const Vec3 there = above(mind->stance.against, mind->threats.empty() ? 1.4f : 1.1f);
        if (mind->act == ActPeek)
            return towards(there, sweep(id, time, mind->threats.empty() ? 1.6f : 0.8f, mind->threats.empty() ? 0.45f : 0.12f));
        const float to = mind->stance.open + sweep(id, time, 2.2f, mind->stance.wall.has ? 0.11f : 0.16f);
        const float down = (there.y - at.y - eyes) / std::max(flat(at, there), 8.0f);      // from a roof, down to where they come from
        direction.x = std::cos(to);
        direction.y = down < -0.1f ? std::max(down, -0.6f) : -0.04f;
        direction.z = std::sin(to);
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
    // Nobody sprints with his head turned: as soon as he looked aside he fell back to a jog.
    const float wide = moves && mind->running ? 0.0f : t.Eyes_aside * kPi / 180.0f;
    float angle, height = 0.0f;
    if (threat)
        height = (threat->place.y + (threat->soldier ? 1.1f : 1.8f) - at.y - kEyes) / std::max(flat(at, threat->place), 3.0f);
    // A noise, unless he has just seen somebody.
    const bool hears = clue && (!threat || time - threat->time > 3.0);
    if (hears)
        height = (clue->place.y + 1.2f - at.y - kEyes) / std::max(clue->heard.away, 5.0f);
    if (moves)
    {
        const float to = std::atan2(way.y, way.x);
        if (time != mind->aheadAt)
            mind->ahead = time - mind->aheadAt > 0.3 || time < mind->aheadAt ? to : wrapped(eases(mind->ahead, to, static_cast<float>(time - mind->aheadAt)));
        mind->aheadAt = time;
        const float ahead = mind->ahead, wanted = hears ? noise : threat ? std::atan2(threat->place.z - at.z, threat->place.x - at.x) : ahead;
        mind->looksAt = hears ? "a noise" : threat ? "one of them" : "his way";
        mind->lookOff = wrapped(wanted - to);
        angle = hears || threat ? turnedTo(ahead, wanted, wide, mind->shoulder)
                       : ahead + glance(id, time, t.Eyes_every, 0.7f, wide);
    }
    else if (hears)
        angle = noise + sweep(id, time, 1.4f, 0.15f);
    else if (threat)
        angle = std::atan2(threat->place.z - at.z, threat->place.x - at.x);
    else
    {
        const Vec3 watched = taskOf(static_cast<BotMain*>(bot)).look;
        const Mat4& stands = own->getTransformation();
        const bool any = flat(watched, at) > 3.0f && (watched.x != 0.0f || watched.z != 0.0f);
        const float sector = any ? std::atan2(watched.z - at.z, watched.x - at.x) : std::atan2(stands.m[10], stands.m[8]);
        height = any && std::fabs(watched.y - at.y) > 2.0f ? (watched.y + 1.0f - at.y - eyes) / std::max(flat(watched, at), 8.0f) : height;
        angle = any ? sector + sweep(id, time, t.Eyes_every * 0.7f, wide * 1.3f) : sector;
    }
    if (!moves && t.Cover_eyes > 0.0f && mind->act != ActFire)
        angle = openView(bot, *mind, own, at, eyes, angle, time);
    direction.x = std::cos(angle);
    direction.y = std::max(-0.6f, std::min(height, 0.6f));
    direction.z = std::sin(angle);
    return true;
}

bool gaze(Bot* bot, Vec3& direction)
{
    Mind* const mind = active(bot);
    const double time = now();
    if (mind && mind->lookedAt == time && !mind->lookNow)
    {
        direction = mind->looks;            // asked more than once a frame
        return true;
    }
    if (!meansToLook(bot, direction))
        return false;
    const Tuning& t = tuning();
    if (!mind || mind->lookNow || !(t.Eyes_seconds > 0.0f))
        return true;
    const float* const camera = static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation())->m;
    const bool quick = time < mind->startledUntil || mind->act == ActFire || mind->act == ActSuppress || pressureOn(static_cast<BotMain*>(bot)) > 0.3f;
    const float seconds = t.Eyes_seconds * (quick ? 0.5f : 1.0f), most = quick ? 9.0f : 4.5f;
    const float level = std::max(std::sqrt(direction.x * direction.x + direction.z * direction.z), 0.01f);
    const float yaw = mind->yaw.follow(time, std::atan2(camera[10], camera[8]), std::atan2(direction.z, direction.x), seconds, most);
    const float pitch = mind->pitch.follow(time, std::asin(std::max(-1.0f, std::min(camera[9], 1.0f))), std::atan2(direction.y, level), seconds, most);
    direction.x = std::cos(yaw) * std::cos(pitch);
    direction.y = std::sin(pitch);
    direction.z = std::sin(yaw) * std::cos(pitch);
    mind->looks = direction;
    mind->lookedAt = time;
    return true;
}

void turnsInto(Bot* bot, Vec3& direction)
{
    Mind* const mind = active(bot);
    const Tuning& t = tuning();
    if (!mind || !(t.Eyes_seconds > 0.0f))
        return;
    const float* const camera = static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation())->m;
    const double time = now();
    const float yaw = mind->yaw.follow(time, std::atan2(camera[10], camera[8]), std::atan2(direction.z, direction.x), t.Eyes_seconds * 0.7f, 8.0f);
    const float pitch = mind->pitch.follow(time, std::asin(std::max(-1.0f, std::min(camera[9], 1.0f))), 0.0f, t.Eyes_seconds, 4.5f);
    direction.x = std::cos(yaw) * std::cos(pitch);
    direction.y = std::sin(pitch);
    direction.z = std::sin(yaw) * std::cos(pitch);
    mind->looks = direction;
    mind->lookedAt = time;
}

static float steadySkill(Bot* bot, float skill)
{
    if (!advanced(LayerBot) || !difficultyChosen(bot->getSide()))
        return skill;
    const float own = skillOfAccuracy(difficultyOf(bot->getSide()).accuracy);
    Information* const equipment = informationManager->getInformation(bot->getCurrentEquipment());
    return equipment && equipment->isOfType(ITSoldier) ? own : clamp01(own);
}

float aimSkill(Bot* bot, float skill)
{
    const float       steady = steadySkill(bot, skill);
    const Mind* const mind = active(bot);
    return mind && now() < mind->joltUntil ? steady * (1.0f - tuning().Hit_loses) : steady;        // docs/stun.md
}

float turnSkill(Bot* bot, float skill)
{
    return clamp01(aimSkill(bot, skill));
}

bool notices(Bot* bot, unsigned int handle, Information* target, float metres)
{
    const Mind* const mind = active(bot);
    const Tuning& t = tuning();
    if (mind && ((isBlinded(*mind, now()) && metres > 1.5f) || (isGassed(*mind, now()) && metres > t.Blind_gas)))
        return false;                       // docs/bot-soldiers.md
    if (!mind || metres < 12.0f || !target->isOfType(ITSoldier))
        return true;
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
    range *= difficultyOf(bot->getSide()).perception * seesFurther(bot, target->getPosition()) * scopeSees(bot, target->getPosition());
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
    return plantsNow(runs, aimsAt(target, at, runs ? 22.0f : 55.0f), away, mind->pressure.at(time, tuning().Danger_halfLife), tuning().Armour_charge);
}

bool goesThrough(Bot* bot, Information* target)
{
    const Mind* const mind = active(bot);
    return mind && target && mind->act == ActCharge && now() < mind->chargeUntil && informationManager->getInformation(mind->chargeAt) == target;
}

float targetFactor(Bot* bot, const SensedObject* target)
{
    const Mind* const mind = active(bot);
    if (!mind || !target)
        return -1.0f;
    const double time = now();
    if (mind->act == ActCharge && time < mind->chargeUntil && mind->chargeAt != kNobody)
        return target->m_handle == mind->chargeAt ? 1.0f : 0.02f;       // half way to a tank he does not turn to a man a street away
    if (time < mind->fireNot && mind->fireNotAt == target->m_handle)
        return 0.02f;
    return (target->m_flags & SensedObject::SENSE_SEEN) && time - target->m_lastSeenTime < 1.2 ? 1.0f : 0.05f;
}

float suitsNow(Bot* bot, WeaponInfo* weapon, float distance, bool inHand)
{
    if (!active(bot) || !weapon || weapon->getIsThrown() || weapon->getWeaponType() != 0)
        return 1.0f;
    const int rifle = snipersRifle(bot);
    return handy(distance, (rifle >= 0 && weaponOf(selfOf(bot), rifle) == weapon) || isPrecise(weapon->getUse().role == WRSniper, weapon->getMaxRange(), weapon->getMaxAmmoInMag()), inHand);
}

float reachOf(Bot* bot, WeaponInfo* weapon)
{
    const float most = weapon->getMaxRange();
    const Mind* const mind = active(bot);
    if (!mind || mind->lent)
        return most;
    const WeaponRole role = weapon->getUse().role;
    const bool straight = weapon->getWeaponType() == 0 && !weapon->getIsThrown() && !weapon->getIndirect() && weapon->getExplosionRadius() == 0.0f
                          && (role == WRUndeclared || role == WRDefault || role == WRSupport || role == WRSniper);
    const bool rests = !(mind->hasPlace && !mind->arrived) && !mind->refuge;
    return reaches(most, rests, straight, tuning().Fight_beyond, tuning().Fight_beyondFrom);
}

int roundsFor(Bot* bot, const WeaponInfo* weapon, float away, int rounds)
{
    return active(bot) ? roundsAt(rounds, away, weapon->getMaxRange(), weapon->getUse().role == WRSupport || weapon->getMaxAmmoInMag() >= 60) : rounds;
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
    if (isInNest(bot))
    {
        const Clue* const near = clueFor(bot, true);        // steps under him: his pistol, before they are at the door
        const int sidearm = near && near->heard.away < 14.0f && now() - near->heard.last < 4.0 ? sidearmOf(bot) : -1;
        if (sidearm >= 0 && mind->act != ActSnipe)
            return sidearm == armament->getActiveWeapon() ? -1 : sidearm;
    }
    if (mind->act == ActClose)
        return closeWeapon(bot);
    if (mind->act == ActSnipe || watchesFromNest(*mind, bot))
        return rifleToHold(bot);
    const int active = armament->getActiveWeapon(), count = static_cast<int>(armament->getWeapons().size());
    // A tank is coming, nobody on foot is about, and he has a place to wait for it: his launcher.
    bool tank = false;
    const std::vector<Clue>& clues = cluesOf(bot);
    for (std::size_t i = 0; i < clues.size() && !tank; ++i)
        tank = clues[i].heavy && clues[i].heard.away < 130.0f && now() - clues[i].heard.last < 4.0;
    for (std::size_t i = 0; i < mind->threats.size() && tank; ++i)
        tank = !mind->threats[i].soldier || now() - mind->threats[i].time > 6.0;
    tank = tank && mind->arrived && !mind->walks;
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
        const float worth = heavy > men && i == active && weapon->getWeapon()->getCurrentAmmo() == 0 ? 1000.0f
                            : tank && heavy > men && heavy >= tuning().Armour_answer ? 500.0f : men;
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

// Whether he has whoever fires from there in sight.
static bool seesFrom(Bot* bot, const Vec3& from)
{
    const std::vector<Contact>& threats = minds[bot->getBotId()].threats;
    for (std::size_t i = 0; i < threats.size(); ++i)
        if (flat(threats[i].place, from) < 8.0f && seesNow(bot, threats[i].handle))
            return true;
    return false;
}

void shotNear(Bot* bot, float miss, const Vec3& from, bool hit, float weight, float most, float carries)
{
    if (!active(bot))
        return;
    Mind&       mind = minds[bot->getBotId()];
    const float presses = hit ? shotPressure(miss, true) : shotPressure(miss, false) * weight * tuning().Suppress_weight;
    const float feels = mind.pressure.at(now(), tuning().Danger_halfLife);
    if (hit || feels < most)
        mind.pressure.add(hit ? presses : std::min(presses, most - feels), now(), tuning().Danger_halfLife);
    Information* const own = selfOf(bot);
    // Too quiet a gun for how far it is: he knows the way the rounds came, not from where.
    noteFire(bot, from, !(carries > 0.0f) || !(tuning().Hear_active > 0.0f) || !own
                        || flat(own->getPosition(), from) < std::max(reportCarries(carries) * earshotOf(bot, true) * tuning().Hear_reach, 10.0f) || seesFrom(bot, from));
    // Once a minute what the rounds of this match weigh, for whoever writes the numbers of a mod (docs/suppression.md).
    static double s_since = 0.0;
    static int    s_rounds = 0;
    static float  s_weights = 0.0f, s_pressed = 0.0f;
    if (hit)
        return;
    ++s_rounds;
    s_weights += weight;
    s_pressed += presses;
    if (now() < s_since || now() - s_since >= 60.0)
    {
        if (now() >= s_since && s_since > 0.0)
            say(LogBot, "rounds past bots: %d in a minute, weight %.2f, pressure %.3f each on the average", s_rounds, s_weights / s_rounds, s_pressed / s_rounds);
        s_since = now();
        s_rounds = 0;
        s_weights = s_pressed = 0.0f;
    }
}

float weightOf(IAIObject* shooter)
{
    Information* const info = shooter ? informationManager->getInformation(shooter->getInformation(shooter->getSide())) : 0;
    IPIArmament* const arms = armsOf(info);
    WeaponInfo* const gun = arms ? weaponOf(info, arms->getActiveWeapon()) : 0;
    return gun ? roundWeight(static_cast<float>(gun->getStrength(1)), static_cast<float>(gun->getStrength(2)), gun->getExplosionRadius(),
                             gun->getMaxAmmoInMag(), gun->getMaxRange()) : 1.0f;
}

float noiseOf(IAIObject* shooter)
{
    Information* const info = shooter ? informationManager->getInformation(shooter->getInformation(shooter->getSide())) : 0;
    IPIArmament* const arms = armsOf(info);
    WeaponInfo* const gun = arms ? weaponOf(info, arms->getActiveWeapon()) : 0;
    return gun ? gun->getSoundSphereRadius() : 0.0f;
}

bool isBlind(Bot* bot)
{
    const Mind* const mind = active(bot);
    return mind && (isBlinded(*mind, now()) || isGassed(*mind, now()));
}

void flash(const Vec3& at, float radius, float shortest, float longest)
{
    const Tuning& t = tuning();
    if (!advanced(LayerBot) || !(t.Blind_longest > 0.0f))
        return;
    const double time = now();
    int near = 0, blinded = 0;
    for (std::map<unsigned int, Mind>::iterator it = minds.begin(); it != minds.end(); ++it)
    {
        Mind& mind = it->second;
        Information* const own = mind.ours ? informationManager->getInformation(mind.soldier) : 0;
        if (!isOnFoot(own))
            continue;
        const int pose = own->getSoldierPose();
        const Vec3 eyes = above(standsAt(own), pose == SPLying ? kFlatEyes : pose == SPCrouching ? kKneeEyes : kEyes);
        const float x = eyes.x - at.x, y = eyes.y - at.y, z = eyes.z - at.z;
        const float seconds = std::min(blindFor(std::sqrt(x * x + y * y + z * z), radius, shortest, longest), t.Blind_longest);
        near += seconds > 0.0f ? 1 : 0;
        if (!(seconds > 0.0f) || !clearLine(above(at, 0.1f), eyes, own->getAIObject()))
            continue;
        blinds(mind, own, time);
        mind.blindSince = time;
        mind.blindUntil = std::max(mind.blindUntil, time + seconds);
        mind.stepUntil = 0.0;
        mind.firstSaw = -1.0;               // he has to find them again
        mind.lastSaw = -1000.0;
        mind.next = std::min(mind.next, time + 0.1);
        ++blinded;
        say(LogBot, "bot %u: blinded for %.1f s, a flash %.0f m away", it->first, seconds, std::sqrt(x * x + y * y + z * z));
    }
    say(LogBot, "a flash at %.0f/%.0f/%.0f, %.0f m around: %d bots near enough, %d of them blinded", at.x, at.y, at.z, radius, near, blinded);
}

void stun(Bot* bot, float seconds)
{
    const Tuning& t = tuning();
    seconds = std::min(seconds, t.Stun_longest);
    if (!active(bot) || !(seconds > 0.0f))
        return;
    Mind&        mind = minds[bot->getBotId()];
    const double time = now();
    blinds(mind, selfOf(bot), time);
    if (time >= mind.blindUntil)
        mind.blindSince = time;
    mind.blindUntil = std::max(mind.blindUntil, time + seconds);
    mind.stepUntil = 0.0;
    mind.firstSaw = -1.0;
    mind.lastSaw = -1000.0;
    mind.next = std::min(mind.next, time + 0.1);
    say(LogBot, "bot %u: stunned for %.1f s", bot->getBotId(), seconds);
}

void jolt(Bot* bot)
{
    if (active(bot) && tuning().Hit_unsteady > 0.0f)
        minds[bot->getBotId()].joltUntil = now() + tuning().Hit_unsteady;
}

// ---- his finger, while no plan of the original aims

void finishesThrow(Bot* bot)
{
    Mind* const mind = active(bot);
    Information* const own = mind ? selfOf(bot) : 0;
    IPIArmament* const arms = own ? armsOf(own) : 0;
    WeaponInfo* const held = arms ? weaponOf(own, arms->getActiveWeapon()) : 0;
    io::PlayerInput* const input = bot->getInput();
    if (!held || !held->getIsThrown() || !input)
        return;
    const double time = now();
    const int fire = held->getWeaponFire(), second = held->getWeaponAltFire();
    if (isKey(second))
    {
        const bool back = gadget::pullsBack(bot);
        if (back || mind->holdsBack)
            input->setInput(static_cast<io::PlayerInputMap>(second), back ? 1.0f : 0.0f);
        if (back)
            mind->throwUntil = time + 1.2;
        mind->holdsBack = back;
    }
    if (time > mind->throwUntil && isKey(fire) && input->inputs[fire] > 0.5f && held->getWeapon() && held->getWeapon()->isReadyToFire())
        mind->throwUntil = time + 1.2;      // at most: hasThrown ends it
    if (time > mind->throwUntil)
        return;
    mind->next = std::max(mind->next, time + 0.1);      // and nothing else comes to his mind
    static const io::PlayerInputMap still[] = {io::PIMouseLookX, io::PIMouseLookY, io::PIThrottle, io::PIYaw, io::PISprint};
    const bool doses = gadget::dosesThrow(bot);     // then his plan still aims, by how hard it turns out
    for (std::size_t i = doses ? 2 : 0; i < sizeof(still) / sizeof(still[0]); ++i)
        input->setInput(still[i], 0.0f);
}

void hasThrown(Bot* bot)
{
    const std::map<unsigned int, Mind>::iterator it = minds.find(bot->getBotId());
    if (it != minds.end())
        it->second.throwUntil = -1.0;
}

void pullsTrigger(Bot* bot)
{
    Mind* const mind = active(bot);
    if (!mind || mind->lent)
        return;
    Information* const own = selfOf(bot);
    IPIArmament* const arms = armsOf(own);
    io::PlayerInput* const input = bot->getInput();
    worksScope(bot, mind->act == ActSnipe && (!mind->behind || flat(standsAt(own), mind->stance.out) < 0.5f), watchesFromNest(*mind, bot));
    worksClose(bot, mind->act == ActClose);
    if (mind->act == ActSnipe || mind->act == ActClose)
        return;
    WeaponInfo* const gun = arms ? weaponOf(own, arms->getActiveWeapon()) : 0;
    if (!gun || !input || arms->getActiveWeapon() != gunOf(own))
        return;
    const double time = now();
    const io::PlayerInputMap fire = static_cast<io::PlayerInputMap>(gun->getWeaponFire());
    // A new magazine where nobody sees him, before the old one is empty.
    const bool hides = mind->arrived && !mind->out && (mind->act == ActDuck || mind->act == ActWatch)
                       && (mind->behind || mind->hidden.crouched || mind->threats.empty());
    const int most = gun->getMaxAmmoInMag();
    if (mind->reloads && time > mind->reloadAt + 0.2)
    {
        input->setInput(io::PIReload, 0.0f);
        mind->reloads = false;
    }
    else if (!mind->reloads && time > mind->reloadAt + 6.0 && most >= 5 && loadedOf(gun) * 2 < most && roundsOf(gun) > loadedOf(gun)
             && hides)
    {
        input->setInput(io::PIReload, 1.0f);
        mind->reloads = true;
        mind->reloadAt = time;
        if (tuning().Log_every > 0.0f)
            say(LogBot, "bot %u: a new magazine behind his cover, %d of %d left", bot->getBotId(), loadedOf(gun), most);
    }
    if (mind->act != ActSuppress || !isKey(fire))
    {
        if (mind->pulls && isKey(fire))
            input->setInput(fire, 0.0f);
        mind->pulls = false;
        return;
    }
    const Vec3 at = standsAt(own);
    const Mat4* const camera = static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation());
    const float x = mind->fireOn.x - camera->m[12], y = mind->fireOn.y - camera->m[13], z = mind->fireOn.z - camera->m[14];
    const float metres = std::max(std::sqrt(x * x + y * y + z * z), 0.1f);
    const bool aims = (x * camera->m[8] + y * camera->m[9] + z * camera->m[10]) / metres > (mind->exact ? onThing(mind->thingRadius, metres) : 0.9975f);        // four degrees
    const bool there = !mind->behind || flat(at, mind->stance.out) < 0.45f;
    const unsigned int id = bot->getBotId(), turn = static_cast<unsigned int>(mind->burstAt * 10.0);
    if (mind->pulls)
    {
        const double longest = mind->single ? 0.09 : mind->belt ? 0.9 + 1.0 * chance(id, turn, 127) : 0.3 + 0.35 * chance(id, turn, 127);
        if (time - mind->burstAt < longest && loadedOf(gun) > 0)
            return;
        input->setInput(fire, 0.0f);
        // One round for a long press: it wants to be pressed again for each.
        if (!mind->single && time - mind->burstAt > 0.28 && mind->burstRounds - loadedOf(gun) == 1)
            mind->single = true;
        mind->pulls = false;
        mind->burstAt = time;
        // The next one a little beside it: along what he hides behind, more than over it.
        const float away = std::max(flat(mind->fireAt, at), 1.0f), side = (chance(id, turn, 131) - 0.5f) * (mind->belt ? 3.4f : 2.2f);
        const float spread = mind->exact ? 0.0f : 1.0f;
        mind->fireOn.x = mind->fireAt.x - (mind->fireAt.z - at.z) / away * side * spread;
        mind->fireOn.y = mind->fireAt.y + 0.55f * (chance(id, turn, 137) - 0.35f) * spread;
        mind->fireOn.z = mind->fireAt.z + (mind->fireAt.x - at.x) / away * side * spread;
        return;
    }
    const double pause = mind->single ? 0.16 + 0.15 * chance(id, turn, 139) : mind->belt ? 0.35 : 0.4 + 0.3 * chance(id, turn, 139);
    if (!aims || !there || time - mind->burstAt < pause || time > mind->suppressUntil || !gun->isReadyToFire() || loadedOf(gun) == 0
        || isFriendNear(bot, standsAt(own), mind->fireOn, 1.2f))
        return;
    if (mind->exact)
    {
        ++mind->thingBursts;
        gun->setBotSkill(1.0f, time - 100.0, 0.0f);         // it does not move: the rifle shoots as it does for a player
    }
    else
        gun->setBotSkill(0.55f, mind->suppressFrom, 1.0f);
    input->setInput(fire, 1.0f);
    mind->pulls = true;
    mind->burstAt = time;
    mind->burstRounds = loadedOf(gun);
}

void showsPose(Bot* bot)
{
    Mind* const mind = active(bot);
    coverpose::Pose pose;
    Information* const own = selfOf(bot);
    if (mind && own && !mind->lent && mind->arrived && mind->stance.looked > 0.0 && tuning().Cover_poses > 0.0f)
    {
        const Stance& stance = mind->stance;
        const Vec3 at = standsAt(own);
        const int posture = own->getSoldierPose();
        const bool shows = mind->act == ActPeek || mind->act == ActSuppress || mind->act == ActFire;
        if ((mind->act == ActDuck || mind->act == ActWatch) && stance.wall.has && flat(at, stance.home) < 0.35f
            && posture != SPLying && (posture == SPCrouching || stance.wall.high))
        {
            pose.wall = true;
            pose.right = stance.right;
            pose.angle = stance.wall.faces;
            // From where he is now: his feet stop a hand's breadth short of it or past it.
            pose.metres = stance.wall.metres + (at.x - stance.home.x) * std::cos(stance.wall.faces) + (at.z - stance.home.z) * std::sin(stance.wall.faces);
            pose.holds = !(mind->reloads || now() - mind->reloadAt < 2.5);
        }
        else if (shows && mind->behind && stance.lean != 0.0f && flat(at, stance.out) < 0.3f)
        {
            // Past the edge at whom it hides him from, not at somebody who has come from elsewhere.
            const Mat4* const camera = static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation());
            const float to = std::atan2(stance.against.z - at.z, stance.against.x - at.x), looks = std::atan2(camera->m[10], camera->m[8]);
            if (std::fabs(wrapped(to - looks)) < 0.7f)
                pose.lean = stance.lean * (mind->threats.empty() ? 0.75f : 1.0f);
        }
        else if (mind->behind && stance.wall.has && stance.lean != 0.0f && (posture == SPCrouching || (posture != SPLying && stance.wall.high)))
            // From the wall to its edge for a look, and back: his gun does not sweep through it. With somebody in sight it stays where it is.
            pose.holds = (mind->act == ActPeek || mind->act == ActSuppress || mind->act == ActDuck || mind->act == ActWatch)
                         && flat(at, stance.home) < flat(stance.home, stance.out) + 0.35f;
    }
    if (mind)
        countWall(*mind, bot, pose.wall, mind->arrived && mind->stance.wall.has && mind->stance.looked > 0.0, now());
    bot->getPlayer()->setCoverPose(pose);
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
    Barrage* salvo = 0;
    if (t.Dive_barrage > 0.0f && radius >= t.Dive_barrage)
    {
        for (std::size_t i = barrages.size(); i-- > 0;)
            if (time - barrages[i].last > 30.0 || time < barrages[i].last - 1.0)
                barrages.erase(barrages.begin() + i);
        for (std::size_t i = 0; i < barrages.size() && !salvo; ++i)
            salvo = barrages[i].takes(at, time) ? &barrages[i] : 0;
        if (!salvo)
        {
            barrages.push_back(Barrage());
            salvo = &barrages.back();
        }
        salvo->add(at, time, radius);
        if (!salvo->sure)
            salvo = 0;
    }
    for (std::map<unsigned int, Mind>::iterator it = minds.begin(); it != minds.end(); ++it)
    {
        Mind& mind = it->second;
        Information* const own = mind.ours ? informationManager->getInformation(mind.soldier) : 0;
        if (!isOnFoot(own))
            continue;
        const float away = flat(standsAt(own), at);
        float seconds = diveTime(away, radius, t.Dive_range, t.Dive_longest);
        // Out from under it, unless there is a roof over him.
        const Vec3 his = standsAt(own);
        if (salvo && flat(his, salvo->middle) < barrageReach(mind.shells, time - mind.outAt, t.Dive_clear) && !swims(own)
            && !(time < mind.roofUntil && flat(his, mind.roofAt) < 4.0f) && !isShelter(his))
        {
            const bool first = !mind.shells || time > mind.clearUntil || flat(mind.clearOf, salvo->middle) > 60.0f;
            if (first)
                say(LogBot, "bot %u: artillery: out of here, %.0f m from the middle of it", it->first, flat(his, salvo->middle));
            mind.shells = true;
            mind.clearOf = salvo->middle;
            mind.clearMetres = barrageReach(true, 0.0, t.Dive_clear);
            mind.clearUntil = time + 9.0;
            mind.clearWhy = "out from under the artillery";
            mind.pressure.add(0.2f, time, t.Danger_halfLife);
            seconds = barrageFlat(away, first);
            mind.blastAt = time;
            mind.diveFrom = first ? time + difficultyOf(own->getSide()).reaction * 0.6 : time;
            mind.divingSince = first ? time : mind.divingSince;
            mind.diveUntil = seconds > 0.0f ? mind.diveFrom + seconds : time;
            mind.next = std::min(mind.next, mind.diveFrom);
            continue;
        }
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
