#pragma once
// [CHOSEN, not recovered] docs/bot-soldiers.md: how a man uses what he hides behind, as far as it needs nothing from the engine.
// Tested by Code/Tests/bot_soldier_rules.cpp.

#include "BrainRules.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

enum StanceKind
{
    StanceNone,                             // nothing to hide behind here
    StanceLow,                              // up over it, down again
    StanceLeft, StanceRight,                // a step out past its edge, on his left or his right, and back
    StanceFlat                              // it hides him lying: up on his knees
};

inline const char* stanceName(int kind)
{
    static const char* const names[] = {"none", "over it", "round its left", "round its right", "from the dirt"};
    return kind >= StanceNone && kind <= StanceFlat ? names[kind] : "?";
}

struct StanceFacts
{
    bool hidesStanding = false, hidesCrouched = false, hidesProne = false;      // where he is
    bool overIt = false;                    // standing up there he sees them,
    bool gunOver = true;                    // and what he aims is above it too, not in it
    float left = -1.0f, right = -1.0f;      // metres of a step that way from which he does, < 0 = none that short
    float chest = 1.0f;                     // 0..1, how much of him it still covers when he stands up behind it
};

// Which way he shows himself. Over it when that leaves most of him behind it, else past the nearer edge; `turn` 0..1 keeps two
// men, and one man twice, from doing the same.
inline StanceKind stanceFor(const StanceFacts& in, float turn)
{
    if (!in.hidesCrouched && !in.hidesStanding)
        return in.hidesProne ? StanceFlat : StanceNone;
    const float none = 100.0f;
    const float left = in.left >= 0.0f ? in.left + 0.25f * turn : none, right = in.right >= 0.0f ? in.right + 0.25f * (1.0f - turn) : none;
    const float over = in.overIt && !in.hidesStanding ? 1.1f - 0.5f * in.chest + 0.4f * std::fabs(turn - 0.5f) + (in.gunOver ? 0.0f : 0.6f) : none;
    if (over >= none && left >= none && right >= none)
        return StanceNone;
    if (over <= left && over <= right)
        return StanceLow;
    return left <= right ? StanceLeft : StanceRight;
}

// ---- in and out of it

struct PeekFacts
{
    bool contact = false;                   // somebody he knows of
    float unseen = 0.0f;                    // seconds since anybody saw him
    float pressure = 0.0f;                  // 0..1
    float patience = 0.5f, courage = 0.5f;
};

// Seconds he stays behind it before he looks, and how long he looks. With nobody about he is on watch: more out than in.
inline float staysIn(const PeekFacts& in, float chance)
{
    if (!in.contact)
        return 1.5f + 2.5f * in.patience * (0.5f + chance);
    const float fresh = curve(in.unseen, 12.0f, 1.0f);      // one seen a moment ago is worth a look soon
    return (0.7f + 1.6f * in.patience + 2.5f * (1.0f - fresh)) * (0.7f + 0.6f * chance) * (1.0f + 1.8f * in.pressure);
}

inline float looksOut(const PeekFacts& in, float chance)
{
    if (!in.contact)
        return 4.0f + 5.0f * chance;
    return (0.7f + 0.7f * in.courage + 0.4f * chance) * (1.0f - 0.45f * in.pressure);
}

// ---- his back to it

// `faces`: where it looks, atan2(z, x); `metres` from him to it; `high`: as high as his shoulders when he stands.
struct Wall { bool has = false, high = false; float faces = 0.0f, metres = 0.0f; };

// Through two points of it, seen from him. False: they are one.
inline bool wallThrough(float ax, float az, float bx, float bz, Wall& wall)
{
    const float dx = bx - ax, dz = bz - az, along = std::sqrt(dx * dx + dz * dz);
    if (along < 0.05f)
        return false;
    float nx = -dz / along, nz = dx / along;
    float away = ax * nx + az * nz;
    if (away > 0.0f)
    {
        nx = -nx;
        nz = -nz;
        away = -away;
    }
    wall.faces = std::atan2(nz, nx);
    wall.metres = -away;
    return true;
}

// Along it and a little away from it. `left`: to the side that is his left when he looks at what is behind it.
inline float alongWall(const Wall& wall, bool left) { return wrapped(wall.faces + (left ? -1.0f : 1.0f) * (kPi * 0.5f - 0.12f)); }

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
