#pragma once
// [CHOSEN, not recovered] docs/bot-soldiers.md: what a man does behind a wall. CoverMap finds a place that hides him; this
// tells from which side of what hides him he looks out, how far he has to step for it, what he can have his back to there, and where he
// looks meanwhile: along it to its edge, where somebody may come round it, and never at the wall itself.

#include "BrainWorld.h"
#include "StanceRules.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

struct Stance
{
    StanceKind kind = StanceNone;
    Vec3 from = {0.0f, 0.0f, 0.0f};         // the place it was looked for at
    Vec3 home = {0.0f, 0.0f, 0.0f};         // where he hides: there, or a step closer to the wall and to its edge
    Vec3 out = {0.0f, 0.0f, 0.0f};          // where he stands when he shows himself; home for StanceLow
    Vec3 eyes = {0.0f, 0.0f, 0.0f};         // on the ground below his eyes then: further out when he leans
    Vec3 against = {0.0f, 0.0f, 0.0f};      // the place of the one it hides him from
    int hides = Crouching, shows = Standing;            // the postures
    float lean = 0.0f;                      // how he leans out there, -1 to his left .. 1 to his right
    Wall wall;                              // at his back
    bool right = false;                     // and with his back to it he looks to his right
    float open = 0.0f;                      // the angle he waits at
    bool blind = false;                     // from there he sees nothing but the wall in every direction
    double looked = -1000.0;
};

// For one who is at `place` with this in front of him: somebody he knows of, or the point he watches (`sure` false). `leans`: metres
// that his eyes go to the side when he leans; 0: he does not.
Stance stanceAt(Information* own, const Vec3& place, const Contact& against, float turn, float leans);
// The direction nearest to `wanted` in which he sees further than what stands before him, from that height; `metres`: how far.
float openAngle(Information* own, const Vec3& eyes, float wanted, float prefers, float& metres);

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
