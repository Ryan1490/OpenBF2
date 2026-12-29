// [CHOSEN, not recovered] docs/retail-fixes.md: Weapons say what bots use them for.

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

#include "GadgetUse.h"
#include "GadgetRules.h"

#include "AutoControllerLog.h"
#include "BotMain.h"
#include "SensedObject.h"
#include "SquadCoordinator.h"
#include "SquadMember.h"
#include "WaypointList.h"
#include "../Brain/HuntBrain.h"
#include "../Brain/SoldierBrain.h"
#include "../Brain/SquadBrain.h"
#include "../Brain/ThrowBrain.h"
#include "../AIBotActionPlan/BAPAAimAtPoint.h"
#include "../AIBotActionPlan/BAPAChangeWeapon.h"
#include "../AIBotActionPlan/BAPAIdle.h"
#include "../AIBotActionPlan/BAPAMoveToFinding.h"
#include "../AIBotActionPlan/BAPAOverrideSensingAgent.h"
#include "../AIBotActionPlan/BAPAResetControls.h"
#include "../AIBotActionPlan/BAPASetSensingAgentFocus.h"
#include "../AIBotActionPlan/BAPATrigger.h"
#include "../AIBotActionPlan/BAPActionInline.h"
#include "../AIBotActionPlan/BAPCConPrecision.h"
#include "../AIBotActionPlan/BAPCombinerParallel.h"
#include "../AIBotActionPlan/BAPCombinerSerial.h"
#include "../AIBotActionPlan/BAPConFalse.h"
#include "../AIBotActionPlan/BAPConTime.h"
#include "../AIBotActionPlan/BAPIWMoveTo.h"
#include "../AIBotActionPlan/BAPVariable.h"
#include "../AIKnowledge/BFInformationEnvironment.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/IPIControlInfo.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIPlanInterpreter/BAPContext.h"
#include "../AIPlanInterpreter/BotScriptDebugger.h"
#include "../AIStrategicEntity/AIStrategicArea.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../AIUtils/checkPointer.h"
#include "../Main/AIDllFrontier.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/IAIPathfinding.h"
#include "../Main/InformationManager.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/AIPlayerFactory.h"
#include "../../../AIInterface/BFKnowledge/BFGameEffector.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"

namespace dice {
namespace hfe {
namespace ai {
namespace gadget {

namespace {

const int kPattern = 9000;                  // no plan generator has this id
const float kStraight = 0.99978f;           // the cosine of how far off he may point when he throws: 1.2 degrees
const float kEyes = 1.5f;                   // metres above the feet
const double kHoldTime = 40.0;              // a sniper on overwatch
const double kOverwatchPause = 60.0;

enum Kind { KindNone, KindSmoke, KindFrag, KindMove };

// What one bot is doing.
struct State
{
    Kind kind = KindNone;
    const char* why = "";
    double since = 0.0, until = 0.0;        // `until` bounds every action
    double checkAt = 0.0;
    Vec3 goal = {0.0f, 0.0f, 0.0f};         // where the smoke, or the bot, goes
    Vec3 look = {0.0f, 0.0f, 0.0f};
    int weapon = -1, previous = -1;
    float wait = 0.0f;                      // seconds crouching after the throw
    bool rescue = false;                    // the smoke is for a wounded soldier
    bool thrown = false;
    bool after = false;                     // the plan for after the throw runs
    const char* stage = "";                // why the throw has not come off yet
    int presses = 0;
    double backSince = -1.0;                // he holds it back since then
    float back = 0.0f;                      // for that many seconds
    bool group = false;                     // at men in the open
    double noWay = 0.0;                     // nothing he throws gets there: not again before
    double hold = 0.0;                      // seconds on overwatch
    unsigned int soldier = 0xFFFFFFFFu;     // a new one after each spawn
    int shots = 0;
    bool moveDue = false;                   // after its shots
    double moveAt = 0.0;
    float moveMetres = 0.0f;
    bool moveHides = false;
    Vec3 shotAt = {0.0f, 0.0f, 0.0f};
    double flankAt = 0.0, overwatchAt = 0.0;
};

// Smoke thrown for a wounded soldier.
struct Cloud { int side; float x, z; double time; float wait; };

ThrowBook grenades, smokes;
ShooterBook shooters;
std::vector<Cloud> rescues;
std::map<unsigned int, State> states;

double gameTime() { return bapinline::gameTime(); }

Information* self(Bot* bot) { return informationManager->getInformation(bot->getCurrentEquipment()); }

WeaponInfo* weaponAt(IPIArmament* armament, int index)
{
    return index < 0 ? 0 : WeaponInfoManager::m_instance->getInformation(armament->getWeapon(index));
}

// Squads are numbered per side; a bot without one is alone.
int squadOf(Bot* bot)
{
    SquadMember* const member = bot->getSquadMember();
    SquadCoordinator* const squad = member ? member->getSquad() : 0;
    return squad ? squad->getSquadId() : -1 - static_cast<int>(bot->getBotId());
}

float flatDistance(const Vec3& a, const Vec3& b)
{
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
}

Vec3 above(Vec3 point, float metres)
{
    point.y += metres;
    return point;
}

bool clearLine(const Vec3& from, const Vec3& to, IAIObject* ignore)
{
    Vec3 hit = {0.0f, 0.0f, 0.0f};
    return !bapinline::collideLineIgnoring(from, to, ignore, hit);
}

// An enemy the bot saw within the last `seconds`: a soldier on his feet or a manned vehicle.
Information* enemy(Bot* bot, const SensedObject* sensed, double seconds)
{
    if (!sensed || !(sensed->m_flags & SensedObject::SENSE_SEEN) || gameTime() - sensed->m_lastSeenTime > seconds)
        return 0;
    Information* const info = informationManager->getInformation(sensed->m_handle);
    if (!info || !info->getPhysical() || info->getSide() == 0 || info->getSide() == bot->getSide()
        || info->isOfType(ITAir) || info->getPhysical()->getManDown()
        || !(info->getPhysical()->getHealth() > 0.0f))
        return 0;
    if (!info->isOfType(ITSoldier) && !(info->getUnit() && info->getUnit()->isOccupied()))
        return 0;
    return info;
}

// The enemies seen lately: how many within `radius` of a point, and the nearest one to it.
int enemiesNear(Bot* bot, const Vec3& point, float radius, double seconds, const SensedObject** nearest = 0)
{
    int count = 0;
    float best = radius;
    if (nearest)
        *nearest = 0;
    const std::map<unsigned int, SensedObject*>& seen = bot->getSensedObjects();
    for (std::map<unsigned int, SensedObject*>::const_iterator it = seen.begin(); it != seen.end(); ++it)
    {
        if (!enemy(bot, it->second, seconds))
            continue;
        const float away = flatDistance(it->second->m_lastSeenPosition, point);
        if (away > radius)
            continue;
        ++count;
        if (nearest && away <= best)
        {
            best = away;
            *nearest = it->second;
        }
    }
    return count;
}

bool blindsOwn(Bot* bot, const Vec3& at, float radius);

bool friendNear(Bot* bot, const Vec3& point, float radius)
{
    const std::vector<IAIPlayer*>& players =
        static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)->getAllPlayers();
    for (std::size_t i = 0; i < players.size(); ++i)
    {
        IAIPlayer* const player = players[i];
        if (!player || player->getSide() != bot->getSide() || !player->getIsAlive())
            continue;
        IAIObject* const object = player->getCurrentVehicle();
        Information* const info =
            object ? informationManager->getInformation(object->getInformation(bot->getSide())) : 0;
        if (info && info->isOfType(ITSoldier) && std::fabs(info->getPosition().y - point.y) < 2.5f
            && flatDistance(info->getPosition(), point) < radius)
            return true;
    }
    return false;
}

void sayRefusal(Bot* bot, const char* what, const char* why)
{
    if (autoControllerLogDue(0x6AD00000u | bot->getBotId(), 5.0))
        autoControllerAiLog("gadget: bot %u %s: %s", bot->getBotId(), what, why);
}

State& stateOf(Bot* bot)
{
    State& state = states[bot->getBotId()];
    const double now = gameTime();
    if (state.since > now + 1.0 || state.checkAt > now + 10.0)
        state = State();                    // the next map
    return state;
}

// A bot that answers a player keeps to it: its squad is led by one and has an order.
bool followsPlayer(Bot* bot)
{
    SquadMember* const member = bot->getSquadMember();
    SquadCoordinator* const squad = member ? member->getSquad() : 0;
    SquadMember* const leader = squad && squad->squadHasMission() ? squad->getSquadLeader() : 0;
    return leader && !leader->isBot();
}

bool takesFlag(Bot* bot)
{
    SquadMember* const member = bot->getSquadMember();
    return static_cast<BotMain*>(bot)->getIsGoingForFlag() || (member && member->isTakingFlag());
}

bool revives(Bot* bot)
{
    Information* const wounded = informationManager->getInformation(bot->getReviveTarget());
    return wounded && wounded->getPhysical() && wounded->getPhysical()->getManDown();
}

// Where the bot's squad is sent.
bool objective(Bot* bot, Vec3& position)
{
    SquadMember* const member = bot->getSquadMember();
    SquadCoordinator* const squad = member ? member->getSquad() : 0;
    AIStrategicArea* const area = squad && squad->squadHasMission() ? squad->getSquadStrategicAreaAssignment() : 0;
    if (!area)
        return false;
    position = area->getOrderPos(0, bot->getSide());
    return true;
}

// Whether the bot walks to `to` in a straight line; `end` is where that is on the mesh.
bool walkable(Bot* bot, Information* own, const Vec3& to, Vec3& end)
{
    unsigned int polygon = 0xFFFFFFFFu;
    end = to;
    return IAIPathfinding::instance->trace(bot->getBotNavigation(), false, to, end, polygon,
                                           own->getUnit()->getEquipmentType(), -1, 0.0f, 0, 0);
}

float groundNear(float x, float z, float height)
{
    const float ground =
        static_cast<const IAITerrain*>(CommonSingletonServer::m_iaiTerrain)->getTerrainAltitude(x, z);
    return std::fabs(ground - height) < 6.0f ? ground : height;        // else a roof, a bridge
}

bool flies(const State& state) { return state.kind == KindSmoke || state.kind == KindFrag; }
ThrowBook& bookOf(const State& state) { return state.kind == KindFrag ? grenades : smokes; }

// ---- smoke

struct SmokeWish
{
    const char* why = 0;
    Vec3 point = {0.0f, 0.0f, 0.0f};        // on the ground
    float wait = 0.0f;
    bool rescue = false;
};

// Where smoke helps now, by the most important reason.
SmokeWish smokeNeeded(Bot* bot, Information* own, WeaponInfo* weapon)
{
    const WeaponUse& use = weapon->getUse();
    const Vec3 position = own->getPosition();
    const float health = own->getPhysical()->getHealth();
    const float nearest = weapon->getMinRange() > 4.0f ? weapon->getMinRange() : 4.0f;
    const float farthest = weapon->getMaxRange();
    SmokeWish wish;
    float best = 0.0f;
    // The place `metres` from `at` towards the enemy, when the bot can reach it.
    auto wants = [&](const Vec3& at, const SensedObject* foe, float metres, const char* why, float score, float wait) {
        Vec3 there = at;
        towards(at.x, at.z, foe->m_lastSeenPosition.x, foe->m_lastSeenPosition.z, metres, there.x, there.z);
        const float away = flatDistance(there, position);
        if (!(score > best) || away < nearest - 0.5f || away > farthest)
            return;
        there.y = groundNear(there.x, there.z, at.y);
        wish.why = why;
        wish.point = there;
        wish.wait = wait;
        wish.rescue = false;
        best = score;
    };

    SquadMember* const member = bot->getSquadMember();
    const SensedObject* foe = 0;
    if (use.smoke.revive > 0.0f)
    {
        bool medic = false;
        std::vector<unsigned int>& weapons = own->getArmament()->getWeapons();
        for (std::size_t i = 0; i < weapons.size(); ++i)
        {
            WeaponInfo* const other = WeaponInfoManager::m_instance->getInformation(weapons[i]);
            medic = medic || (other && other->getWeaponType() == 3);
        }
        std::vector<unsigned int> friends;
        if (medic || (member && member->getSquad() && member->getSquad()->hasMemberWithKit(static_cast<KitType>(5))))
            static_cast<IAIInformationEnvironment*>(AISingletonServer::m_iaiInformationEnvironment)
                ->getFriendlyUnits(friends, position, bot, farthest + 5.0f);
        for (std::size_t i = 0; i < friends.size() && !wish.why; ++i)
        {
            Information* const wounded = informationManager->getInformation(friends[i]);
            if (!wounded || wounded == own || !wounded->isOfType(ITSoldier) || !wounded->getPhysical()
                || !wounded->getPhysical()->getManDown() || wounded->getPhysical()->getManDownTimeLeft() < 8.0f
                || wounded->getSoldierPose() == SPSwimming)
                continue;
            const Vec3 at = wounded->getPosition();
            if (!enemiesNear(bot, at, 150.0f, 10.0, &foe) || flatDistance(foe->m_lastSeenPosition, at) < 10.0f)
                continue;
            wants(at, foe, 5.0f, "for a wounded soldier", use.smoke.revive, medic ? use.smoke.waitTime : 0.0f);
            wish.rescue = wish.why != 0;
        }
    }
    if (followsPlayer(bot) || takesFlag(bot) || revives(bot))
        return wish;                        // only a wounded soldier is worth an interruption

    const int foes = enemiesNear(bot, position, 150.0f, 10.0, &foe);
    if (foe && bot->getIncommingFireTotalStrengthAgainstSelf() > 0.0f)
    {
        const float danger = flatDistance(foe->m_lastSeenPosition, position);
        Vec3 goal = {0.0f, 0.0f, 0.0f};
        if (danger >= 25.0f && (foes > 1 || health < 0.8f) && bot->getWaypoints()
            && bot->getWaypoints()->getGoalPoint(goal) && flatDistance(goal, position) > 30.0f)
            wants(position, foe, farthest < 20.0f ? farthest : 20.0f, "to cross under fire", use.smoke.cross,
                  use.smoke.waitTime);
        if (danger >= 10.0f && health < 0.35f)
            wants(position, foe, nearest > 7.0f ? nearest : 7.0f, "to get away", use.smoke.retreat, 0.0f);
    }
    // [CHOSEN, not recovered] docs/bot-brain.md: under botSystem Advanced his way goes by bounds, never as long as the 30 m above.
    const brain::SquadPlan* const plan = brain::knownPlan(static_cast<BotMain*>(bot));
    if (foe && plan && plan->hasObjective && !plan->owned && (plan->mode == brain::SquadBounds || plan->mode == brain::SquadCapture || plan->mode == brain::SquadTravel))
    {
        const float danger = flatDistance(foe->m_lastSeenPosition, position);
        if (smokesForward(plan->pressed || brain::coversOthers(static_cast<BotMain*>(bot)), flatDistance(plan->objective, position), danger))
            wants(position, foe, std::min(farthest, std::max(danger * 0.55f, 14.0f)), "for his squad to get forward", use.smoke.cross, 1.0f);
    }
    Vec3 flag = {0.0f, 0.0f, 0.0f};
    if (member && member->isCloseToNonOwnedTarget(1600.0f, 1600.0f) && objective(bot, flag)
        && flatDistance(flag, position) > 12.0f && enemiesNear(bot, flag, 80.0f, 10.0, &foe)
        && flatDistance(foe->m_lastSeenPosition, position) > 10.0f)
        wants(flag, foe, 6.0f, "for the flag", use.smoke.flag, use.smoke.waitTime);
    return wish;
}

// Nothing above the thrower and between the top of the arc and the point.
// His hand, about: his origin is a metre above the ground.
Vec3 throwsFrom(Information* own) { return above(own->getPosition(), 0.45f); }

// How far beside the place it may end.
float goodThrow(WeaponInfo* weapon) { return std::max(2.5f, std::min(weapon->getExplosionRadius() * 0.35f, 4.0f)); }

// [CHOSEN, not recovered] docs/bot-brain.md, "Whoever does not show himself any more": a grenade, or gas, at where he hides.
bool startFrag(BotMain* bot, Information* own, State& state, double now)
{
    if (now < state.noWay && state.noWay < now + 10.0)
        return false;
    IPIArmament* const armament = own->getArmament();
    std::vector<unsigned int>& weapons = armament->getWeapons();
    for (std::size_t i = 0; i < weapons.size(); ++i)
    {
        WeaponInfo* const weapon = WeaponInfoManager::m_instance->getInformation(weapons[i]);
        const WeaponRole role = weapon ? weapon->getUse().role : WRUndeclared;
        Vec3 at = {0.0f, 0.0f, 0.0f};
        if (!isLobbed(role) || weapon->getAmmo() == 0 || weapon->getWeaponActivate() == io::PINone)
            continue;
        const WeaponUse& use = weapon->getUse();
        const float least = weapon->getMinRange(), most = weapon->getMaxRange(), blast = weapon->getExplosionRadius();
        const int few = use.grenade.onlyHidden ? std::max(use.grenade.minEnemies, 2) : use.grenade.minEnemies;
        const bool hidden = brain::grenadeAt(bot, least, most, blast, at);
        if (!hidden && (role != WRLauncher || !brain::groupAt(bot, least, most, blast, few, at)))
            continue;
        const unsigned int id = bot->getBotId();
        const char* refused = weapon->getAmmo() != -1 && weapon->getAmmo() <= use.grenade.keep ? "its last ones"
                              : friendNear(bot, at, use.grenade.friendlyRadius) ? "a friend is too close"
                              : brain::oursComeBy(bot, at, use.grenade.friendlyRadius) ? "a friend is on his way there"
                              : grenades.refuses(now, id, bot->getSide(), squadOf(bot), at.x, at.z, use.grenade.delay, use.grenade.squadDelay,
                                                 role == WRTearGas ? std::max(use.grenade.targetDelay, 25.0f) : use.grenade.targetDelay);
        if (!refused && role == WRFlash && blindsOwn(bot, at, std::max(weapon->getExplosionRadius(), 8.0f) * 1.4f))
            refused = "it would blind one of his own";
        if (!refused)
        {
            const brain::ThrowAnswer answer = brain::throwWays(bot, weapon, throwsFrom(own), at, goodThrow(weapon), weapon->getExplosionRadius() + 1.5f, 2.0f);
            if (answer == brain::ThrowLooks)
            {
                state.checkAt = now;        // he goes on with it in the next tick
                return false;
            }
            const brain::ThrowSearch* const way = brain::throwOf(bot);
            if (answer == brain::ThrowNever || !way)
            {
                refused = "there is no way to get it there";
                state.noWay = now + 5.0;
            }
            else if (friendNear(bot, way->landing().at, use.grenade.friendlyRadius))
                refused = "a friend is too close to where it ends";
        }
        if (refused)
        {
            sayRefusal(bot, "keeps its grenade", refused);
            continue;
        }
        grenades.claim(now, id, bot->getSide(), squadOf(bot), at.x, at.z);
        state.kind = KindFrag;
        state.why = hidden ? "at one who hides" : "at several of them";
        state.group = !hidden;
        state.since = now;
        state.until = now + kTooLong;
        state.goal = at;
        state.weapon = static_cast<int>(i);
        state.previous = armament->getActiveWeapon();
        state.wait = 0.0f;
        state.rescue = false;
        state.thrown = false;
        state.after = false;
        state.stage = "the plan did not get that far";
        state.presses = 0;
        state.backSince = -1.0;
        state.back = 0.0f;
        state.hold = 0.0;
        return true;
    }
    return false;
}

bool startSmoke(BotMain* bot, Information* own, State& state, double now)
{
    IPIArmament* const armament = own->getArmament();
    std::vector<unsigned int>& weapons = armament->getWeapons();
    for (std::size_t i = 0; i < weapons.size(); ++i)
    {
        WeaponInfo* const weapon = WeaponInfoManager::m_instance->getInformation(weapons[i]);
        if (!weapon || weapon->getUse().role != WRSmoke || weapon->getAmmo() == 0
            || weapon->getWeaponActivate() == io::PINone)
            continue;
        const SmokeWish wish = smokeNeeded(bot, own, weapon);
        if (!wish.why)
            return false;
        const WeaponUse& use = weapon->getUse();
        const unsigned int id = bot->getBotId();
        const char* refused = smokes.refuses(now, id, bot->getSide(), squadOf(bot), wish.point.x, wish.point.z,
                                             use.smoke.squadDelay, use.smoke.squadDelay, 15.0f);
        if (!refused && smokes.recent(now, id, bot->getSide(), kCloudTime) >= kCloudsPerTeam)
            refused = "the team has two clouds";
        if (!refused)
        {
            const brain::ThrowAnswer answer = brain::throwWays(bot, weapon, throwsFrom(own), wish.point, 3.0f, 2.0f, 2.0f);
            if (answer == brain::ThrowLooks)
            {
                state.checkAt = now;
                return false;
            }
            if (answer == brain::ThrowNever)
                refused = "there is no way to get it there";
        }
        if (refused)
        {
            sayRefusal(bot, "keeps its smoke", refused);
            return false;
        }
        smokes.claim(now, id, bot->getSide(), squadOf(bot), wish.point.x, wish.point.z);
        state.kind = KindSmoke;
        state.group = false;
        state.why = wish.why;
        state.since = now;
        state.until = now + kTooLong;
        state.goal = wish.point;
        state.weapon = static_cast<int>(i);
        state.previous = armament->getActiveWeapon();
        state.wait = wish.wait;
        state.rescue = wish.rescue;
        state.thrown = false;
        state.after = false;
        state.stage = "the plan did not get that far";
        state.presses = 0;
        state.backSince = -1.0;
        state.back = 0.0f;
        state.hold = 0.0;
        return true;
    }
    return false;
}

// ---- change of position

void startMove(Bot* bot, Information* own, State& state, double now, const Vec3& goal, const Vec3& look, double hold,
               const char* why)
{
    const float metres = flatDistance(own->getPosition(), goal);
    state.kind = KindMove;
    state.why = why;
    state.since = now;
    state.until = now + metres / 2.0 + 4.0 + hold;
    state.goal = goal;
    state.look = look;
    state.hold = hold;
    autoControllerAiLog("gadget: bot %u moves %.0f m to %.0f/%.0f: %s", bot->getBotId(), metres, goal.x, goal.z, why);
}

// A few steps aside after shooting. An antitank soldier prefers a place the target does not see.
bool startRelocation(Bot* bot, Information* own, State& state, double now)
{
    state.moveDue = false;
    const Vec3 position = own->getPosition();
    Vec3 best = position;
    float bestScore = 0.0f;
    for (int i = 0; i < 8; ++i)
    {
        const float angle = i * 0.785398f;
        const Vec3 wanted = {position.x + std::cos(angle) * state.moveMetres, position.y,
                             position.z + std::sin(angle) * state.moveMetres};
        Vec3 end;
        if (!walkable(bot, own, wanted, end))
            continue;
        const float straight = frontCosine(state.shotAt.x - position.x, state.shotAt.z - position.z, position.x,
                                           position.z, end.x, end.z);
        float score = 1.5f - std::fabs(straight);                                   // sideways
        if (straight > 0.5f)
            score -= 0.5f;                                                          // not closer
        if (clearLine(above(end, kEyes), above(state.shotAt, 1.0f), own->getAIObject()) != state.moveHides)
            score += 1.0f;
        if (score > bestScore)
        {
            bestScore = score;
            best = end;
        }
    }
    if (!(bestScore > 0.0f))
    {
        sayRefusal(bot, "stays after its shots", "no way to walk aside");
        return false;
    }
    startMove(bot, own, state, now, best, state.shotAt, 0.0,
              state.moveHides ? "after an antitank shot" : "after a few sniper shots");
    return true;
}

// Round a vehicle that shows its front, to where its side or rear is in sight.
bool startFlank(Bot* bot, Information* own, State& state, double now, WeaponInfo* weapon)
{
    Information* target = informationManager->getInformation(bot->getFiringTarget());
    if (target && !target->isPrimary())
        target = informationManager->getInformation(target->getPrimaryObject(bot->getSide()));
    if (!target || target->isOfType(ITSoldier) || !target->getMobile()
        || target->getMobile()->getSpeedMagnitude() > 3.0f
        || !enemy(bot, bot->getSensedObjectFromHandle(target->getHandle()), 5.0))
        return false;
    const Vec3 position = own->getPosition();
    const Vec3 at = target->getPosition();
    const Vec3 face = target->getFaceing();
    const float distance = flatDistance(position, at);
    if (!facesFront(frontCosine(face.x, face.z, at.x, at.z, position.x, position.z)) || distance < 25.0f
        || distance > weapon->getMaxRange())
        return false;
    state.flankAt = now + kPause;
    Vec3 best = position;
    float bestCosine = 1.0f;
    const float bearing = std::atan2(position.z - at.z, position.x - at.x);
    for (int i = 0; i < 8; ++i)
    {
        const float angle = bearing + (i & 1 ? -1.0f : 1.0f) * (0.4f + 0.35f * (i / 2));
        const Vec3 wanted = {at.x + std::cos(angle) * distance, position.y, at.z + std::sin(angle) * distance};
        const float there = frontCosine(face.x, face.z, at.x, at.z, wanted.x, wanted.z);
        Vec3 end;
        if (flatDistance(wanted, position) > 60.0f || !seesSide(there) || there >= bestCosine
            || !walkable(bot, own, wanted, end)
            || !clearLine(above(end, kEyes), above(at, 1.2f), target->getAIObject()))
            continue;
        best = end;
        bestCosine = there;
    }
    if (bestCosine >= 1.0f)
    {
        sayRefusal(bot, "shoots from where it is", "no way round the vehicle");
        return false;
    }
    startMove(bot, own, state, now, best, at, 0.0, "round a vehicle");
    return true;
}

// A high place with the objective in sight.
bool startOverwatch(Bot* bot, Information* own, State& state, double now, WeaponInfo* weapon)
{
    Vec3 flag = {0.0f, 0.0f, 0.0f};
    if (!objective(bot, flag))
        return false;
    const Vec3 position = own->getPosition();
    const float distance = flatDistance(position, flag);
    if (distance < 50.0f || distance > (weapon->getMaxRange() < 250.0f ? weapon->getMaxRange() : 250.0f))
        return false;
    state.overwatchAt = now + kOverwatchPause * 0.5;
    Vec3 best = position;
    float bestScore = -1000.0f;
    for (int i = -1; i < 24; ++i)           // here, then rings of 20, 40 and 60 m
    {
        Vec3 end = position;
        const float metres = i < 0 ? 0.0f : 20.0f * (i / 8 + 1);
        if (i >= 0)
        {
            const float angle = (i % 8) * 0.785398f;
            const Vec3 wanted = {position.x + std::cos(angle) * metres, position.y,
                                 position.z + std::sin(angle) * metres};
            if (!walkable(bot, own, wanted, end) || flatDistance(end, flag) < 50.0f)
                continue;
            end.y = groundNear(end.x, end.z, end.y);
        }
        const float score = end.y - metres * 0.05f;
        if (score > bestScore && end.y > flag.y + 2.0f
            && clearLine(above(end, kEyes), above(flag, kEyes), own->getAIObject()))
        {
            bestScore = score;
            best = end;
        }
    }
    if (!(bestScore > -1000.0f))
        return false;
    startMove(bot, own, state, now, best, flag, kHoldTime, "to watch the objective");
    return true;
}

// Whether the bot is on foot and free to do something of its own.
bool isFree(BotMain* bot, Information* own)
{
    IAIPlayer* const player = bot->getPlayer();
    return own && own->isOfType(ITSoldier) && own->getArmament() && own->getPhysical() && own->getMobile()
           && own->getControlInfo() && own->getUnit() && player && !bot->isAutoController() && !bot->isDead()
           && !bot->getManDown() && !own->getPhysical()->getManDown() && !bot->isJustSpawned() && !bot->getPlanLock()
           && own->getSoldierPose() != SPSwimming && !player->isClimbingLadder() && !player->isParachuting();
}

bool start(BotMain* bot, Information* own, State& state, double now)
{
    if (startSmoke(bot, own, state, now) || startFrag(bot, own, state, now))
        return true;
    if (followsPlayer(bot) || takesFlag(bot) || revives(bot))
    {
        state.moveDue = false;
        return false;
    }
    if (enemiesNear(bot, own->getPosition(), 20.0f, 3.0))
        return false;                       // it has to fight
    if (state.moveDue && now >= state.moveAt)
        return startRelocation(bot, own, state, now);
    std::vector<unsigned int>& weapons = own->getArmament()->getWeapons();
    for (std::size_t i = 0; i < weapons.size(); ++i)
    {
        WeaponInfo* const weapon = WeaponInfoManager::m_instance->getInformation(weapons[i]);
        if (!weapon || weapon->getAmmo() == 0)
            continue;
        const WeaponUse& use = weapon->getUse();
        if (use.role == WRAntiTank && use.antiTank.flank && now >= state.flankAt
            && startFlank(bot, own, state, now, weapon))
            return true;
        if (use.role == WRSniper && use.sniper.overwatch && now >= state.overwatchAt
            && !enemiesNear(bot, own->getPosition(), 1000.0f, 5.0)
            && startOverwatch(bot, own, state, now, weapon))
            return true;
    }
    return false;
}


// True when the bot may press: the weapon is in its hand and out (a press while it is being drawn is
// lost), and the arc ends close enough to the point.
class ReadyToThrow : public BAPCondition
{
public:
    explicit ReadyToThrow(BAPCondition* aimed) : m_aimed(aimed) { aimed->setOwner(this); }
    virtual ~ReadyToThrow() { delete m_aimed; }
    virtual BAPConditionType getConditionType() const { return BAPCTWeaponReadyToFire; }
    virtual bool evaluate(Bot* bot)
    {
        State& state = stateOf(bot);
        Information* const own = self(bot);
        IPIArmament* const armament = own ? own->getArmament() : 0;
        if (state.thrown || !armament)
            return false;
        WeaponInfo* const weapon = weaponAt(armament, state.weapon);
        if (!weapon || armament->getActiveWeapon() != state.weapon)
            state.stage = "not in the hand";
        else if (!weapon->getWeapon() || !weapon->getWeapon()->isReadyToFire())
            state.stage = "not ready";
        else if (state.backSince >= 0.0)
        {
            if (gameTime() > state.backSince + state.back + 2.0)
                state.backSince = -1.0;     // it did not leave his hand: once more
        }
        else if (!pointsThere(bot, state, weapon))
            return false;
        else if (state.back > 0.0f)
        {
            state.stage = "held back";
            ++state.presses;
            state.backSince = gameTime();   // finishesThrow holds the button
        }
        else
        {
            state.stage = "pressed";
            ++state.presses;
            return true;
        }
        return false;
    }

private:
    // Whether he knows the way and his hand points it.
    bool pointsThere(Bot* bot, State& state, WeaponInfo* weapon)
    {
        const brain::ThrowSearch* const search = brain::throwOf(bot);
        const Mat4& hand = weapon->getProjectileOrigin();
        const Vec3 from = {hand.m[12], hand.m[13], hand.m[14]};
        Vec3 way = {0.0f, 0.0f, 0.0f};
        state.stage = "not aimed";
        if (!search || !search->found() || !search->way(from, way) || way.x * hand.m[8] + way.y * hand.m[9] + way.z * hand.m[10] < kStraight)
            return false;
        state.back = search->held();
        return m_aimed != 0;
    }

    BAPCondition* m_aimed;
};

// Crouches until the time is over.
class Crouch : public BAPAIdle
{
public:
    explicit Crouch(double seconds)
        : BAPAIdle(checkPointer(new BAPConTime(seconds, false, false, false)), 0, kPattern) {}
    virtual bool execute(Bot* bot, bool& ok, bool& finished)
    {
        bot->requestSoldierPose(SPCrouching, false);
        return BAPAIdle::execute(bot, ok, finished);
    }
};

} // namespace

bool sniper(Bot* bot, const WeaponInfo* weapon)
{
    const WeaponRole role = weapon ? weapon->getUse().role : WRUndeclared;
    return role == WRUndeclared ? bot->getSpawnKit() == 1 : role == WRSniper;
}

namespace {

// Whether a flash there takes him, or one of his own, with it: that close, and nothing in between.
bool blindsOwn(Bot* bot, const Vec3& at, float radius)
{
    const std::vector<IAIPlayer*>& players =
        static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)->getAllPlayers();
    for (std::size_t i = 0; i < players.size(); ++i)
    {
        IAIPlayer* const player = players[i];
        IAIObject* const object = player && player->getSide() == bot->getSide() && player->getIsAlive() ? player->getCurrentVehicle() : 0;
        if (object && flatDistance(object->getPosition(), at) < radius && clearLine(above(at, 0.4f), above(object->getPosition(), 0.4f), object))
            return true;
    }
    return false;
}

} // namespace

bool holds(Bot* bot, WeaponInfo* weapon, Information* target, const SensedObject* sensed)
{
    const WeaponUse& use = weapon->getUse();
    const double now = gameTime();
    if (use.role == WRAntiTank)
    {
        if (target->isOfType(ITSoldier) || use.antiTank.maxShooters <= 0
            || shooters.others(now, bot->getBotId(), bot->getSide(), target->getHandle()) < use.antiTank.maxShooters)
            return false;
        sayRefusal(bot, "keeps its antitank weapon", "enough others shoot at this vehicle");
        return true;
    }
    // [CHOSEN, not recovered] docs/bot-brain.md, "What he throws": at one who hides he throws with a plan of his own, startFrag. The arcs of the
    // original always went for the sky and mostly went off up there.
    if (brain::leads(bot) && sensed && isLobbed(use.role) && target->isOfType(ITSoldier)
        && (use.role == WRLauncher || (sensed->m_flags & SensedObject::SENSE_INDIRECT)))
        return true;
    if (!isLobbed(use.role) || !sensed)
        return false;
    if (use.grenade.onlyHidden && !(sensed->m_flags & SensedObject::SENSE_INDIRECT))
        return true;                        // in the open he shoots; nothing to report
    const Vec3& at = sensed->m_lastSeenPosition;
    const int ammo = weapon->getAmmo();
    const float blast = weapon->getExplosionRadius() > 8.0f ? weapon->getExplosionRadius() : 8.0f;
    const char* why = 0;
    if (ammo != -1 && ammo <= use.grenade.keep)
        why = "its last ones";
    else if (use.grenade.minEnemies > 1 && enemiesNear(bot, at, blast, 10.0) < use.grenade.minEnemies)
        why = "too few enemies there";
    else if (friendNear(bot, at, use.grenade.friendlyRadius))
        why = "a friend is too close";
    else if (brain::oursComeBy(bot, at, use.grenade.friendlyRadius))
        why = "a friend is on his way there";
    else if (use.role == WRFlash && blindsOwn(bot, at, blast * 1.4f))
        why = "it would blind one of his own";
    else if ((use.role == WRTearGas || use.role == WRFlash) && !target->isOfType(ITSoldier))
        why = "gas is for men";
    else
        why = grenades.refuses(now, bot->getBotId(), bot->getSide(), squadOf(bot), at.x, at.z, use.grenade.delay,
                               use.grenade.squadDelay, use.role == WRTearGas ? std::max(use.grenade.targetDelay, 25.0f) : use.grenade.targetDelay);
    if (why)
        sayRefusal(bot, "keeps its grenade", why);
    return why != 0;
}

void chose(Bot* bot, WeaponInfo* weapon, Information* target, const SensedObject* sensed)
{
    const WeaponRole role = weapon->getUse().role;
    if (role == WRAntiTank && !target->isOfType(ITSoldier))
        shooters.aims(gameTime(), bot->getBotId(), bot->getSide(), target->getHandle());
    else if (isLobbed(role) && sensed)
        grenades.claim(gameTime(), bot->getBotId(), bot->getSide(), squadOf(bot), sensed->m_lastSeenPosition.x,
                       sensed->m_lastSeenPosition.z);
}

float targetFactor(const WeaponInfo* weapon, Information* target)
{
    if (!weapon || weapon->getUse().role != WRSniper || !weapon->getUse().sniper.priority)
        return 1.0f;
    if (!target->isOfType(ITSoldier))
        return target->getMobile() ? 1.0f : 2.0f;       // a gun with a man behind it
    IAIPlayer* const player =
        static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)->getPlayerFromId(target->getPlayerId());
    const int kit = player ? player->getSpawnKit() : -1;
    return kit == 5 ? 3.0f : kit == 1 ? 2.5f : 1.0f;    // medics, snipers
}

float friendlyRadius(const WeaponInfo* weapon)
{
    return isLobbed(weapon->getUse().role) ? weapon->getUse().grenade.friendlyRadius : 7.0f;
}

void fired(Bot* bot, WeaponInfo* weapon)
{
    const WeaponUse& use = weapon->getUse();
    Information* const own = self(bot);
    if (weapon->getIsThrown())
        brain::hasThrown(bot);
    if (use.role == WRUndeclared || !own || !own->isOfType(ITSoldier))
        return;
    const double now = gameTime();
    State& state = stateOf(bot);
    state.backSince = -1.0;
    if (const brain::ThrowSearch* const way = flies(state) && !state.thrown && isLobbed(use.role) == (state.kind == KindFrag) ? brain::throwOf(bot) : 0)
    {
        const Vec3 &to = state.goal, &ends = way->landing().at;
        autoControllerAiLog("throw: bot %u %s, %.2f of its speed, %s%s, for %.1f/%.1f/%.1f, ends at %.1f/%.1f/%.1f, up %.0f m, %d touches, %.1f m beside, %d flights",
                            bot->getBotId(), weapon->getWeapon()->getName().c_str(), way->share(), way->steep() ? "steep" : "flat", way->aside() ? " off a wall" : "", to.x, to.y,
                            to.z, ends.x, ends.y, ends.z, way->landing().top, way->landing().bounces, way->miss(), way->flights());
    }
    Information* const target = informationManager->getInformation(bot->getFiringTarget());
    const bool planned = state.kind == KindFrag;
    const Vec3 at = planned ? state.goal : target ? target->getPosition() : own->getPosition();
    if (isLobbed(use.role))
    {
        const Throw thrown = grenades.threw(now, bot->getBotId(), bot->getSide(), squadOf(bot), at.x, at.z);
        if (planned)
        {
            state.thrown = true;
            state.until = now + 3.0;
        }
        autoControllerAiLog("gadget: bot %u throws %s at %.0f/%.0f, %.0f m away", bot->getBotId(),
                            weapon->getWeapon()->getName().c_str(), thrown.x, thrown.z,
                            flatDistance(own->getPosition(), at));
    }
    else if (use.role == WRSmoke)
    {
        const bool planned = state.kind == KindSmoke;
        const Vec3 there = planned ? state.goal : own->getPosition();
        smokes.threw(now, bot->getBotId(), bot->getSide(), squadOf(bot), there.x, there.z);
        if (planned)
        {
            state.thrown = true;
            state.until = now + state.wait + 4.0;
            if (state.rescue)
            {
                const Cloud cloud = {bot->getSide(), there.x, there.z, now, use.smoke.waitTime};
                rescues.push_back(cloud);
            }
        }
        autoControllerAiLog("gadget: bot %u throws smoke at %.0f/%.0f, %.0f m away: %s", bot->getBotId(), there.x,
                            there.z, flatDistance(own->getPosition(), there), planned ? state.why : "by itself");
    }
    else if (use.role == WRAntiTank && use.antiTank.moveAfterShot)
    {
        // A missile that has to be guided needs the bot to stay for a while.
        state.moveDue = true;
        state.moveAt = now + (weapon->getWeaponGuidanceType() > 1 ? 5.0 : 0.7);
        state.moveMetres = 10.0f;
        state.moveHides = true;
        state.shotAt = at;
    }
    else if (use.role == WRSniper && use.sniper.shotsBeforeMove > 0 && ++state.shots >= use.sniper.shotsBeforeMove)
    {
        state.shots = 0;
        state.moveDue = use.sniper.moveDistance > 1.0f;
        state.moveAt = now + 0.7;
        state.moveMetres = use.sniper.moveDistance;
        state.moveHides = false;
        state.shotAt = at;
    }
}

float reviveRadius(Information* own)
{
    float radius = 40.0f;
    std::vector<unsigned int>& weapons = own->getArmament()->getWeapons();
    for (std::size_t i = 0; i < weapons.size(); ++i)
    {
        WeaponInfo* const weapon = WeaponInfoManager::m_instance->getInformation(weapons[i]);
        if (weapon && weapon->getUse().role == WRRevive)
            radius = weapon->getUse().revive.radius;
    }
    return radius;
}

const char* reviveWaits(Bot* bot, Information* own, Information* wounded)
{
    const double now = gameTime();
    const Vec3& at = wounded->getPosition();
    for (std::size_t i = 0; i < rescues.size();)
    {
        const Cloud& cloud = rescues[i];
        if (now - cloud.time > 10.0 || cloud.time > now + 1.0)
        {
            rescues.erase(rescues.begin() + i);
            continue;
        }
        if (cloud.side == bot->getSide() && now - cloud.time < cloud.wait
            && std::fabs(cloud.x - at.x) < kSamePlace && std::fabs(cloud.z - at.z) < kSamePlace)
            return "the smoke is still thin";
        ++i;
    }
    int most = -1;
    std::vector<unsigned int>& weapons = own->getArmament()->getWeapons();
    for (std::size_t i = 0; i < weapons.size(); ++i)
    {
        WeaponInfo* const weapon = WeaponInfoManager::m_instance->getInformation(weapons[i]);
        if (weapon && weapon->getUse().role == WRRevive)
            most = weapon->getUse().revive.maxEnemies;
    }
    if (most < 0)
        return 0;
    // Those who look through smoke do not count.
    IAIGameEffector* const effector = static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector);
    int count = 0;
    const std::map<unsigned int, SensedObject*>& seen = bot->getSensedObjects();
    for (std::map<unsigned int, SensedObject*>::const_iterator it = seen.begin(); it != seen.end(); ++it)
    {
        if (enemy(bot, it->second, 10.0) && flatDistance(it->second->m_lastSeenPosition, at) < 30.0f
            && !effector->smokeHides(above(it->second->m_lastSeenPosition, kEyes), above(at, 0.5f)))
            ++count;
    }
    if (count <= most)
        return 0;
    sayRefusal(bot, "does not revive", "too many enemies there");
    return "too many enemies there";
}

bool throws(Bot* bot)
{
    const State& state = stateOf(bot);
    return flies(state) && !state.thrown && gameTime() - state.since < 4.0;
}

namespace {

// How hard he would throw it if he let go now, as the bar of a player shows it.
float strengthNow(Bot* bot, const State& state)
{
    Information* const own = self(bot);
    IPIArmament* const armament = own ? own->getArmament() : 0;
    WeaponInfo* const weapon = armament && armament->getActiveWeapon() == state.weapon ? weaponAt(armament, state.weapon) : 0;
    return weapon ? weapon->getHeat() : 1.0f;
}

} // namespace

bool lobsAtGroup(Bot* bot)
{
    return stateOf(bot).group && throws(bot);
}

bool pullsBack(Bot* bot)
{
    const State& state = stateOf(bot);
    if (!flies(state) || state.thrown || state.backSince < 0.0 || gameTime() > state.backSince + state.back + 0.5)
        return false;
    // Until the bar shows as much, a tick before: it takes him one to let go.
    const brain::ThrowSearch* const search = brain::throwOf(bot);
    return search && strengthNow(bot, state) < search->share() - 0.034f;
}

bool dosesThrow(Bot* bot)
{
    const State& state = stateOf(bot);
    return flies(state) && !state.thrown && state.backSince >= 0.0;
}

bool throwWay(Bot* bot, const Vec3& from, Vec3& way, Vec3& ends)
{
    const State& state = stateOf(bot);
    Information* const own = flies(state) && !state.thrown ? self(bot) : 0;
    IPIArmament* const armament = own ? own->getArmament() : 0;
    WeaponInfo* const weapon = armament && armament->getActiveWeapon() == state.weapon ? weaponAt(armament, state.weapon) : 0;
    if (!weapon)
        return false;
    // From where it really leaves; he does not start all over while he already pulls it back.
    const bool smoke = state.kind == KindSmoke;
    if (state.backSince < 0.0)
        brain::throwWays(bot, weapon, from, state.goal, smoke ? 3.0f : goodThrow(weapon), smoke ? 2.0f : weapon->getExplosionRadius() + 1.5f, 0.3f);
    const brain::ThrowSearch* const search = brain::throwOf(bot);
    // He has let go of the button and it is about to leave his hand: that hard it is, whatever he meant.
    const float strength = state.backSince >= 0.0 && !pullsBack(bot) ? weapon->getHeat() : 0.0f;
    if (!search || !search->way(from, way, strength > 0.15f ? strength : 0.0f))
        return false;
    ends = search->landing().at;
    return true;
}

bool holdsThrow(Bot* bot)
{
    const State& state = stateOf(bot);
    return flies(state) && gameTime() < state.until;
}

namespace {

// The weapon in his hand, he has looked again from where it really leaves, and it does not get there.
bool hopeless(Bot* bot, const State& state)
{
    const brain::ThrowSearch* const search = brain::throwOf(bot);
    return search && search->done() && !search->found() && brain::throwing::distance(search->goal(), state.goal) < 0.5f;
}

} // namespace

Step decide(BotMain* bot, BotScript* plan, bool busy)
{
    const double now = gameTime();
    State& state = stateOf(bot);
    Information* const own = self(bot);
    const bool ours = plan && static_cast<BAPStatement*>(plan)->getPatternId() == kPattern;
    if (own && own->isOfType(ITSoldier) && bot->getCurrentEquipment() != state.soldier)
    {
        state = State();                    // it spawned
        state.soldier = bot->getCurrentEquipment();
    }
    if (state.kind != KindNone)
    {
        const char* over = 0;
        if (!isFree(bot, own))
            over = "it has other things to do";
        else if (flies(state))
        {
            if (state.thrown && (!ours || now > state.until))
                over = "done";
            else if (!state.thrown && state.backSince >= 0.0 && now < state.backSince + state.back + 1.5)
                over = 0;                   // his arm is back: let go now, it would fall at the feet of his own
            else if (state.kind == KindFrag && !state.thrown && friendNear(bot, state.goal, 10.0f))
                over = "one of his own is there";
            else if (!state.thrown && state.backSince < 0.0 && hopeless(bot, state))
                over = "there is no way to get it there from here";
            else if (now > state.until)
                over = "it could not throw in time";
            else if (enemiesNear(bot, own->getPosition(), 10.0f, 2.0))
                over = "an enemy is close";
        }
        else
        {
            const bool arrived = flatDistance(own->getPosition(), state.goal) < 4.0f;
            if (!ours || now > state.until)
                over = arrived ? "done" : ours ? "it took too long" : "the way is blocked";
            else if (takesFlag(bot) || revives(bot) || followsPlayer(bot))
                over = "it has other things to do";
            else if (enemiesNear(bot, own->getPosition(), state.hold > 0.0 ? 1000.0f : 20.0f, 1.5))
                over = "an enemy is in sight";
        }
        if (flies(state) && !state.thrown)
        {
            if (over)
                bookOf(state).giveUp(now, bot->getBotId());
            else
                bookOf(state).claim(now, bot->getBotId(), bot->getSide(), squadOf(bot), state.goal.x, state.goal.z);
        }
        if (!over && flies(state) && state.thrown && !state.after)
        {
            state.after = true;
            return StepNew;
        }
        if (!over)
            return ours ? StepKeep : StepNew;       // the throw did not come off: once more, until `until`
        autoControllerAiLog("gadget: bot %u ends after %.0f s (%s): %s", bot->getBotId(), now - state.since, state.why,
                            over);
        if (flies(state) && !state.thrown)
            autoControllerAiLog("gadget: bot %u did not throw its %s: %s, %d presses", bot->getBotId(), state.kind == KindFrag ? "grenade" : "smoke", state.stage,
                                state.presses);
        if (state.kind == KindMove && state.hold > 0.0)
            state.overwatchAt = now + kOverwatchPause;
        state.kind = KindNone;
        state.hold = 0.0;
        state.checkAt = now + 1.0;
        return ours ? StepEnd : StepNone;
    }
    if (ours)
        return StepEnd;
    if (now < state.checkAt || !isFree(bot, own))
        return StepNone;
    state.checkAt = now + 0.5;
    return (busy ? startFrag(bot, own, state, now) : start(bot, own, state, now)) ? StepNew : StepNone;
}

BotScript* build(BotMain* bot)
{
    State& state = stateOf(bot);
    Information* const own = self(bot);
    if (state.kind == KindNone || !own)
        return 0;
    if (bot->getDebugger())
        static_cast<BotScriptDebugger*>(bot->getDebugger())->clear();
    BAPContext* const context = bot->getScriptContext();
    context->clear();
    const Vec3 position = own->getPosition();
    const Vec3 zero = {0.0f, 0.0f, 0.0f};
    BAPCombinerSerial* const steps = checkPointer(new BAPCombinerSerial(kPattern, -1));
    if (flies(state) && !state.after)
    {
        IPIArmament* const armament = own->getArmament();
        const unsigned int fire = static_cast<unsigned int>(weaponAt(armament, state.weapon)->getWeaponFire());
        steps->addStatement(checkPointer(new BAPAChangeWeapon(bot, state.weapon, kPattern)));
        // As the fire plans throw: aim, and press once the arc ends close to the point.
        BAPVariable<Vec3>* const point = checkPointer(new BAPVariable<Vec3>(context, above(state.goal, 0.3f)));
        context->addVariable(point);
        BAPAAimAt* const aim = checkPointer(new BAPAAimAtPoint(bot, point, zero, checkPointer(new BAPConFalse()),
                                                               own->getControlInfo()->getAimControls(), kPattern, 0, 0));
        // It never ends by itself: the trigger presses again until the smoke is in the air, then `decide` asks for
        // the second part.
        BAPCombinerParallel* const shot = checkPointer(new BAPCombinerParallel(kPattern, false, -1, true));
        shot->addStatement(aim);
        shot->addStatement(checkPointer(new BAPATrigger(
            static_cast<io::PlayerInputMap>(fire),
            checkPointer(new ReadyToThrow(     // the way his hand points
                checkPointer(new BAPCConPrecision(bot->getCurrentEquipment(), aim, 2.5f, false, false, true)))), 0,
            1ULL << (fire & 63u), kPattern, 0.0, true)));
        BAPCombinerParallel* const block = checkPointer(new BAPCombinerParallel(kPattern, true, -1, false));
        block->addStatement(checkPointer(new BAPAResetControls(true, true, true, kPattern)));
        block->addStatement(checkPointer(new BAPAOverrideSensingAgent()));
        block->addStatement(shot);
        steps->addStatement(block);
    }
    else if (flies(state))
    {
        IPIArmament* const armament = own->getArmament();
        steps->addStatement(checkPointer(new BAPAResetControls(true, true, true, kPattern)));
        steps->addStatement(checkPointer(new BAPAIdle(      // the end of the throw
            checkPointer(new BAPConTime(0.7, false, false, false)), 0, kPattern)));
        if (state.wait > 0.0f)
            steps->addStatement(checkPointer(new Crouch(state.wait)));
        if (weaponAt(armament, state.previous) && state.previous != state.weapon)
            steps->addStatement(checkPointer(new BAPAChangeWeapon(bot, state.previous, kPattern)));
    }
    else
    {
        const Vec3 way = {state.goal.x - position.x, state.goal.y - position.y, state.goal.z - position.z};
        const Vec3 look = {state.look.x - state.goal.x, state.look.y - state.goal.y, state.look.z - state.goal.z};
        const float speed = own->getMobile()->getMaxSpeed();
        if (flatDistance(position, state.goal) > 3.0f)
        {
            steps->addStatement(checkPointer(new BAPASetSensingAgentFocus(0.5f, way, kPattern, false)));
            steps->addStatement(checkPointer(new BAPAMoveToFinding(bot, state.goal, speed, speed, 0,
                                                                   own->getControlInfo()->getDriveControls(), kPattern,
                                                                   2.0f, 0.0f)));
            steps->addStatement(checkPointer(new BAPAResetControls(true, true, true, kPattern)));
        }
        steps->addStatement(checkPointer(new BAPASetSensingAgentFocus(0.5f, look, kPattern, false)));
        if (state.hold > 0.0)
            steps->addStatement(checkPointer(new Crouch(state.hold)));
    }
    return checkPointer(new BAPIWMoveTo(state.goal, steps, kPattern));
}

} // namespace gadget
} // namespace ai
} // namespace hfe
} // namespace dice
