// [CHOSEN, not recovered] docs/bot-soldiers.md, "The pose": a soldier's bones when he uses a wall, as far as it needs nothing from the
// engine. In: his bones as his weapon's own animations have them, and those of a clip of ours, a man with his back to a wall. Out: the
// one turned into the other, with his feet on the ground, both hands on whatever he holds, and his eyes where he looks.
// All in metres, seen from the soldier: x to his right, y up, z ahead. Tested by Code/Tests/cover_rig_rules.cpp.
#ifndef GAME_OBJECTS_GAME_COVERRIG_H
#define GAME_OBJECTS_GAME_COVERRIG_H

#include <cmath>

namespace dice {
namespace hfe {
namespace coverpose {
namespace rig {

struct V3 { float x, y, z; };
inline V3 operator+(const V3& a, const V3& b) { const V3 r = {a.x + b.x, a.y + b.y, a.z + b.z}; return r; }
inline V3 operator-(const V3& a, const V3& b) { const V3 r = {a.x - b.x, a.y - b.y, a.z - b.z}; return r; }
inline V3 operator*(const V3& a, float by) { const V3 r = {a.x * by, a.y * by, a.z * by}; return r; }
inline float dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(const V3& a, const V3& b) { const V3 r = {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; return r; }
inline float length(const V3& a) { return std::sqrt(dot(a, a)); }
inline V3 unit(const V3& a, const V3& otherwise) { const float l = length(a); return l > 1e-5f ? a * (1.0f / l) : otherwise; }
inline V3 mix(const V3& a, const V3& b, float by) { return a + (b - a) * by; }
const V3 kRight = {1.0f, 0.0f, 0.0f}, kUp = {0.0f, 1.0f, 0.0f}, kAhead = {0.0f, 0.0f, 1.0f};

// Where the three axes of a bone point: the first three rows of a matrix of the game.
struct M3 { V3 x, y, z; };
const M3 kStraight = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
inline V3 out(const M3& m, const V3& v) { return m.x * v.x + m.y * v.y + m.z * v.z; }             // from the bone's own axes
inline V3 in(const M3& m, const V3& v) { const V3 r = {dot(m.x, v), dot(m.y, v), dot(m.z, v)}; return r; }      // into them
inline M3 over(const M3& outer, const M3& inner) { const M3 r = {out(outer, inner.x), out(outer, inner.y), out(outer, inner.z)}; return r; }
inline M3 within(const M3& outer, const M3& whole) { const M3 r = {in(outer, whole.x), in(outer, whole.y), in(outer, whole.z)}; return r; }
inline M3 back(const M3& m) { return within(m, kStraight); }

struct Q4 { float x, y, z, w; };
inline M3 matrixOf(const Q4& q)
{
    const float n = 2.0f / (q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    const M3 m = {{1.0f - n * (q.y * q.y + q.z * q.z), n * (q.x * q.y + q.z * q.w), n * (q.x * q.z - q.y * q.w)},
                  {n * (q.x * q.y - q.z * q.w), 1.0f - n * (q.x * q.x + q.z * q.z), n * (q.y * q.z + q.x * q.w)},
                  {n * (q.x * q.z + q.y * q.w), n * (q.y * q.z - q.x * q.w), 1.0f - n * (q.x * q.x + q.y * q.y)}};
    return m;
}
inline Q4 quatOf(const M3& m)
{
    const float trace = m.x.x + m.y.y + m.z.z;
    Q4 q;
    if (trace > 0.0f)
    {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        const Q4 one = {(m.y.z - m.z.y) / s, (m.z.x - m.x.z) / s, (m.x.y - m.y.x) / s, 0.25f * s};
        q = one;
    }
    else if (m.x.x > m.y.y && m.x.x > m.z.z)
    {
        const float s = std::sqrt(1.0f + m.x.x - m.y.y - m.z.z) * 2.0f;
        const Q4 one = {0.25f * s, (m.x.y + m.y.x) / s, (m.z.x + m.x.z) / s, (m.y.z - m.z.y) / s};
        q = one;
    }
    else if (m.y.y > m.z.z)
    {
        const float s = std::sqrt(1.0f + m.y.y - m.x.x - m.z.z) * 2.0f;
        const Q4 one = {(m.x.y + m.y.x) / s, 0.25f * s, (m.y.z + m.z.y) / s, (m.z.x - m.x.z) / s};
        q = one;
    }
    else
    {
        const float s = std::sqrt(1.0f + m.z.z - m.x.x - m.y.y) * 2.0f;
        const Q4 one = {(m.z.x + m.x.z) / s, (m.y.z + m.z.y) / s, 0.25f * s, (m.x.y - m.y.x) / s};
        q = one;
    }
    return q;
}
inline M3 about(const V3& axis, float radians)
{
    const V3 a = unit(axis, kUp);
    const float s = std::sin(radians * 0.5f);
    const Q4 q = {a.x * s, a.y * s, a.z * s, std::cos(radians * 0.5f)};
    return matrixOf(q);
}
// The shortest turn from one to the other, or a part of it.
inline M3 mix(const M3& a, const M3& b, float by)
{
    if (by <= 0.0f)
        return a;
    if (by >= 1.0f)
        return b;
    const Q4 p = quatOf(a);
    Q4 q = quatOf(b);
    float c = p.x * q.x + p.y * q.y + p.z * q.z + p.w * q.w;
    if (c < 0.0f)
    {
        const Q4 other = {-q.x, -q.y, -q.z, -q.w};
        q = other;
        c = -c;
    }
    float from = 1.0f - by, to = by;
    if (c < 0.9995f)
    {
        const float angle = std::acos(c), s = std::sin(angle);
        from = std::sin(angle * from) / s;
        to = std::sin(angle * to) / s;
    }
    const Q4 r = {p.x * from + q.x * to, p.y * from + q.y * to, p.z * from + q.z * to, p.w * from + q.w * to};
    return matrixOf(r);
}
inline M3 between(const V3& from, const V3& to)             // both of length one
{
    const V3 c = cross(from, to);
    const float d = dot(from, to);
    if (d < -0.9999f)
        return about(std::fabs(from.x) < 0.9f ? cross(from, kRight) : cross(from, kUp), 3.14159265f);
    const Q4 q = {c.x, c.y, c.z, 1.0f + d};
    return matrixOf(q);
}
inline float smooth(float at) { at = at < 0.0f ? 0.0f : at > 1.0f ? 1.0f : at; return at * at * (3.0f - 2.0f * at); }
inline float held(float value, float least, float most) { return value < least ? least : value > most ? most : value; }

// ---- the skeleton of a soldier seen by others, 3p_setup.ske: the same in the game and its mods

enum
{
    Hips = 0, LeftThigh = 1, LeftFoot = 4, RightThigh = 6, RightFoot = 9, Chest = 13, LeftCollar = 14, LeftArm = 15, LeftHand = 20,
    RightCollar = 30, RightArm = 31, RightHand = 34, Neck = 46, Head = 47, kBones = 48, kGunBone = 64
};
inline int parentOf(int bone)
{
    static const signed char of[kBones] = {-1, 0, 1, 2, 3, 4, 0, 6, 7, 8, 9, 0, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 20, 24, 25, 20,
                                           27, 28, 13, 30, 31, 32, 33, 34, 35, 36, 37, 35, 39, 40, 35, 42, 43, 13, 45, 46};
    return of[bone];
}
// What hangs from a bone comes right after it: the last of it.
inline int lastUnder(int bone)
{
    static const signed char of[kBones] = {47, 5, 5, 5, 5, 5, 10, 10, 10, 10, 10, 47, 47, 47, 29, 29, 29, 29, 29, 29, 29, 23, 23, 23, 26, 26, 26, 29,
                                           29, 29, 44, 44, 44, 44, 44, 44, 38, 38, 38, 41, 41, 41, 44, 44, 44, 47, 47, 47};
    return of[bone];
}
// The axes of his chest when he stands upright; his hips and his head have those of the soldier.
const M3 kChestUpright = {{1.0f, 0.0f, 0.0f}, {0.0f, 0.98863f, 0.15035f}, {0.0f, -0.15035f, 0.98863f}};

struct Body
{
    M3 r[kBones];
    V3 p[kBones];
    M3 gunR;                                // what he holds: its barrel along z, its sights towards y
    V3 gunP;
};

inline void turn(Body& body, int bone, const M3& by)        // a bone and all that hangs from it, about its joint
{
    const V3 joint = body.p[bone];
    for (int i = bone, last = lastUnder(bone); i <= last; ++i)
    {
        body.r[i] = over(by, body.r[i]);
        body.p[i] = joint + out(by, body.p[i] - joint);
    }
}
inline void face(Body& body, int bone, const M3& as) { turn(body, bone, over(as, back(body.r[bone]))); }

// Two limbs in three bones, as his knees and elbows are: they share the bend. `end` comes to `target`, the joint points to `pole`.
// `axis`: that of the bend, in the bones' own axes.
inline void reach(Body& body, int first, int end, const V3& target, const V3& pole, const V3& axis)
{
    const int joint[4] = {first, first + 1, first + 2, end};
    const V3 from = body.p[first];
    const float one = length(body.p[joint[1]] - from), two = length(body.p[joint[2]] - body.p[joint[1]]),
                three = length(body.p[end] - body.p[joint[2]]);
    if (!(one > 1e-5f && three > 1e-5f)) return;
    const V3 way = target - from;
    const V3 u = unit(way, kUp * -1.0f);
    const float away = held(length(way), 0.02f, (one + two + three) * 0.9995f);
    // Half of the bend, from how far the end is: a quadratic in its cosine.
    const float qa = 4.0f * one * three, qb = 2.0f * two * (one + three), qc = one * one + two * two + three * three - 2.0f * one * three - away * away;
    const float root = qb * qb - 4.0f * qa * qc;
    const float half = std::acos(held((std::sqrt(root > 0.0f ? root : 0.0f) - qb) / (2.0f * qa), 0.12f, 1.0f));
    const float ex = one + two * std::cos(half) + three * std::cos(2.0f * half), ey = two * std::sin(half) + three * std::sin(2.0f * half);
    V3 side = pole - u * dot(pole, u);
    side = unit(side, unit(cross(u, kRight), kAhead));
    const float tilt = -std::atan2(ey, ex), c = std::cos(tilt), s = std::sin(tilt);
    const float px[4] = {0.0f, one, one + two * std::cos(half), ex}, py[4] = {0.0f, 0.0f, two * std::sin(half), ey};
    const V3 hinge = cross(side, u);
    V3 at[4];
    for (int i = 0; i < 4; ++i)
        at[i] = from + u * (px[i] * c - py[i] * s) - side * (px[i] * s + py[i] * c);
    for (int i = 0; i < 3; ++i)
    {
        const V3 now = unit(body.p[joint[i + 1]] - body.p[joint[i]], u), wanted = unit(at[i + 1] - at[i], u);
        turn(body, joint[i], between(now, wanted));
        // and no twist: the bend stays one about the hinge of the bone
        const V3 along = unit(body.p[joint[i + 1]] - body.p[joint[i]], u);
        V3 has = out(body.r[joint[i]], axis), wants = hinge;
        has = has - along * dot(has, along);
        wants = wants - along * dot(wants, along);
        if (length(has) > 0.05f && length(wants) > 0.05f)
            turn(body, joint[i], about(along, std::atan2(dot(cross(has, wants), along), dot(has, wants))));
    }
}
const V3 kKneeAxis = {-1.0f, 0.0f, 0.0f}, kElbowAxis = {0.1005f, 0.0f, 0.99494f};

// Where the joint of a limb sticks out to.
inline V3 bulge(const Body& body, int first, int end) { return body.p[first + 1] - (body.p[first] + body.p[end]) * 0.5f; }

// ---- his hands and what is in them

struct Grip { M3 rightR, leftR; V3 rightP, leftP; };        // his hands, seen from what he holds
inline Grip gripOf(const Body& body)
{
    const Grip grip = {within(body.gunR, body.r[RightHand]), within(body.gunR, body.r[LeftHand]),
                       in(body.gunR, body.p[RightHand] - body.gunP), in(body.gunR, body.p[LeftHand] - body.gunP)};
    return grip;
}

inline void twist(Body& body, int bone, int hand, const M3& wanted, float part)     // the forearm takes a part of the turn of his hand
{
    const V3 along = unit(body.p[hand] - body.p[bone], kAhead);
    Q4 q = quatOf(over(wanted, back(body.r[hand])));
    if (q.w < 0.0f)
    {
        const Q4 other = {-q.x, -q.y, -q.z, -q.w};
        q = other;
    }
    const V3 axis = {q.x, q.y, q.z};
    turn(body, bone, about(along, 2.0f * std::atan2(dot(axis, along), q.w) * part));
}

// Both hands go with it. `poles`: where his elbows point, left and right; `free` 0..1: how far the shoulders may follow.
inline void hold(Body& body, const M3& gunR, const V3& gunP, const Grip& grip, const V3 poles[2], float free)
{
    body.gunR = gunR;
    body.gunP = gunP;
    for (int k = 0; k < 2; ++k)
    {
        const bool left = k == 0;
        const int collar = left ? LeftCollar : RightCollar, arm = left ? LeftArm : RightArm, hand = left ? LeftHand : RightHand;
        const M3 as = over(gunR, left ? grip.leftR : grip.rightR);
        const V3 to = gunP + out(gunR, left ? grip.leftP : grip.rightP);
        if (free > 0.0f)
        {
            const V3 now = unit(body.p[arm] - body.p[collar], kUp), wants = unit(to - body.p[collar], now);
            const float apart = std::acos(held(dot(now, wants), -1.0f, 1.0f));
            if (apart > 0.01f)
                turn(body, collar, about(cross(now, wants), (apart < 0.245f ? apart : 0.245f) * 0.8f * free));
        }
        reach(body, arm, left ? 19 : RightHand, to, poles[k], kElbowAxis);
        if (left)
        {
            twist(body, 17, hand, as, 0.35f);
            twist(body, 18, hand, as, 0.5f);
        }
        else
            twist(body, 33, hand, as, 0.5f);
        face(body, hand, as);
    }
}

// ---- from one pose into another

// How far each foot has come when he is `by` of the way: one after the other, the one with the longer way first. Returns the lift.
inline float footstep(float by, bool first, float metres, float& gone)
{
    gone = smooth(first ? by / 0.62f : (by - 0.38f) / 0.62f);
    return 0.10f * std::sin(gone * 3.14159265f) * held(metres / 0.25f, 0.0f, 1.0f);
}

// [CHOSEN, not recovered] #22. Once a step starts, a breathing or
// locomotion sample cannot exchange the planted and moving feet.
struct Lead
{
    bool locked = false, first = false;
    bool left(float by, float leftWay, float rightWay)
    {
        if (!locked) first = leftWay >= rightWay;
        locked = by > .002f && by < .998f;
        return first;
    }
};

// `arms` 0..1: how far his hands go along; at 0 they stay as `from` has them on his chest.
inline void blend(const Body& from, const Body& to, float by, float arms, Body& body, Lead* step = nullptr, float load = 0.0f)
{
    const Grip grip = gripOf(from);
    const float ways[2] = {length(to.p[LeftFoot] - from.p[LeftFoot]), length(to.p[RightFoot] - from.p[RightFoot])};
    const bool left = step ? step->left(by, ways[0], ways[1]) : ways[0] >= ways[1];
    body.r[Hips] = mix(from.r[Hips], to.r[Hips], by);
    body.p[Hips] = mix(from.p[Hips], to.p[Hips], by);
    if (load > 0.0f)
    {
        // Sink into the step and move onto the supporting leg, then
        // transfer to the other foot. Do not shift the foot targets.
        const V3 across = mix(from.p[RightFoot] - from.p[LeftFoot], to.p[RightFoot] - to.p[LeftFoot], by);
        const V3 lateral = {across.x, 0.0f, across.z};
        const float side = (left ? 1.f : -1.f) * std::sin(by * 6.2831853f);
        body.p[Hips] = body.p[Hips] + (unit(lateral,kRight) * (.035f * side) - kUp * .035f) * load;
    }
    for (int i = 1; i < kBones; ++i)
    {
        const int parent = parentOf(i);
        const M3 own = within(from.r[parent], from.r[i]);
        const V3 at = in(from.r[parent], from.p[i] - from.p[parent]);
        const bool ofArm = i >= LeftCollar && i < 45;
        body.r[i] = over(body.r[parent], ofArm ? own : mix(own, within(to.r[parent], to.r[i]), by));
        body.p[i] = body.p[parent] + out(body.r[parent], at);
    }
    for (int k = 0; k < 2; ++k)
    {
        const int thigh = k == 0 ? LeftThigh : RightThigh, foot = k == 0 ? LeftFoot : RightFoot;
        float gone = 0.0f;
        const float lift = footstep(by, (k == 0) == left, ways[k], gone) * (step ? .68f : 1.f);
        const V3 at = mix(from.p[foot], to.p[foot], gone) + kUp * lift;
        reach(body, thigh, foot, at, bulge(body, thigh, foot), kKneeAxis);
        const M3 toes = within(body.r[foot], body.r[foot + 1]);
        face(body, foot, mix(from.r[foot], to.r[foot], gone));
        body.r[foot + 1] = over(body.r[foot], toes);
    }
    const M3 gunFrom = within(from.r[Chest], from.gunR), gunTo = within(to.r[Chest], to.gunR);
    const V3 atFrom = in(from.r[Chest], from.gunP - from.p[Chest]), atTo = in(to.r[Chest], to.gunP - to.p[Chest]);
    const M3 gunR = over(body.r[Chest], mix(gunFrom, gunTo, arms));
    const V3 gunP = body.p[Chest] + out(body.r[Chest], mix(atFrom, atTo, arms));
    if (!(arms > 0.0f))
    {
        body.gunR = gunR;
        body.gunP = gunP;
        return;
    }
    V3 poles[2];
    for (int k = 0; k < 2; ++k)
    {
        const int arm = k == 0 ? LeftArm : RightArm, hand = k == 0 ? 19 : RightHand;
        poles[k] = out(body.r[Chest], mix(in(from.r[Chest], bulge(from, arm, hand)), in(to.r[Chest], bulge(to, arm, hand)), arms));
    }
    hold(body, gunR, gunP, grip, poles, arms);
}

// The whole of him somewhere else: turned about the vertical, then moved.
inline void place(Body& body, float radians, const V3& by)
{
    const M3 round = about(kUp, radians);
    for (int i = 0; i < kBones; ++i)
    {
        body.r[i] = over(round, body.r[i]);
        body.p[i] = out(round, body.p[i]) + by;
    }
    body.gunR = over(round, body.gunR);
    body.gunP = out(round, body.gunP) + by;
}

// His feet on the ground as it lies there: metres higher under each of them than where the clip has it. One that lies lower takes his
// hips down with it.
inline void standOn(Body& body, float left, float right, float tolerance = 0.01f)
{
    if (std::fabs(left) < tolerance && std::fabs(right) < tolerance)
        return;
    const float least = left < right ? left : right, low = least < 0.0f ? least : 0.0f;
    const V3 at[2] = {body.p[LeftFoot] + kUp * left, body.p[RightFoot] + kUp * right};
    const M3 as[2] = {body.r[LeftFoot], body.r[RightFoot]};
    const V3 knees[2] = {bulge(body, LeftThigh, LeftFoot), bulge(body, RightThigh, RightFoot)};
    for (int i = 0; i < kBones; ++i)
        body.p[i] = body.p[i] + kUp * low;
    body.gunP = body.gunP + kUp * low;
    for (int k = 0; k < 2; ++k)
    {
        const int thigh = k == 0 ? LeftThigh : RightThigh, foot = k == 0 ? LeftFoot : RightFoot;
        reach(body, thigh, foot, at[k], knees[k], kKneeAxis);
        face(body, foot, as[k]);
    }
}

const float kGunAcross = 0.08f;             // metres

// Past the edge of a wall while his feet stay behind it, `by` -1 to his left .. 1 to his right: his hips go that way, his back bends, one
// foot steps out a little, his head stays upright. What he holds goes with his chest and points where it did; to his left it comes
// before his face as well: at his right shoulder it would stay behind that edge.
inline void lean(Body& body, float by, float travel = 0.0f)
{
    if (std::fabs(by) < 0.001f)
        return;
    const float all = 0.436f * by;          // 25 degrees
    const M3 gun = within(body.r[Chest], body.gunR);
    const V3 gunAt = in(body.r[Chest], body.gunP - body.p[Chest]);
    V3 at[2] = {body.p[LeftFoot], body.p[RightFoot]};
    const M3 as[2] = {body.r[LeftFoot], body.r[RightFoot]};
    const V3 knees[2] = {bulge(body, LeftThigh, LeftFoot), bulge(body, RightThigh, RightFoot)};
    const int outer = by > 0.0f ? 1 : 0;
    at[outer].x += 0.10f * by;
    // The outside boot clears the ground on the way out and back.
    // A held partial lean must plant it just like a full lean.
    at[outer].y += .038f * held(travel,0.f,1.f) * smooth(std::fabs(by) * 5.f);
    const V3 shift = {0.13f * by, -0.035f * std::fabs(by), 0.0f};
    for (int i = 0; i < kBones; ++i)
        body.p[i] = body.p[i] + shift;
    turn(body, Hips, about(kAhead, -all * 0.22f));
    for (int bone = 11; bone <= Chest; ++bone)
        turn(body, bone, about(kAhead, -all * 0.26f));
    turn(body, Neck, about(kAhead, all * 0.2f));
    turn(body, Head, about(kAhead, all * 0.25f));
    for (int k = 0; k < 2; ++k)
    {
        const int thigh = k == 0 ? LeftThigh : RightThigh, foot = k == 0 ? LeftFoot : RightFoot;
        reach(body, thigh, foot, at[k], knees[k], kKneeAxis);
        face(body, foot, as[k]);
    }
    body.gunR = over(body.r[Chest], gun);
    body.gunP = body.p[Chest] + out(body.r[Chest], gunAt);
    if (by < 0.0f)
    {
        const V3 poles[2] = {bulge(body, LeftArm, 19), bulge(body, RightArm, RightHand)};
        hold(body, body.gunR, body.gunP + kRight * (kGunAcross * by), gripOf(body), poles, 0.0f);
    }
}

// His head towards `ahead`, as far as a neck goes: 80 degrees to a side of his chest, 35 up, 40 down.
// Keep looking over the same shoulder while the target crosses the
// rear seam. Bound neck speed independently of the bot's aim.
struct Gaze
{
    bool ready = false;
    float dt = 0, yaw = 0, pitch = 0;
    void follow(float angle, float elevation)
    {
        if (ready && std::fabs(angle) > 2.85f && angle * yaw < 0)
            angle = -angle;
        const float side = held(angle, -1.40f, 1.40f);
        const float up = held(elevation, -0.70f, 0.61f);
        const float part = 1.f - std::exp(-13.f * dt);
        yaw = ready ? yaw + held((side - yaw) * part, -6.f * dt, 6.f * dt) : side;
        pitch = ready ? pitch + held((up - pitch) * part, -4.f * dt, 4.f * dt) : up;
        ready = true;
        dt = 0;
    }
};

inline void look(Body& body, const V3& ahead, float by, Gaze* gaze = nullptr)
{
    if (!(by > 0.0f))
        return;
    const M3 chest = over(body.r[Chest], back(kChestUpright));
    const V3 seen = in(chest, unit(ahead, kAhead));
    const float angle = std::atan2(seen.x, seen.z);
    const float elevation = std::asin(held(seen.y, -1.0f, 1.0f));
    if (gaze) gaze->follow(angle, elevation);
    const float aside = gaze ? gaze->yaw : held(angle, -1.40f, 1.40f);
    const float up = gaze ? gaze->pitch : held(elevation, -0.70f, 0.61f);
    const V3 own = {std::sin(aside) * std::cos(up), std::sin(up), std::cos(aside) * std::cos(up)};
    const V3 to = out(chest, own);
    // Upright as a man holds his head, a little with his back.
    const V3 top = unit(mix(kUp, chest.y, 0.3f), kUp);
    const V3 right = unit(cross(top, to), chest.x);
    const M3 wanted = {right, cross(to, right), to};
    const M3 as = mix(body.r[Head], wanted, by);
    turn(body, Neck, mix(kStraight, over(as, back(body.r[Head])), 0.4f));
    face(body, Head, as);
}

} // namespace rig
} // namespace coverpose
} // namespace hfe
} // namespace dice

#endif
