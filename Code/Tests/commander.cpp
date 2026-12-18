// [CHOSEN, not recovered] Tests of AixCommandMath.h. Build: cl /EHsc /W4 /std:c++17 commander.cpp
#include "../BF2/AI/AIDLL/AI/AIUtils/AixCommandMath.h"
#include <cstdio>

using namespace dice::hfe::ai::aixcmd;
static int g_failures = 0;
static void check(bool ok, const char* what) { if (!ok) { std::printf("FAIL: %s\n", what); ++g_failures; } }

int main()
{
    // The defend loop: Legacy releases at once (retail); Advanced holds the order first.
    check(releaseDefendOnOwned(false, 0.0), "legacy: released at once");
    check(!releaseDefendOnOwned(true, 0.5), "advanced: held after 0.5 s");
    check(!releaseDefendOnOwned(true, kDefendHoldSeconds - 1.0), "advanced: held just before the hold time");
    check(releaseDefendOnOwned(true, kDefendHoldSeconds), "advanced: released after the hold time");

    // Orders retail drops reach the bots in Advanced; the others are not ours.
    RoutedOrder r;
    check(routeLostOrder(10, true, r) && r.botOrder == 0 && r.action == ActionAttack, "attack cp: attack");
    check(routeLostOrder(8, true, r) && r.botOrder == 0 && r.action == ActionDestroy, "destroy: attack the point");
    check(routeLostOrder(8, false, r) && r.action == ActionDestroy, "destroy from a squad leader");
    check(routeLostOrder(9, true, r) && r.botOrder == 1 && r.action == ActionMines, "mines: hold the point");
    check(routeLostOrder(7, true, r) && r.botOrder == 3 && r.action == ActionRepair, "commander repair");
    check(!routeLostOrder(7, false, r), "squad repair: retail already handles it");
    for (int id = 0; id <= 6; ++id)
        check(!routeLostOrder(id, true, r), "requests and retail orders: not routed");
    check(!routeLostOrder(11, true, r), "unknown id: not routed");
    check(!routeLostOrder(-1, true, r), "negative id: not routed");

    // Kit wanted for an order.
    check(kitForAction(ActionDestroy, true) == KitAT, "destroy a vehicle: anti-tank");
    check(kitForAction(ActionDestroy, false) == KitSpecOps, "destroy an object: spec ops (C4)");
    check(kitForAction(ActionRepair, false) == KitEngineer, "repair: engineer");
    check(kitForAction(ActionMines, false) == KitEngineer, "mines: engineer");
    check(kitForAction(ActionDefend, true) == KitAT, "defend against armour: anti-tank");
    check(kitForAction(ActionDefend, false) == KitNone, "defend: retail choice");
    check(kitForAction(ActionAttack, true) == KitNone, "attack: retail choice");
    check(kitForAction(ActionNone, true) == KitNone, "no order: retail choice");

    // One bot of the squad is oriented, never the leader, and not when the kit is already there.
    check(orientThisBot(KitAT, false, 0, true), "first wanted kit");
    check(!orientThisBot(KitAT, true, 0, true), "never the leader");
    check(!orientThisBot(KitAT, false, 1, true), "kit already in the squad");
    check(!orientThisBot(KitAT, false, 0, false), "kit not available on this side");
    check(!orientThisBot(KitNone, false, 0, true), "nothing wanted");

    // The reserved kit choice: a spawn slot today, a template or a pick-up later.
    const KitChoice slot = kitChoiceForSlot(KitEngineer);
    check(slot.slot == KitEngineer && slot.templateName.empty() && !slot.pickUp, "slot choice only");

    if (g_failures == 0)
        std::printf("commander: all tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
