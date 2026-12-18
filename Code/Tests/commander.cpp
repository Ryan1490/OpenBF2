// [CHOSEN, not recovered] Tests of AixCommandMath.h. Build: cl /EHsc /W4 /std:c++17 commander.cpp
#include "../BF2/Menu/AixMapPick.h"
#include "../BF2/AI/AIDLL/AI/AIUtils/AixCommandMath.h"
#include <cstdio>
#include <string>

using namespace dice::hfe::ai::aixcmd;
static int g_failures = 0;
static void check(bool ok, const char* what) { if (!ok) { std::printf("FAIL: %s\n", what); ++g_failures; } }
static bool near(float a, float b) { return a - b < 0.001f && b - a < 0.001f; }

int main()
{
    {
        using namespace dice::hfe::aixpick;
        check(outlineVisible(0, 1, false) && outlineVisible(1, 1, false), "outline: own team and team 0 always");
        check(!outlineVisible(2, 1, false) && outlineVisible(2, 1, true), "outline: an enemy only while marked");
        check(outlineCandidate(false, false) && !outlineCandidate(true, false) && outlineCandidate(true, true),
              "outline: a wreck only when repairable");
        float c[4][2];
        outlineCorners(100.0f, 50.0f, 1.0f, 0.0f, 0.0f, 1.0f, -2.0f, 2.0f, -4.0f, 4.0f, c);
        check(c[0][0] == 97.5f && c[0][1] == 46.0f && c[2][0] == 102.5f && c[2][1] == 54.0f,
              "outline: axis-aligned box, small width grown to 5 m");
        outlineCorners(0.0f, 0.0f, 0.0f, -1.0f, 1.0f, 0.0f, -3.0f, 3.0f, -5.0f, 5.0f, c);
        check(c[1][0] == -5.0f && c[1][1] == -3.0f, "outline: turned a quarter");
    }
    {
        check(snapCandidate(true, 1, 0, 1.0f, 12.0f) == 12.0f, "destroy: an empty vehicle");
        check(snapCandidate(true, 1, 2, 0.5f, 5.0f) == 5.0f, "destroy: an enemy asset");
        check(snapCandidate(true, 1, 1, 1.0f, 5.0f) < 0.0f, "destroy: never the own side");
        check(snapCandidate(true, 1, 2, 0.0f, 5.0f) < 0.0f, "destroy: not a wreck");
        check(snapCandidate(true, 1, 2, 1.0f, 31.0f) < 0.0f, "destroy: beyond 30 m");
        check(snapCandidate(false, 1, 0, 0.4f, 8.0f) == 8.0f, "repair: an empty damaged vehicle");
        check(snapCandidate(false, 1, 1, 0.995f, 8.0f) < 0.0f, "repair: not an intact one");
        check(snapCandidate(false, 1, 2, 0.4f, 8.0f) < 0.0f, "repair: never the enemy's");
        check(snapCandidate(false, 1, 0, 0.0f, 8.0f, true) == 8.0f, "repair: a wreck that can be repaired");
        check(snapCandidate(false, 1, 0, 0.0f, 8.0f, false) < 0.0f, "repair: not a plain wreck");
        check(snapCandidate(true, 1, 2, 0.0f, 8.0f, true) < 0.0f, "destroy: never a wreck");
        check(featureFromName("objecttargets") == FeatureObjectTargets, "feature ObjectTargets");
    }
    {
        // Squad orders: board, ride to the drop point, get out, then back to the previous order.
        PhaseClock clock = startPhase(0.0);
        SquadView v = {4, 2, true, 500.0f, 0.0f, 50.0f, true};
        check(nextPhase(PhaseBoarding, v, 10.0, clock) == PhaseBoarding, "boarding: two still on foot");
        v.aboard = 4;
        check(nextPhase(PhaseBoarding, v, 12.0, clock) == PhaseRiding, "all aboard: ride");
        clock = startPhase(12.0);
        v.distanceToDrop = 400.0f;
        check(nextPhase(PhaseRiding, v, 20.0, clock) == PhaseRiding, "riding, getting closer");
        v.distanceToDrop = 20.0f;
        v.vehicleSpeed = 8.0f;
        check(nextPhase(PhaseRiding, v, 60.0, clock) == PhaseRiding, "at the drop point but still driving");
        v.vehicleSpeed = 1.0f;
        check(nextPhase(PhaseRiding, v, 62.0, clock) == PhaseDropping, "stopped at the drop point: get out");
        clock = startPhase(62.0);
        check(nextPhase(PhaseDropping, v, 64.0, clock) == PhaseDropping, "getting out");
        v.aboard = 0;
        check(nextPhase(PhaseDropping, v, 66.0, clock) == PhaseDone, "all out: done");

        clock = startPhase(0.0);
        v.aboard = 1;
        v.alive = 4;
        check(nextPhase(PhaseBoarding, v, 61.0, clock) == PhaseRiding, "boarding times out: ride with who is aboard");
        v.aboard = 0;
        clock = startPhase(0.0);
        check(nextPhase(PhaseBoarding, v, 61.0, clock) == PhaseDone, "nobody aboard after 60 s: give up");
        v.vehicleUsable = false;
        clock = startPhase(0.0);
        check(nextPhase(PhaseBoarding, v, 1.0, clock) == PhaseDone, "vehicle lost while boarding: give up");

        clock = startPhase(0.0);
        v = SquadView{4, 4, true, 300.0f, 6.0f, 0.0f, true};
        nextPhase(PhaseRiding, v, 1.0, clock);
        v.distanceToDrop = 340.0f;
        check(nextPhase(PhaseRiding, v, 70.0, clock) == PhaseRiding, "moving on a detour, farther: keeps riding");
        v.vehicleSpeed = 0.5f;
        check(nextPhase(PhaseRiding, v, 100.0, clock) == PhaseRiding, "stopped 30 s: still waits");
        check(nextPhase(PhaseRiding, v, 131.0, clock) == PhaseDropping, "stopped 60 s: get out where it is");
        clock = startPhase(0.0);
        v.vehicleSpeed = 6.0f;
        v.distanceToDrop = 300.0f;
        nextPhase(PhaseRiding, v, 1.0, clock);
        check(nextPhase(PhaseRiding, v, 182.0, clock) == PhaseDropping, "moving 3 min without progress: get out");
        v.vehicleUsable = false;
        clock = startPhase(0.0);
        check(nextPhase(PhaseRiding, v, 1.0, clock) == PhaseDropping, "vehicle lost while riding: get out");

        v = SquadView{4, 4, true, 300.0f, 0.0f, 0.0f, false};
        clock = startPhase(0.0);
        check(nextPhase(PhaseBoarding, v, 1.0, clock) == PhaseRiding && nextPhase(PhaseRiding, v, 500.0, clock) == PhaseRiding,
              "board without a drop point: stay aboard");

        clock = startPhase(0.0);
        clock.until = 30.0;
        check(nextPhase(PhaseWaiting, v, 29.0, clock) == PhaseWaiting && nextPhase(PhaseWaiting, v, 30.0, clock) == PhaseDone,
              "wait until the time");
        v.spreadFromLeader = 35.0f;
        clock = startPhase(0.0);
        check(nextPhase(PhaseRegrouping, v, 10.0, clock) == PhaseRegrouping, "regrouping");
        v.spreadFromLeader = 15.0f;
        check(nextPhase(PhaseRegrouping, v, 11.0, clock) == PhaseDone, "regrouped within 20 m");
        v.spreadFromLeader = 35.0f;
        check(nextPhase(PhaseRegrouping, v, 46.0, clock) == PhaseDone, "regroup gives up after 45 s");
        check(squadOrderFromName("transport") == SquadOrderTransport && squadOrderFromName("Regroup") == SquadOrderRegroup
              && squadOrderFromName("x") == SquadOrderNone, "squad order names");
    }
    check(featureFromName("DefendHold") == FeatureDefendHold && featureFromName("maptargets") == FeatureMapTargets,
          "feature names, any case");
    check(featureFromName("Transport") == FeatureTransport && featureFromName("nope") == -1, "planned and unknown features");
    check(std::string(featureName(FeatureAITargets)) == "AITargets", "feature name back");
    check(switchValue("1") == 1 && switchValue("On") == 1 && switchValue("0") == 0 && switchValue("off") == 0
          && switchValue("2") == -1, "switch values");
    {
        // An engineer 10 m east of a target of bounding radius 4 m: it works 2.4 m from the centre
        // (60 % of the radius, at least 1.5 m) and walks first to 3 m beyond that.
        RepairSpot spot = repairSpot(0.0f, 0.0f, 10.0f, 0.0f, 4.0f);
        check(near(spot.endX, 2.4f) && near(spot.endZ, 0.0f), "repair end on the engineer's side");
        check(near(spot.standX, 5.4f) && near(spot.standZ, 0.0f), "repair stand 3 m beyond");
        spot = repairSpot(5.0f, 5.0f, 5.0f, 5.0f, 1.0f);
        check(near(spot.endX, 6.5f) && near(spot.endZ, 5.0f), "engineer on the target: east, at least 1.5 m");
        check(followMoves(0.0f, 0.0f, 9.0f, 0.0f) == false && followMoves(0.0f, 0.0f, 0.0f, 11.0f), "the goal follows past 10 m");
        check(near(healthFraction(1.0f, 800.0f), 1.0f) && near(healthFraction(0.25f, 800.0f), 0.25f), "AI health is a fraction");
        check(near(healthFraction(400.0f, 800.0f), 0.5f), "points are turned into a fraction");
        check(needsRepair(0.4f, 800.0f) && !needsRepair(0.6f, 800.0f) && !needsRepair(0.0f, 800.0f), "repair below half, not a wreck");
        check(isRepaired(0.995f, 800.0f) && !isRepaired(0.9f, 800.0f), "repaired at 99 %");
        check(targetScoreFactor(true) == 3.0f && targetScoreFactor(false) == 1.0f, "the ordered target scores 3x");
    }
    {
        using namespace dice::hfe::aixpick;
        std::vector<PickPoint> points;
        PickPoint a = {11, 0.10f, 0.10f, 16.0f, 16.0f};
        PickPoint b = {22, 0.12f, 0.10f, 32.0f, 32.0f};
        points.push_back(a);
        points.push_back(b);
        // 1000 px viewport: a at (100,100) px, b at (120,100) px.
        check(nearest(points, 0.101f, 0.10f, 1000.0f, 1000.0f, 4.0f) == 11, "pointer on a");
        check(nearest(points, 0.119f, 0.10f, 1000.0f, 1000.0f, 4.0f) == 22, "pointer on b");
        check(nearest(points, 0.30f, 0.30f, 1000.0f, 1000.0f, 4.0f) == 0, "pointer far from both");
        check(nearest(points, 0.1135f, 0.10f, 1000.0f, 1000.0f, 4.0f) == 22, "between: the nearest wins");
        check(nearest(points, 0.1135f, 0.10f, 1000.0f, 1000.0f, 0.0f) == 22, "b's larger icon still holds it");
        check(nearest(std::vector<PickPoint>(), 0.1f, 0.1f, 1000.0f, 1000.0f, 4.0f) == 0, "nothing on the map");
        check(!orderTakesTarget(9) && !orderTakesTarget(3) && orderTakesTarget(8) && orderTakesTarget(4), "order types with a target");
    }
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
    check(orientThisBot(KitAT, KitAssault, false, 0, true, true), "first wanted kit");
    check(!orientThisBot(KitAT, KitAssault, true, 0, true, true), "never the leader");
    check(!orientThisBot(KitAT, KitAssault, false, 1, true, true), "kit already in the squad");
    check(!orientThisBot(KitAT, KitAssault, false, 0, false, true), "kit not available on this side");
    check(!orientThisBot(KitNone, KitAssault, false, 0, true, true), "nothing wanted");
    check(!orientThisBot(KitAT, KitMedic, false, 0, true, false), "not the squad's only medic (retail guarantee)");
    check(orientThisBot(KitAT, KitMedic, false, 0, true, true), "a medic when the squad has another");

    // The reserved kit choice: a spawn slot today, a template or a pick-up later.
    const KitChoice slot = kitChoiceForSlot(KitEngineer);
    check(slot.slot == KitEngineer && slot.templateName.empty() && !slot.pickUp, "slot choice only");

    if (g_failures == 0)
        std::printf("commander: all tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
