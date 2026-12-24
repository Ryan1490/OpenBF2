// [CHOSEN, not recovered] docs/bot-soldiers.md

#include "CoverStance.h"

#include <algorithm>

#include "ToolUse.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

const float kSpare = 0.18f;                 // metres he steps further than he has to: nobody stops on the inch

float eyesIn(int posture) { return posture == Prone ? kFlatEyes : posture == Crouching ? kKneeEyes : kEyes; }

float freeMetres(Information* own, const Vec3& eyes, float angle, float most)
{
    const Vec3 to = {eyes.x + std::cos(angle) * most, eyes.y, eyes.z + std::sin(angle) * most};
    Vec3 hit = to;
    return hitsBefore(eyes, to, own->getAIObject(), hit) ? flat(eyes, hit) : most;
}

} // namespace

float openAngle(Information* own, const Vec3& eyes, float wanted, float prefers, float& metres)
{
    const float ahead = freeMetres(own, eyes, wanted, 30.0f);
    metres = ahead;
    if (ahead > 14.0f)
        return wanted;                      // that is no wall
    float best = wanted, most = ahead;
    for (int i = 1; i <= 12; ++i)
        for (int k = 0; k < 2; ++k)
        {
            const float side = (k == 0) == (prefers >= 0.0f) ? 1.0f : -1.0f;
            const float angle = wanted + side * i * 0.19f;          // eleven degrees
            const float free = freeMetres(own, eyes, angle, 30.0f);
            if (free > std::max(9.0f, ahead * 2.0f))
            {
                metres = free;
                return angle + side * 0.12f;        // a little past the edge
            }
            if (free > most)
            {
                most = free;
                best = angle;
            }
        }
    metres = most;
    return best;
}

Stance stanceAt(Information* own, const Vec3& home, const Contact& against, float turn)
{
    Stance stance;
    stance.home = stance.out = home;
    stance.against = against.place;
    stance.looked = now();
    IAIObject* const self = own->getAIObject();
    IAIObject* const him = objectOf(against);
    const Vec3 eyes = eyesOf(against), body = above(against.place, against.soldier ? 1.0f : 1.6f);
    const float away = std::max(flat(against.place, home), 0.1f);
    const float x = (against.place.x - home.x) / away, z = (against.place.z - home.z) / away;
    const float towards = std::atan2(z, x);

    StanceFacts facts;
    facts.hidesStanding = !clearLine(eyes, above(home, kHead), him, self);
    facts.hidesCrouched = facts.hidesStanding || !clearLine(eyes, above(home, kKneeHead), him, self);
    facts.hidesProne = facts.hidesCrouched || !clearLine(eyes, above(home, kFlatHead), him, self);
    facts.overIt = !facts.hidesStanding && clearLine(above(home, kEyes), body, self, him);
    facts.chest = facts.hidesCrouched && !clearLine(eyes, above(home, 1.3f), him, self) ? 1.0f : 0.4f;
    // Past its edges: a step to the side from which his eyes are free of it. Left is his left, looking at them.
    if (facts.hidesCrouched)
    {
        FootNavigator feet(own);
        const float height = eyesIn(facts.hidesStanding ? Standing : Crouching);
        static const float steps[] = {0.45f, 0.7f, 0.95f, 1.25f, 1.6f};
        for (int side = -1; side <= 1; side += 2)
        {
            float& metres = side < 0 ? facts.left : facts.right;
            for (int i = 0; i < 5 && metres < 0.0f; ++i)
            {
                const float step = steps[i];
                const Vec3 to = {home.x + z * step * side, home.y, home.z - x * step * side};
                Vec3 end = home;
                if (!feet.straight(home, to, end) || flat(end, to) > 0.12f)
                    break;                  // no room that way
                if (clearLine(above(to, height), body, self, him))
                    metres = step;
            }
        }
    }
    stance.kind = stanceFor(facts, turn);
    stance.hides = facts.hidesStanding ? Standing : facts.hidesCrouched ? Crouching : Prone;
    stance.shows = stance.kind == StanceFlat ? Crouching : Standing;
    float prefers = turn < 0.5f ? -1.0f : 1.0f;
    if (stance.kind == StanceLeft || stance.kind == StanceRight)
    {
        const float side = stance.kind == StanceLeft ? -1.0f : 1.0f;
        const float metres = (side < 0.0f ? facts.left : facts.right) + kSpare;
        const Vec3 to = {home.x + z * metres * side, home.y, home.z - x * metres * side};
        FootNavigator feet(own);
        Vec3 end = home;
        feet.straight(home, to, end);
        stance.out = end;
        stance.shows = facts.hidesStanding ? Standing : Crouching;
        prefers = -side;                    // angles grow to his left
    }
    float metres = 0.0f;
    stance.open = openAngle(own, above(home, eyesIn(stance.hides == Prone ? Prone : stance.hides)), towards, prefers, metres);
    stance.blind = metres < 6.0f;
    return stance;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
