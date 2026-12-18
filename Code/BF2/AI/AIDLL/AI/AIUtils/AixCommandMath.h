#pragma once
// [CHOSEN, not recovered] AIX build: the decisions of the Advanced commander that do not touch the
// game, kept apart so that Code/Tests/commander.cpp can test them.
#include <cmath>
#include <string>

namespace dice { namespace hfe { namespace ai { namespace aixcmd {

// ---- The defend loop
// Retail (SquadCoordinator::update, ELF 0x1A3450) releases a squad defending a flag its side owns
// as soon as the enemy owns any takeable flag; the AI commander orders it back at once, about every
// 1.2 s (Commander.log, series C1). Advanced keeps the order this long before that release.
// The Advanced commander's functions, each switched by `aiSettings.commanderFeature <Name> 0|1` (on by
// default under Advanced, all off under Legacy). The last four are planned: accepted, not used yet.
enum Feature
{
    FeatureDefendHold,     // a defending squad holds 60 s before the retail release
    FeatureLostOrders,     // destroy, mines, attack a flag, commander repair reach bot squads
    FeatureOrderKits,      // a spawning bot takes the kit its squad's order needs
    FeatureMapTargets,     // orders on an object: map pick, the goal follows it, destroy and repair it
    FeatureAITargets,      // the AI commander orders destroy and repair on objects
    FeatureSquadOrders,    // board, drop, wait, regroup inside a squad
    FeatureObjectTargets,  // a destroy or repair order without an object takes the nearest one: empty
                           // vehicles and commander assets included; bots fire at it even empty
    FeatureTransport,
    FeatureFireSupport,
    FeatureLogistics,
    FeatureRequests,
    FeatureCount
};

inline const char* featureName(int feature)
{
    static const char* const names[FeatureCount] = {"DefendHold", "LostOrders", "OrderKits", "MapTargets", "AITargets",
                                                     "SquadOrders", "ObjectTargets", "Transport", "FireSupport", "Logistics", "Requests"};
    return feature >= 0 && feature < FeatureCount ? names[feature] : "?";
}

inline std::string lowerCase(std::string text)
{
    for (std::size_t i = 0; i < text.size(); ++i)
        if (text[i] >= 'A' && text[i] <= 'Z')
            text[i] = static_cast<char>(text[i] - 'A' + 'a');
    return text;
}

// -1 for an unknown name.
inline int featureFromName(const std::string& name)
{
    const std::string wanted = lowerCase(name);
    for (int feature = 0; feature < FeatureCount; ++feature)
        if (lowerCase(featureName(feature)) == wanted)
            return feature;
    return -1;
}

// 1 (1, on, true), 0 (0, off, false), -1 otherwise.
inline int switchValue(const std::string& value)
{
    const std::string text = lowerCase(value);
    if (text == "1" || text == "on" || text == "true")
        return 1;
    if (text == "0" || text == "off" || text == "false")
        return 0;
    return -1;
}

const double kDefendHoldSeconds = 60.0;

inline bool releaseDefendOnOwned(bool advanced, double missionAge)
{
    return !advanced || missionAge >= kDefendHoldSeconds;
}

// ---- Orders retail drops
// What a squad does with an order: BotSquad::OrderType for the retail mission, and our action.
enum OrderAction { ActionNone, ActionAttack, ActionDefend, ActionMove, ActionRepair, ActionDestroy, ActionMines };

struct RoutedOrder
{
    int botOrder;          // BotSquad::OrderType: 0 attack, 1 defend, 2 move, 3 repair
    OrderAction action;
};

// Engine order ids (SquadOrder::orderId) that the AI event listener drops in retail: 8 destroy,
// 9 mines, 10 attack a flag, and 7 repair from the commander (a squad leader's repair already
// reaches the bots). Mines hold the point until the mine AI exists (AixMinesOrder.h).
inline bool routeLostOrder(int orderId, bool commander, RoutedOrder& out)
{
    switch (orderId)
    {
    case 10: out.botOrder = 0; out.action = ActionAttack; return true;
    case 8: out.botOrder = 0; out.action = ActionDestroy; return true;
    case 9: out.botOrder = 1; out.action = ActionMines; return true;
    case 7:
        if (!commander)
            return false;
        out.botOrder = 3;
        out.action = ActionRepair;
        return true;
    default:
        return false;
    }
}

// ---- Kits
// KitType values (GameLogicConsole: KTSpecops 0 .. KTAT 6); 13 is retail's "no kit" (no wish here).
enum KitSlot { KitSpecOps = 0, KitSniper = 1, KitAssault = 2, KitSupport = 3, KitEngineer = 4, KitMedic = 5, KitAT = 6, KitNone = 13 };

// The kit an order wants: a vehicle to destroy wants anti-tank, an object C4 (spec ops); repair and
// mines an engineer; a defence against armour anti-tank. KitNone: the retail choice stands.
inline int kitForAction(OrderAction action, bool armour)
{
    switch (action)
    {
    case ActionDestroy: return armour ? KitAT : KitSpecOps;
    case ActionRepair:
    case ActionMines: return KitEngineer;
    case ActionDefend: return armour ? KitAT : KitNone;
    default: return KitNone;
    }
}

// Only one bot of the squad is oriented: never its leader, not when a living member or a bot
// waiting to spawn already has the kit, only for a kit this side has, and never the bot retail
// made the squad's medic (BotSpawner::findSuitableKit gives a medic to a squad that has none).
inline bool orientThisBot(int wanted, int retailKit, bool isLeader, int membersWithKit, bool kitAvailable,
                          bool squadHasMedic)
{
    if (retailKit == KitMedic && !squadHasMedic)
        return false;
    return wanted != KitNone && !isLeader && membersWithKit == 0 && kitAvailable;
}

// The kit choice, reserved for later work: today only a spawn slot. templateName (a kit template
// that is not one of the side's spawn kits) and pickUp (take the kit from the ground) are left empty
// and false until that work is done; the spawn code reads slot only.
struct KitChoice
{
    int slot;
    std::string templateName;
    bool pickUp;
};

inline KitChoice kitChoiceForSlot(int slot)
{
    KitChoice choice;
    choice.slot = slot;
    choice.pickUp = false;
    return choice;
}

// An order on an object (the commander picked it on the map): the squad's goal follows it once it
// moved more than 10 m from the last goal (checked every 2 s, AixCommand.h).
const float kFollowDistance = 10.0f;
inline bool followMoves(float goalX, float goalZ, float targetX, float targetZ)
{
    const float dx = targetX - goalX;
    const float dz = targetZ - goalZ;
    return dx * dx + dz * dz > kFollowDistance * kFollowDistance;
}

// The AI's health (IPIPhysical::getHealth) is a fraction of the maximum, which is in points (measured:
// "1 of 800" for an intact vehicle, series C5). A value above 1 is taken as points.
inline float healthFraction(float health, float maxHealth)
{
    return health > 1.0f && maxHealth > 0.0f ? health / maxHealth : health;
}
// The AI commander sends an engineer below half health; a wreck (0) is past repair.
inline bool needsRepair(float health, float maxHealth)
{
    const float fraction = healthFraction(health, maxHealth);
    return fraction > 0.0f && fraction < 0.5f;
}
inline bool isRepaired(float health, float maxHealth)
{
    return healthFraction(health, maxHealth) >= 0.99f;
}

// The ordered target weighs 3 times more in a squad member's choice of target (BBFire).
inline float targetScoreFactor(bool orderedTarget)
{
    return orderedTarget ? 3.0f : 1.0f;
}

// Where an engineer repairs an object: on its side of the target, 60 % of the bounding radius from
// the centre (at least 1.5 m, the wrench's reach), after walking to 3 m beyond (BBPBridgeRepair's
// stand position and end). An engineer on the target works from the east.
struct RepairSpot
{
    float standX, standZ;
    float endX, endZ;
};
inline RepairSpot repairSpot(float targetX, float targetZ, float botX, float botZ, float radius)
{
    float dx = botX - targetX;
    float dz = botZ - targetZ;
    const float length = std::sqrt(dx * dx + dz * dz);
    if (length < 0.01f)
    {
        dx = 1.0f;
        dz = 0.0f;
    }
    else
    {
        dx /= length;
        dz /= length;
    }
    const float reach = radius * 0.6f > 1.5f ? radius * 0.6f : 1.5f;
    RepairSpot spot;
    spot.endX = targetX + dx * reach;
    spot.endZ = targetZ + dz * reach;
    spot.standX = spot.endX + dx * 3.0f;
    spot.standZ = spot.endZ + dz * 3.0f;
    return spot;
}

// ---- Squad orders (step 2 of the commander plan, AixSquadOrders.h): board a vehicle, ride to a drop
// point, get out, wait, regroup; the squad's previous order comes back after.
// ---- The object an order without one lands on (FeatureObjectTargets).
const float kSnapDistance = 30.0f;   // the commander's click on the map is not precise

// Candidate's distance to the order's point, or -1 when it cannot take the order: destroy wants
// anything not of the squad's side and not a wreck (side 0: an empty vehicle or a neutral asset);
// repair wants the squad's side or side 0, damaged and not a wreck - unless the wreck can be repaired
// (ObjectTemplate.armor.canBeRepairedWhenWreck, a destroyed bridge segment).
inline float snapCandidate(bool destroy, int squadSide, int objectSide, float healthFraction, float distance,
                           bool repairableWreck = false)
{
    if (distance > kSnapDistance || (healthFraction <= 0.0f && (destroy || !repairableWreck)))
        return -1.0f;
    if (destroy)
        return objectSide != squadSide ? distance : -1.0f;
    return (objectSide == squadSide || objectSide == 0) && healthFraction < 0.99f ? distance : -1.0f;
}

enum SquadOrderKind
{
    SquadOrderNone,
    SquadOrderTransport,   // board the nearest vehicle, ride to the point, get out
    SquadOrderBoard,       // board the nearest vehicle and stay aboard
    SquadOrderWait,        // hold where the squad is for a time
    SquadOrderRegroup,     // gather on the leader
    SquadOrderCancel
};

inline SquadOrderKind squadOrderFromName(const std::string& name)
{
    const std::string text = lowerCase(name);
    if (text == "transport")
        return SquadOrderTransport;
    if (text == "board")
        return SquadOrderBoard;
    if (text == "wait")
        return SquadOrderWait;
    if (text == "regroup")
        return SquadOrderRegroup;
    if (text == "cancel")
        return SquadOrderCancel;
    return SquadOrderNone;
}

inline const char* squadOrderName(SquadOrderKind kind)
{
    static const char* const names[] = {"none", "transport", "board", "wait", "regroup", "cancel"};
    return kind >= SquadOrderNone && kind <= SquadOrderCancel ? names[kind] : "?";
}

enum SquadPhase
{
    PhaseNone,
    PhaseBoarding,
    PhaseRiding,
    PhaseDropping,
    PhaseWaiting,
    PhaseRegrouping,
    PhaseDone
};

inline const char* phaseName(SquadPhase phase)
{
    static const char* const names[] = {"none", "boarding", "riding", "dropping", "waiting", "regrouping", "done"};
    return phase >= PhaseNone && phase <= PhaseDone ? names[phase] : "?";
}

// What the squad looks like now.
struct SquadView
{
    int alive;               // living members
    int aboard;              // living members in the order's vehicle
    bool vehicleUsable;      // the vehicle still exists and is not a wreck
    float distanceToDrop;    // the vehicle's distance to the drop point (XZ)
    float vehicleSpeed;
    float spreadFromLeader;  // the farthest living member from the leader (XZ)
    bool hasDrop;            // a drop point was given (transport), else the squad stays aboard
};

struct PhaseClock
{
    double since;            // the phase's start
    double until;            // waiting: its end
    float bestDistance;      // riding: the closest the vehicle came to the drop point
    double bestAt;
};

inline PhaseClock startPhase(double now)
{
    PhaseClock clock;
    clock.since = now;
    clock.until = now;
    clock.bestDistance = 1.0e9f;
    clock.bestAt = now;
    return clock;
}

const double kBoardingSeconds = 60.0;   // then the squad rides with whoever is aboard
const float kDropDistance = 25.0f;      // the vehicle stops within this of the point
const float kDropSpeed = 3.0f;
const double kStuckSeconds = 60.0;      // stopped (below kMovingSpeed) this long: get out where it is
const double kDetourSeconds = 180.0;    // moving but no 5 m of progress this long (lost on a detour)
const float kMovingSpeed = 2.0f;
const double kDroppingSeconds = 20.0;
const float kRegroupDistance = 20.0f;
const double kRegroupSeconds = 45.0;

// The next phase. Riding keeps its progress in the clock; the caller restarts the clock on a change.
inline SquadPhase nextPhase(SquadPhase phase, const SquadView& v, double now, PhaseClock& clock)
{
    switch (phase)
    {
    case PhaseBoarding:
        if (!v.vehicleUsable)
            return PhaseDone;
        if (v.alive > 0 && v.aboard >= v.alive)
            return PhaseRiding;
        if (now - clock.since >= kBoardingSeconds)
            return v.aboard > 0 ? PhaseRiding : PhaseDone;
        return PhaseBoarding;
    case PhaseRiding:
        if (!v.vehicleUsable)
            return PhaseDropping;
        if (!v.hasDrop)
            return PhaseRiding;
        if (v.distanceToDrop < kDropDistance && v.vehicleSpeed < kDropSpeed)
            return PhaseDropping;
        if (v.distanceToDrop < clock.bestDistance - 5.0f)
        {
            clock.bestDistance = v.distanceToDrop;
            clock.bestAt = now;
        }
        if (v.vehicleSpeed >= kMovingSpeed)
            clock.until = now;            // riding: the last time the vehicle moved
        if (now - clock.until > kStuckSeconds || now - clock.bestAt > kDetourSeconds)
            return PhaseDropping;
        return PhaseRiding;
    case PhaseDropping:
        if (v.aboard == 0 || now - clock.since >= kDroppingSeconds)
            return PhaseDone;
        return PhaseDropping;
    case PhaseWaiting:
        return now >= clock.until ? PhaseDone : PhaseWaiting;
    case PhaseRegrouping:
        if (v.spreadFromLeader < kRegroupDistance || now - clock.since >= kRegroupSeconds)
            return PhaseDone;
        return PhaseRegrouping;
    default:
        return phase;
    }
}

} } } }
