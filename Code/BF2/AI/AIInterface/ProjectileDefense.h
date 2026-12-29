// [CHOSEN, not recovered] AIX build: an autoController's defence against enemy projectiles (bombs,
// missiles) that the destructible-projectile rules let it shoot down. Nothing here is BF2 or
// BF2142 code: BF2142's autoControllers never aim at projectiles. Pure arithmetic, shared by the
// AI image (threat choice, aim) and the tests (Code/Tests/projectile_defense.cpp).
//
// The shooter's projectile follows the bots' own Aimer model (AIBotActionPlan/Aimer.cpp,
// getPredictedImpactPosition): trapezoidal steps, drag linear in the velocity up to an initial
// speed of 200 and quadratic above, gravity on the vertical axis, the shooter's velocity inherited.
// A threat follows p + v t + a t^2 / 2: its gravity for a bomb, nothing for a guided missile.

#ifndef AI_AIINTERFACE_PROJECTILEDEFENSE_H
#define AI_AIINTERFACE_PROJECTILEDEFENSE_H

#include <cmath>

namespace dice {
namespace hfe {
namespace ai {
namespace projectile_defense {

struct V3 { float x, y, z; };

inline V3 add(const V3& a, const V3& b) { V3 r = {a.x + b.x, a.y + b.y, a.z + b.z}; return r; }
inline V3 sub(const V3& a, const V3& b) { V3 r = {a.x - b.x, a.y - b.y, a.z - b.z}; return r; }
inline V3 scale(const V3& a, float s) { V3 r = {a.x * s, a.y * s, a.z * s}; return r; }
inline float dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length(const V3& a) { return std::sqrt(dot(a, a)); }
inline V3 normalized(const V3& a)
{
    const float l = length(a);
    if (l <= 0.0f)
    {
        V3 zero = {0.0f, 0.0f, 0.0f};
        return zero;
    }
    return scale(a, 1.0f / l);
}

// Integration step of the shot (s), and the answer for a target the shot cannot reach.
const float kStep = 1.0f / 60.0f;
const float kUnreachable = 1000.0f;

inline V3 pathAt(const V3& p, const V3& v, const V3& a, float t)
{
    return add(add(p, scale(v, t)), scale(a, 0.5f * t * t));
}

// Smallest distance between the path and `centre` over [0, tmax]; tAt receives when. Sampled, then
// refined around the best sample.
inline float closestApproach(const V3& p, const V3& v, const V3& a, const V3& centre, float tmax, float& tAt)
{
    const int samples = 200;
    if (tmax <= 0.0f)
    {
        tAt = 0.0f;
        return length(sub(p, centre));
    }
    const float h = tmax / samples;
    int best = 0;
    float bestDistance = length(sub(p, centre));
    for (int i = 1; i <= samples; ++i)
    {
        const float d = length(sub(pathAt(p, v, a, i * h), centre));
        if (d < bestDistance)
        {
            bestDistance = d;
            best = i;
        }
    }
    float lo = best > 0 ? (best - 1) * h : 0.0f;
    float hi = best < samples ? (best + 1) * h : tmax;
    for (int k = 0; k < 40; ++k)
    {
        const float m1 = lo + (hi - lo) / 3.0f;
        const float m2 = hi - (hi - lo) / 3.0f;
        if (length(sub(pathAt(p, v, a, m1), centre)) <= length(sub(pathAt(p, v, a, m2), centre)))
            hi = m2;
        else
            lo = m1;
    }
    float t = 0.5f * (lo + hi);
    float d = length(sub(pathAt(p, v, a, t), centre));
    if (bestDistance <= d)
    {
        t = best * h;
        d = bestDistance;
    }
    tAt = t;
    return d;
}

// Time for the shot to cover `distance` in a straight line (Aimer::getImpactTime's model).
inline float flightTime(float distance, float speed, float drag)
{
    if (speed <= 0.0f)
        return kUnreachable;
    const bool quadratic = speed > 200.0f;
    float time = 0.0f;
    float v = speed;
    while (distance > 0.0f)
    {
        float next = v - (quadratic ? v * v : v) * drag * kStep;
        if (next < 0.0f)
            next = 0.0f;
        const float step = (v + next) * 0.5f * kStep;
        if (step <= 0.0f || 1000.0f * step < distance)
            return kUnreachable;
        time += distance < step ? distance / step * kStep : kStep;
        distance -= step;
        v = next;
    }
    return time;
}

// Where the shot fired along `dir` is, relative to the muzzle, after `t` seconds.
inline V3 shotOffset(const V3& dir, const V3& shooterVel, float speed, float drag, float gravity, float t)
{
    V3 vel = add(scale(dir, speed), shooterVel);
    const bool quadratic = length(vel) > 200.0f;
    V3 out = {0.0f, 0.0f, 0.0f};
    while (t > 0.0f)
    {
        const float h = t < kStep ? t : kStep;
        V3 loss = {0.0f, 0.0f, 0.0f};
        if (drag != 0.0f)
            loss = scale(vel, (quadratic ? length(vel) : 1.0f) * drag * h);
        V3 next = sub(vel, loss);
        next.y += gravity * h;
        out = add(out, scale(add(vel, next), 0.5f * h));
        vel = next;
        t -= h;
    }
    return out;
}

// When the shot along `dir` gets as far as `rel` (its projection on rel's direction), or
// kUnreachable past maxTime or once it stops closing in.
inline float timeToReach(const V3& dir, const V3& shooterVel, float speed, float drag, float gravity,
                         const V3& rel, float maxTime)
{
    const float distance = length(rel);
    if (distance <= 0.0f)
        return 0.0f;
    const V3 axis = scale(rel, 1.0f / distance);
    V3 vel = add(scale(dir, speed), shooterVel);
    const bool quadratic = length(vel) > 200.0f;
    V3 pos = {0.0f, 0.0f, 0.0f};
    float t = 0.0f;
    float along = 0.0f;
    while (t < maxTime)
    {
        V3 loss = {0.0f, 0.0f, 0.0f};
        if (drag != 0.0f)
            loss = scale(vel, (quadratic ? length(vel) : 1.0f) * drag * kStep);
        V3 next = sub(vel, loss);
        next.y += gravity * kStep;
        pos = add(pos, scale(add(vel, next), 0.5f * kStep));
        vel = next;
        const float nextAlong = dot(pos, axis);
        if (nextAlong >= distance)
            return t + (distance - along) / (nextAlong - along) * kStep;
        if (nextAlong <= along)
            return kUnreachable;
        along = nextAlong;
        t += kStep;
    }
    return kUnreachable;
}

struct Shot
{
    V3 dir;      // unit firing direction
    float time;  // flight time to the meeting point
    V3 point;    // meeting point (the threat's position then)
};

// Firing direction that meets the threat (p, v, a) within maxTime. The aim point is moved by the
// predicted miss until the shot and the threat meet.
inline bool solveIntercept(const V3& muzzle, const V3& shooterVel, float speed, float drag, float gravity,
                           const V3& p, const V3& v, const V3& a, float maxTime, Shot& out)
{
    if (speed <= 0.0f)
        return false;
    V3 aim = p;
    V3 dir = normalized(sub(aim, muzzle));
    for (int k = 0; k < 24; ++k)
    {
        float t = 0.0f;
        V3 target = p;
        // The meeting time depends on where the threat will be: settle it first.
        for (int j = 0; j < 8; ++j)
        {
            const float previous = t;
            t = timeToReach(dir, shooterVel, speed, drag, gravity, sub(target, muzzle), maxTime);
            if (t >= kUnreachable)
                return false;
            target = pathAt(p, v, a, t);
            if (j > 0 && std::fabs(t - previous) < 1e-5f)
                break;
        }
        const V3 miss = sub(target, add(muzzle, shotOffset(dir, shooterVel, speed, drag, gravity, t)));
        if (length(miss) < 0.01f)
        {
            out.dir = dir;
            out.time = t;
            out.point = target;
            return true;
        }
        aim = add(aim, miss);
        dir = normalized(sub(aim, muzzle));
    }
    return false;
}

// Distance by which a shot along `aimDir` passes `range` metres away when `wantDir` was needed.
inline float predictedMiss(const V3& aimDir, const V3& wantDir, float range)
{
    const V3 c = {aimDir.y * wantDir.z - aimDir.z * wantDir.y,
                  aimDir.z * wantDir.x - aimDir.x * wantDir.z,
                  aimDir.x * wantDir.y - aimDir.y * wantDir.x};
    return std::atan2(length(c), dot(aimDir, wantDir)) * range;
}

struct Threat
{
    V3 position;
    V3 velocity;
    V3 acceleration;   // gravity times the projectile's gravity modifier
    int team;
    bool guided;       // seek or follow component: a missile
    bool craft = false;     // a drone: it falls on nobody, and is worth a round when nothing else comes
    unsigned int id;
};

// autoControllerTemplate settings (AutoControllerTemplate.h); defaults used when the mod sets none.
struct Settings
{
    float threatRadius = 800.0f;   // projectileThreatRadius: threats looked at around the post
    float engageRadius = 0.0f;     // projectileEngageRadius: meeting point at most this far; 0 = weapon range
    float minTime = 0.3f;          // projectileMinTime: danger at least this far ahead
    float protectRadius = 60.0f;   // protectAlliesRadius: the path must pass this close to the post
};

// The weapon that would fire: its ballistics and weaponTemplate.projectileTargets.
struct Weapon
{
    float speed;
    float drag;
    float gravity;     // negative: gravity times the weapon's gravity modifier
    int targets;       // 1 = ballistic projectiles (bombs, shells), 2 = guided missiles, 4 = drones
    float range = 0.0f;
};

const unsigned int kTargetBallistic = 1u;
const unsigned int kTargetGuided = 2u;
const unsigned int kTargetCraft = 4u;
const float kDefaultEngageRadius = 500.0f;
const float kHorizon = 20.0f;   // seconds of a threat's path looked at

// Index of the threat to engage, or -1. A threat counts when it is an enemy's, of a kind the weapon
// takes, within threatRadius, its path passes within protectRadius of the post at least minTime
// ahead, and the shot meets it before that, within the engagement radius. The earliest danger is
// chosen; the threat `keepId` is kept while it still counts (hysteresis).
inline int chooseThreat(const Threat* threats, int count, int ownTeam, const V3& post, const V3& muzzle,
                        const V3& shooterVel, const Settings& s, const Weapon& w, unsigned int keepId, Shot& out)
{
    const float engage = s.engageRadius > 0.0f ? s.engageRadius
                       : (w.range > 0.0f ? w.range : kDefaultEngageRadius);
    int best = -1;
    float bestDanger = 0.0f;
    Shot bestShot = {{0.0f, 0.0f, 0.0f}, 0.0f, {0.0f, 0.0f, 0.0f}};
    for (int i = 0; i < count; ++i)
    {
        const Threat& t = threats[i];
        if (t.team <= 0 || t.team == ownTeam)
            continue;
        const unsigned int kind = t.craft ? kTargetCraft : t.guided ? kTargetGuided : kTargetBallistic;
        if (!(static_cast<unsigned int>(w.targets) & kind))
            continue;
        if (length(sub(t.position, post)) > s.threatRadius)
            continue;
        const V3 zero = {0.0f, 0.0f, 0.0f};
        const V3& a = t.guided || t.craft ? zero : t.acceleration;
        float danger = 0.0f;
        if (t.craft)
            danger = kHorizon + 0.01f * length(sub(t.position, post));     // after whatever comes at the post
        else if (closestApproach(t.position, t.velocity, a, post, kHorizon, danger) > s.protectRadius)
            continue;
        if (danger < s.minTime)
            continue;
        // The shot never flies longer than it takes to cover the engagement radius: this also bounds
        // the integration steps of a threat far out of range.
        const float reach = flightTime(engage * 1.1f, w.speed, w.drag);
        Shot shot;
        if (!solveIntercept(muzzle, shooterVel, w.speed, w.drag, w.gravity, t.position, t.velocity, a,
                            danger < reach ? danger : reach, shot))
            continue;
        if (length(sub(shot.point, muzzle)) > engage)
            continue;
        if (keepId != 0u && t.id == keepId && !t.craft)
        {
            out = shot;
            return i;
        }
        if (best < 0 || danger < bestDanger)
        {
            best = i;
            bestDanger = danger;
            bestShot = shot;
        }
    }
    if (best >= 0)
        out = bestShot;
    return best;
}

} // namespace projectile_defense
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIINTERFACE_PROJECTILEDEFENSE_H
