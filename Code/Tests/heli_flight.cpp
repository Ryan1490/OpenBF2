// [CHOSEN, not recovered] Tests of AixHeliMath.h. Build: cl /EHsc /W4 /std:c++17 heli_flight.cpp
#include "../BF2/AI/AIDLL/AI/AIUtils/AixHeliMath.h"
#include "../BF2/AI/AIDLL/AI/AIUtils/AixTransportMath.h"
#include <cmath>
#include <cstdio>

using namespace dice::hfe::ai::aixheli;
static int g_failures = 0;
static void check(bool ok, const char* what) { if (!ok) { std::printf("FAIL: %s\n", what); ++g_failures; } }
static bool near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

int main()
{
    // Braking: never faster than the cruise, slow enough to stop at 70 % of the deceleration.
    check(brakeSpeed(1000.0f, 4.0f, 40.0f) == 40.0f, "far away: cruise");
    check(near(brakeSpeed(100.0f, 4.0f, 40.0f), std::sqrt(2.0f * 4.0f * 0.7f * 100.0f), 0.01f), "100 m: braking speed");
    check(brakeSpeed(0.0f, 4.0f, 40.0f) == 0.0f, "on the point: stop");
    check(brakeSpeed(-5.0f, 4.0f, 40.0f) == 0.0f, "inside the radius: stop");

    // Tilt for an acceleration: sin(atan(a / g)), signed, bounded.
    check(tiltFor(0.0f, 1.0f, 0.45f) == 0.0f, "no acceleration: level");
    check(near(tiltFor(3.0f, 1.0f, 0.45f), 3.0f / std::sqrt(9.0f + 9.81f * 9.81f), 0.001f), "3 m/s2");
    check(tiltFor(50.0f, 1.0f, 0.45f) == 0.45f, "bounded forward");
    check(tiltFor(-50.0f, 1.0f, 0.45f) == -0.45f, "bounded backward");
    check(tiltFor(3.0f, 2.0f, 0.45f) < tiltFor(3.0f, 1.0f, 0.45f), "a stronger airframe tilts less");

    // Altitude needed now to clear the ground ahead while climbing at 70 % of the climb rate.
    {
        const float times[3] = { 0.0f, 2.0f, 4.0f };
        const float flatGround[3] = { 100.0f, 100.0f, 100.0f };
        check(near(requiredAltitude(times, flatGround, 3, 30.0f, 5.0f), 130.0f, 0.01f), "flat: ground + clearance");
        const float ridge[3] = { 100.0f, 100.0f, 200.0f };
        check(near(requiredAltitude(times, ridge, 3, 30.0f, 5.0f), 200.0f + 30.0f - 0.7f * 5.0f * 4.0f, 0.01f),
              "ridge in 4 s: climb now");
        const float valley[3] = { 100.0f, 20.0f, 20.0f };
        check(near(requiredAltitude(times, valley, 3, 30.0f, 5.0f), 130.0f, 0.01f), "valley ahead: keep clear of here");
    }

    // Slow down when far below the altitude needed.
    check(terrainSpeedFactor(130.0f, 130.0f) == 1.0f, "at height: full speed");
    check(terrainSpeedFactor(134.0f, 130.0f) == 1.0f, "4 m low: full speed");
    check(terrainSpeedFactor(170.0f, 130.0f) < 0.3f, "40 m low: crawl");
    check(terrainSpeedFactor(1000.0f, 130.0f) == 0.25f, "far below: a quarter");

    // Vertical speed wanted and throttle.
    check(wantedClimb(100.0f, 6.0f, 4.0f) == 6.0f, "far below: climb rate");
    check(wantedClimb(-100.0f, 6.0f, 4.0f) == -4.0f, "far above: descent rate");
    check(near(wantedClimb(4.0f, 6.0f, 4.0f), 1.4f, 0.001f), "4 m below: 1.4 m/s");
    check(near(throttleFor(1.0f, 0.0f, 0.2f), 0.4f, 0.001f), "1 m/s short: the trim plus 0.2");
    check(near(lead(5.0f, 2.0f, 1.5f), 8.0f, 0.001f), "lead: speed plus acceleration times the lag");
    check(near(lead(5.0f, -2.0f, 1.5f), 2.0f, 0.001f), "lead: braking");
    check(near(tiltAccel(0.0f, 1.0f), 0.0f, 0.001f), "level: no acceleration");
    check(near(tiltAccel(-0.6f, 1.0f), 9.81f * 0.75f, 0.01f), "nose down 0.6: g tan");
    check(near(clampHealth(1.7f), 1.0f, 0.001f) && near(clampHealth(-1.0f), 0.0f, 0.001f), "health share clamped");
    check(near(throttleFor(0.0f, 0.0f, 0.2f), 0.2f, 0.001f), "hovering: the trim");
    check(throttleFor(10.0f, -10.0f, 0.2f) == 1.0f, "sinking hard: full");
    check(throttleFor(-10.0f, 10.0f, 0.2f) == -1.0f, "rising hard: down");

    // Estimates move towards the samples and stay inside their bounds.
    check(near(learn(4.0f, 6.0f, 0.5f, 1.0f, 10.0f), 5.0f, 0.001f), "half way");
    check(learn(4.0f, 60.0f, 1.0f, 1.0f, 10.0f) == 10.0f, "upper bound");
    check(learn(4.0f, -6.0f, 1.0f, 1.0f, 10.0f) == 1.0f, "lower bound");

    // Standoff point on a bearing from the target.
    {
        float x, z;
        standoff(100.0f, 200.0f, 0.0f, 300.0f, x, z);
        check(near(x, 400.0f, 0.01f) && near(z, 200.0f, 0.01f), "bearing 0 = +x");
        standoff(0.0f, 0.0f, 1.5707964f, 300.0f, x, z);
        check(near(x, 0.0f, 0.01f) && near(z, 300.0f, 0.01f), "bearing pi/2 = +z");
    }

    // Landing spot: flat when the heights spread no more than the tolerance.
    {
        const float even[5] = { 10.0f, 10.4f, 10.2f, 9.9f, 10.1f };
        const float slope[5] = { 10.0f, 12.0f, 10.0f, 10.0f, 10.0f };
        check(flat(even, 5, 1.0f), "even ground");
        check(!flat(slope, 5, 1.0f), "2 m step");
    }

    // Shortest signed angle.
    check(near(angleBetween(0.0f, 0.5f), 0.5f, 0.0001f), "small turn");
    check(near(angleBetween(3.0f, -3.0f), 2.0f * 3.1415927f - 6.0f, 0.0001f), "across pi");

    // Transport dispatcher: one demand per helicopter, a player's request first.
    {
        const TransportDemand player = { 7, DemandPlayer, 30.0, 500.0f, 0.0f, 1 };
        const TransportDemand player2 = { 8, DemandPlayer, 20.0, 600.0f, 0.0f, 1 };
        const TransportDemand swimmer = { 9, DemandSwimmer, 5.0, 100.0f, 0.0f, 1 };
        const TransportDemand squad = { 10, DemandSquad, 1.0, 50.0f, 0.0f, 4 };
        const TransportDemand bigSquad = { 11, DemandSquad, 9.0, 900.0f, 0.0f, 6 };
        const TransportOffer idle = { 1, 0.0f, 0.0f, 6, true, -1 };
        std::vector<int> r;
        std::vector<TransportDemand> d;
        std::vector<TransportOffer> o(1, idle);
        d.push_back(squad); d.push_back(player);
        assignTransport(d, o, r);
        check(r[0] == 1, "a player before a nearer squad");
        d.clear(); d.push_back(player); d.push_back(player2);
        assignTransport(d, o, r);
        check(r[0] == 1, "two players: the first asked");
        d.clear(); d.push_back(squad); d.push_back(swimmer);
        assignTransport(d, o, r);
        check(r[0] == 1, "a swimmer before a squad");
        d.clear(); d.push_back(squad); d.push_back(bigSquad);
        assignTransport(d, o, r);
        check(r[0] == 1, "the bigger squad first");
        // Kept, taken over.
        TransportOffer onSquad = idle; onSquad.current = 10;
        o.assign(1, onSquad);
        d.clear(); d.push_back(squad); d.push_back(swimmer);
        assignTransport(d, o, r);
        check(r[0] == 0, "keeps its squad when a swimmer appears");
        d.push_back(player);
        assignTransport(d, o, r);
        check(r[0] == 2, "a player takes it over");
        TransportOffer onPlayer = idle; onPlayer.current = 8;
        o.assign(1, onPlayer);
        d.clear(); d.push_back(player); d.push_back(player2);
        assignTransport(d, o, r);
        check(r[0] == 1, "on a player: never taken over by another player");
        // Two helicopters: the player gets the nearer, the squad the other.
        TransportOffer far = idle; far.key = 2; far.x = 1500.0f;
        TransportOffer near = idle; near.key = 3; near.x = 450.0f;
        o.clear(); o.push_back(far); o.push_back(near);
        d.clear(); d.push_back(bigSquad); d.push_back(player);
        assignTransport(d, o, r);
        check(r[1] == 1 && r[0] == 0, "nearest to the player, the other to the squad");
        // Not free, no seat, out of reach.
        TransportOffer busy = idle; busy.free = false;
        TransportOffer full = idle; full.seats = 0;
        TransportOffer away = idle; away.x = 5000.0f;
        o.clear(); o.push_back(busy); o.push_back(full); o.push_back(away);
        d.clear(); d.push_back(player);
        assignTransport(d, o, r);
        check(r[0] == -1 && r[1] == -1 && r[2] == -1, "busy, full or out of reach: nothing");
        // An idle helicopter is preferred to taking one over.
        TransportOffer onSquadFar = onSquad; onSquadFar.x = 400.0f;
        TransportOffer idleFar = idle; idleFar.key = 4; idleFar.x = 1500.0f;
        o.clear(); o.push_back(onSquadFar); o.push_back(idleFar);
        d.clear(); d.push_back(squad); d.push_back(player);
        assignTransport(d, o, r);
        check(r[0] == 0 && r[1] == 1, "an idle one before a take-over");
    }

    if (g_failures == 0)
        std::printf("heli_flight: all tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
