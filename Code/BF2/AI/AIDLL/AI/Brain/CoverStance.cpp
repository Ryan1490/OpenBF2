// [CHOSEN, not recovered] docs/bot-soldiers.md

#include "CoverStance.h"

#include <algorithm>

#include "../../../../Game/Objects/Game/CoverPoseRules.h"
#include "ToolUse.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

const float kSpare = 0.18f;                 // metres he steps further than he has to: nobody stops on the inch
const float kBarrel = 0.95f;                // metres from the middle of him to the end of what he aims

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

namespace {

const float kSnug = 0.42f;                  // metres from the middle of him to a wall he stands at
const float kFurthest = 0.84f;              // CoverPoseRules.h: further off his body does not get to it
const float kStepsUp = 4.5f;                // metres he walks to it from the place that hides him

Vec3 beside(const Vec3& at, float angle, float metres)
{
    const Vec3 there = {at.x + std::cos(angle) * metres, at.y, at.z + std::sin(angle) * metres};
    return there;
}

// What he can put his back to there: flat, as wide as his shoulders, and as high as he needs it.
Wall wallAt(Information* own, const Vec3& at, float towards, bool upright, float furthest)
{
    static const float turns[] = {0.0f, 0.55f, -0.55f, 1.05f, -1.05f};
    const float low = upright ? 0.95f : 0.45f, high = upright ? 1.4f : 0.78f;
    Wall wall;
    for (std::size_t i = 0; i < sizeof(turns) / sizeof(turns[0]) && !wall.has; ++i)
    {
        const float angle = towards + turns[i];
        const Vec3 from = above(at, low);
        if (freeMetres(own, from, angle, furthest) >= furthest)
            continue;
        const Vec3 left = beside(from, angle + kPi * 0.5f, 0.2f), right = beside(from, angle - kPi * 0.5f, 0.2f);
        const float one = freeMetres(own, left, angle, furthest + 0.6f), two = freeMetres(own, right, angle, furthest + 0.6f);
        if (std::fabs(one - two) > 0.75f)
            continue;                       // the edge of it, or something in front of it
        const Vec3 a = beside(left, angle, one), b = beside(right, angle, two);
        Wall found;
        if (!wallThrough(a.x - at.x, a.z - at.z, b.x - at.x, b.z - at.z, found) || found.metres > furthest || found.metres < 0.15f)
            continue;
        const float back = found.faces + kPi;
        const auto there = [&](float height, float aside) {
            const float metres = freeMetres(own, above(beside(at, back + kPi * 0.5f, aside), height), back, found.metres + 0.3f);
            return std::fabs(metres - found.metres) < 0.14f;
        };
        found.has = there(low, 0.0f) && there(high, 0.17f) && there(high, -0.17f) && there(low, 0.17f) && there(low, -0.17f);
        found.high = found.has && upright;
        if (found.has)
            wall = found;
    }
    return wall;
}

// As near to it as his legs take him; the rest is his body's.
void goesBack(FootNavigator& feet, Vec3& at, Wall& wall)
{
    if (!wall.has || wall.metres < kSnug + 0.05f)
        return;
    const Vec3 to = beside(at, wall.faces + kPi, wall.metres - kSnug);
    Vec3 end = at;
    feet.straight(at, to, end);
    wall.metres -= (at.x - end.x) * std::cos(wall.faces) + (at.z - end.z) * std::sin(wall.faces);
    at = end;
}

} // namespace

Stance stanceAt(Information* own, const Vec3& place, const Contact& against, float turn, float leans)
{
    Stance stance;
    stance.from = place;
    stance.against = against.place;
    stance.looked = now();
    IAIObject* const self = own->getAIObject();
    IAIObject* const him = objectOf(against);
    const Vec3 eyes = eyesOf(against), body = above(against.place, against.soldier ? 1.0f : 1.6f);
    FootNavigator feet(own);
    Vec3 home = place;
    const auto hiddenAt = [&](const Vec3& at, float height) { return !clearLine(eyes, above(at, height), him, self); };

    StanceFacts facts;
    facts.hidesStanding = hiddenAt(home, kHead);
    facts.hidesCrouched = facts.hidesStanding || hiddenAt(home, kKneeHead);
    facts.hidesProne = facts.hidesCrouched || hiddenAt(home, kFlatHead);
    const float first = std::atan2(against.place.z - home.z, against.place.x - home.x);
    if (facts.hidesCrouched)
    {
        if (facts.hidesStanding)
            stance.wall = wallAt(own, home, first, true, kStepsUp);
        if (!stance.wall.has)
            stance.wall = wallAt(own, home, first, false, kStepsUp);
        const Vec3 before = home;
        goesBack(feet, home, stance.wall);
        // Something low in between, or it does not hide him there: he stays where he was.
        if (stance.wall.has && (stance.wall.metres > kFurthest || !hiddenAt(home, facts.hidesStanding ? kHead : kKneeHead)))
        {
            home = before;
            stance.wall = Wall();
        }
    }
    const float away = std::max(flat(against.place, home), 0.1f);
    const float x = (against.place.x - home.x) / away, z = (against.place.z - home.z) / away;
    const float towards = std::atan2(z, x);
    facts.overIt = !facts.hidesStanding && clearLine(above(home, kEyes), body, self, him);
    facts.gunOver = facts.overIt && freeMetres(own, above(beside(home, towards - kPi * 0.5f, 0.17f), kEyes - 0.2f), towards, kBarrel) >= kBarrel;
    facts.chest = facts.hidesCrouched && hiddenAt(home, 1.3f) ? 1.0f : 0.4f;
    // Past its edges: a step to the side, along it, from which his eyes are free of it, and the gun he holds before him: better a little
    // more of him to be seen than a barrel through a wall. Left is his left, looking at them.
    const float height = eyesIn(facts.hidesStanding ? Standing : Crouching);
    const auto sideOf = [&](int side) {
        return stance.wall.has ? stance.wall.faces + kPi * 0.5f * side : towards - kPi * 0.5f * side;
    };
    const auto eyesAt = [&](const Vec3& at, int side) { return beside(at, towards - kPi * 0.5f * side, leans); };
    const auto gunClear = [&](const Vec3& at, int side) {
        const Vec3 gun = beside(at, towards - kPi * 0.5f * side, coverpose::gunPast(side < 0, leans > 0.0f));
        return freeMetres(own, above(gun, height - 0.2f), towards, kBarrel) >= kBarrel;
    };
    if (facts.hidesCrouched)
    {
        static const float steps[] = {0.0f, 0.2f, 0.45f, 0.7f, 0.95f, 1.25f, 1.6f};
        for (int side = -1; side <= 1; side += 2)
        {
            float& metres = side < 0 ? facts.left : facts.right;
            bool clear = false;
            for (int i = leans > 0.0f ? 0 : 2; i < 7 && !clear; ++i)
            {
                const Vec3 to = beside(home, sideOf(side), steps[i]);
                Vec3 end = home;
                if (i > 0 && (!feet.straight(home, to, end) || flat(end, to) > 0.12f))
                    break;                  // no room that way
                const Vec3 looks = eyesAt(to, side);
                if (!clearLine(above(looks, height), body, self, him) || (leans > 0.0f && !clearLine(above(to, height), above(looks, height), self)))
                    continue;
                clear = gunClear(to, side);
                if (clear || metres < 0.0f)
                    metres = steps[i];
            }
        }
    }
    stance.kind = stanceFor(facts, turn);
    stance.hides = facts.hidesStanding ? Standing : facts.hidesCrouched ? Crouching : Prone;
    stance.shows = stance.kind == StanceFlat ? Crouching : Standing;
    float prefers = turn < 0.5f ? -1.0f : 1.0f;
    const bool aside = stance.kind == StanceLeft || stance.kind == StanceRight;
    const int side = stance.kind == StanceLeft ? -1 : 1;
    Vec3 out = home;
    if (aside)
    {
        float metres = side < 0 ? facts.left : facts.right;
        // Close to its edge he waits, not in the middle of it.
        const float nearer = metres - (leans > 0.0f ? 0.3f : 0.5f);
        if (stance.wall.has && nearer > 0.12f)
        {
            const Vec3 to = beside(home, sideOf(side), nearer);
            Vec3 end = home;
            Wall there;
            if (feet.straight(home, to, end) && flat(end, to) < 0.12f && hiddenAt(end, facts.hidesStanding ? kHead : kKneeHead))
                there = wallAt(own, end, stance.wall.faces + kPi, stance.wall.high, 1.2f);
            if (there.has && there.metres < kFurthest)
            {
                stance.wall = there;
                home = end;
                metres -= nearer;
            }
        }
        const Vec3 to = beside(home, sideOf(side), metres + (leans > 0.0f ? 0.08f : kSpare));
        out = home;
        feet.straight(home, to, out);
        stance.shows = facts.hidesStanding ? Standing : Crouching;
        stance.lean = leans > 0.0f ? static_cast<float>(side) : 0.0f;
        prefers = -static_cast<float>(side);            // angles grow to his left
    }
    stance.home = home;
    stance.out = out;
    stance.eyes = stance.lean != 0.0f ? eyesAt(out, side) : out;
    const Vec3 waits = above(home, eyesIn(stance.hides));
    // Along the wall at his back, to its edge; without an edge, where there is more to see.
    bool looks = false;
    for (int i = 0; stance.wall.has && !looks && i < (aside ? 1 : 2); ++i)
    {
        const bool left = aside ? side < 0 : (turn < 0.5f) == (i == 0);
        const float angle = alongWall(stance.wall, left);
        // Never with his back to them as well.
        if (std::fabs(wrapped(angle - towards)) < 2.2f && freeMetres(own, waits, angle, 6.0f) > (i == 0 ? 3.0f : 2.2f))
        {
            looks = true;
            stance.open = angle;
            stance.right = left;            // with his back to it that is his right
        }
    }
    stance.wall.has = looks;
    if (!looks)
    {
        float metres = 0.0f;
        stance.open = openAngle(own, waits, towards, prefers, metres);
        stance.blind = metres < 6.0f;
    }
    return stance;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
