// [CHOSEN, not recovered] autoController defence against projectiles: threat path, intercept, choice.
#include "../BF2/AI/AIInterface/ProjectileDefense.h"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace dice::hfe::ai::projectile_defense;

static bool near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }
static float distance(const V3& a, const V3& b) { return length(sub(a, b)); }

// Where the shot is after `t` seconds: the solver's own model, gravity and drag included.
static V3 shotAt(const V3& muzzle, const V3& shooterVel, const Shot& shot, float speed, float drag, float gravity, float t)
{
    return add(muzzle, shotOffset(shot.dir, shooterVel, speed, drag, gravity, t));
}

int main()
{
    const float g = -9.81f;
    const V3 origin = {0.0f, 0.0f, 0.0f};
    const V3 still = {0.0f, 0.0f, 0.0f};
    const V3 fall = {0.0f, g, 0.0f};

    // Path: p + v t + a t^2 / 2.
    const V3 p1 = pathAt({0.0f, 100.0f, 0.0f}, {10.0f, 0.0f, 0.0f}, fall, 2.0f);
    assert(near(p1.x, 20.0f, 1e-4f) && near(p1.y, 100.0f - 19.62f, 1e-3f) && near(p1.z, 0.0f, 1e-6f));

    // Closest approach of a falling path to a point.
    float tAt = 0.0f;
    const float straightDown = closestApproach({0.0f, 500.0f, 0.0f}, still, fall, origin, 15.0f, tAt);
    assert(straightDown < 0.5f && near(tAt, std::sqrt(2.0f * 500.0f / 9.81f), 0.05f));
    const float offset = closestApproach({100.0f, 500.0f, 0.0f}, still, fall, origin, 15.0f, tAt);
    assert(near(offset, 100.0f, 0.5f));
    // Past its closest approach the path only goes away: the start is the closest point.
    const float leaving = closestApproach({50.0f, 0.0f, 0.0f}, {100.0f, 0.0f, 0.0f}, still, origin, 5.0f, tAt);
    assert(near(leaving, 50.0f, 1e-3f) && tAt == 0.0f);

    // Flight time of the shooter's projectile: no drag is distance / speed; drag lengthens it;
    // a projectile that cannot get there answers unreachable.
    assert(near(flightTime(950.0f, 950.0f, 0.0f), 1.0f, 0.02f));
    assert(flightTime(950.0f, 950.0f, 0.0005f) > 1.05f);
    assert(flightTime(100.0f, 0.0f, 0.0f) >= kUnreachable);

    // Intercept of a still target, flat weapon: straight at it.
    Shot shot;
    const V3 muzzle = {0.0f, 10.0f, 0.0f};
    assert(solveIntercept(muzzle, still, 950.0f, 0.0f, 0.0f, {0.0f, 10.0f, 500.0f}, still, still, 5.0f, shot));
    assert(near(shot.dir.z, 1.0f, 1e-4f) && near(shot.time, 500.0f / 950.0f, 0.02f));

    // With gravity the shot is raised and still meets the target.
    assert(solveIntercept(muzzle, still, 950.0f, 0.0f, g, {0.0f, 10.0f, 500.0f}, still, still, 5.0f, shot));
    assert(shot.dir.y > 0.0f);
    assert(distance(shotAt(muzzle, still, shot, 950.0f, 0.0f, g, shot.time), shot.point) < 0.5f);
    assert(distance(shot.point, {0.0f, 10.0f, 500.0f}) < 0.5f);

    // A falling bomb, gravity and drag on the shot, the post moving: the shot meets the bomb.
    const V3 bomb = {300.0f, 400.0f, 50.0f};
    const V3 bombVel = {-60.0f, -20.0f, 0.0f};
    const V3 ship = {0.0f, 0.0f, 5.0f};
    assert(solveIntercept(muzzle, ship, 950.0f, 0.0003f, g, bomb, bombVel, fall, 5.0f, shot));
    const V3 bombThen = pathAt(bomb, bombVel, fall, shot.time);
    assert(distance(shotAt(muzzle, ship, shot, 950.0f, 0.0003f, g, shot.time), bombThen) < 1.0f);
    assert(distance(shot.point, bombThen) < 1e-3f);
    // Out of the time allowed: no solution.
    assert(!solveIntercept(muzzle, still, 950.0f, 0.0f, g, {0.0f, 10.0f, 5000.0f}, still, still, 1.0f, shot));

    // Choice of a threat.
    Settings s;                       // defaults
    assert(s.threatRadius > 0.0f && s.protectRadius > 0.0f && s.minTime > 0.0f);
    s.engageRadius = 600.0f;
    Weapon w = {950.0f, 0.0f, g, 1};  // ballistic threats only
    const V3 post = {0.0f, 0.0f, 0.0f};
    Threat t[4];
    t[0].position = {20.0f, 450.0f, 0.0f};  t[0].velocity = still; t[0].acceleration = fall;
    t[0].team = 1; t[0].guided = false; t[0].id = 10;                 // own side
    t[1] = t[0]; t[1].team = 2; t[1].id = 11;                         // enemy, falls on the post
    t[2] = t[1]; t[2].position = {400.0f, 450.0f, 0.0f}; t[2].id = 12; // enemy, falls 400 m away
    t[3] = t[1]; t[3].guided = true; t[3].acceleration = still; t[3].velocity = {0.0f, -200.0f, 0.0f}; t[3].id = 13;
    assert(chooseThreat(t, 3, 1, post, muzzle, still, s, w, 0u, shot) == 1);
    assert(chooseThreat(t, 1, 1, post, muzzle, still, s, w, 0u, shot) == -1);       // own side ignored
    Threat away[1] = {t[2]};
    assert(chooseThreat(away, 1, 1, post, muzzle, still, s, w, 0u, shot) == -1);    // misses the post
    Threat guided[1] = {t[3]};
    assert(chooseThreat(guided, 1, 1, post, muzzle, still, s, w, 0u, shot) == -1);  // weapon: ballistic only
    Weapon both = w; both.targets = 3;
    assert(chooseThreat(guided, 1, 1, post, muzzle, still, s, both, 0u, shot) == 0);
    Weapon none = w; none.targets = 0;
    assert(chooseThreat(t, 3, 1, post, muzzle, still, s, none, 0u, shot) == -1);

    // The earlier danger first; the threat engaged is kept while it stays valid.
    Threat two[2] = {t[1], t[1]};
    two[0].position = {0.0f, 480.0f, 0.0f}; two[0].id = 20;
    two[1].position = {0.0f, 300.0f, 0.0f}; two[1].id = 21;
    assert(chooseThreat(two, 2, 1, post, muzzle, still, s, w, 0u, shot) == 1);
    assert(chooseThreat(two, 2, 1, post, muzzle, still, s, w, 20u, shot) == 0);

    // A drone of theirs over the field: it comes at nobody, and a gun that takes drones shoots it down all the same; what falls on the post goes first.
    Threat drone[2] = {t[1], two[1]};
    drone[0].position = {200.0f, 150.0f, 0.0f}; drone[0].velocity = {0.0f, 0.0f, 20.0f}; drone[0].acceleration = {0.0f, 0.0f, 0.0f};
    drone[0].id = 30; drone[0].craft = true;
    Weapon flak = w; flak.targets = 5;
    assert(chooseThreat(drone, 1, 1, post, muzzle, still, s, w, 0u, shot) == -1);       // a gun for bombs alone
    assert(chooseThreat(drone, 1, 1, post, muzzle, still, s, flak, 0u, shot) == 0);
    assert(shot.point.z > 0.0f);                                                        // ahead of it
    assert(chooseThreat(drone, 2, 1, post, muzzle, still, s, flak, 0u, shot) == 1);
    assert(chooseThreat(drone, 2, 1, post, muzzle, still, s, flak, 30u, shot) == 1);    // not even when it has the drone already
    drone[0].team = 1;
    assert(chooseThreat(drone, 1, 1, post, muzzle, still, s, flak, 0u, shot) == -1);

    // Too late (less than minTime before the danger) or beyond the engagement radius: ignored.
    Threat late[1] = {t[1]};
    late[0].position = {0.0f, 2.0f, 0.0f}; late[0].velocity = {0.0f, -50.0f, 0.0f};
    assert(chooseThreat(late, 1, 1, post, muzzle, still, s, w, 0u, shot) == -1);
    Settings shortRange = s; shortRange.engageRadius = 100.0f;
    assert(chooseThreat(two, 2, 1, post, muzzle, still, shortRange, w, 0u, shot) == -1);

    // Fire only when the predicted miss at the meeting point is small.
    const V3 forward = {0.0f, 0.0f, 1.0f};
    const V3 slightly = normalized({0.01f, 0.0f, 1.0f});
    assert(near(predictedMiss(forward, forward, 500.0f), 0.0f, 1e-4f));
    assert(near(predictedMiss(forward, slightly, 500.0f), 5.0f, 0.05f));

    std::printf("Projectile defense OK: path, approach, flight, intercept, choice, miss\n");
    return 0;
}
