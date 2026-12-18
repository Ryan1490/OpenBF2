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
    FeatureTransport,
    FeatureFireSupport,
    FeatureLogistics,
    FeatureRequests,
    FeatureCount
};

inline const char* featureName(int feature)
{
    static const char* const names[FeatureCount] = {"DefendHold", "LostOrders", "OrderKits", "MapTargets", "AITargets",
                                                     "SquadOrders", "Transport", "FireSupport", "Logistics", "Requests"};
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

} } } }
