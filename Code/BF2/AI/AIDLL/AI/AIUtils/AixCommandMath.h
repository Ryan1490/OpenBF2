#pragma once
// [CHOSEN, not recovered] AIX build: the decisions of the Advanced commander that do not touch the
// game, kept apart so that Code/Tests/commander.cpp can test them.
#include <string>

namespace dice { namespace hfe { namespace ai { namespace aixcmd {

// ---- The defend loop
// Retail (SquadCoordinator::update, ELF 0x1A3450) releases a squad defending a flag its side owns
// as soon as the enemy owns any takeable flag; the AI commander orders it back at once, about every
// 1.2 s (Commander.log, series C1). Advanced keeps the order this long before that release.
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
// waiting to spawn already has the kit, and only for a kit this side has.
inline bool orientThisBot(int wanted, bool isLeader, int membersWithKit, bool kitAvailable)
{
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

} } } }
