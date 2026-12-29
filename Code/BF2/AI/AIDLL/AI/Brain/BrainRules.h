#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: rules of the bots' brain that need nothing from the engine.
// Tested by Code/Tests/bot_brain_rules.cpp.

#include <cmath>
#include <vector>

#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

inline float clamp01(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }

inline float flat(const Vec3& a, const Vec3& b)
{
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
}

// ---- scores

// 0 at `from`, 1 at `to`, straight in between; from > to gives a falling curve. power > 1 keeps it low longer.
inline float curve(float x, float from, float to, float power = 1.0f)
{
    if (from == to)
        return x >= to ? 1.0f : 0.0f;
    const float y = clamp01((x - from) / (to - from));
    return power == 1.0f ? y : std::pow(y, power);
}

// The product of several 0..1 considerations, corrected so that many of them do not sink the score.
inline float together(const float* scores, int count)
{
    float product = 1.0f;
    for (int i = 0; i < count; ++i)
        product *= clamp01(scores[i]);
    return count < 2 ? product : product + (1.0f - product) * (1.0f - 1.0f / count) * product;
}

template <int N>
inline float together(const float (&scores)[N]) { return together(scores, N); }

// ---- the soldier's arbiter

enum Level { LevelSurvive, LevelTask, LevelOpportunity, LevelRest, kLevels };

inline const char* levelName(int level)
{
    static const char* const names[] = {"survive", "task", "opportunity", "rest"};
    return level >= 0 && level < kLevels ? names[level] : "none";
}

struct Option
{
    int action;
    Level level;
    float score;                            // 0..1
};

// The first level that has an option worth `floor` decides; within it the best score wins. What runs already
// gets `inertia` more, so that two close scores do not make the bot swing. Returns the index, or -1.
inline int pick(const std::vector<Option>& options, int current, float inertia, float floor)
{
    for (int level = 0; level < kLevels; ++level)
    {
        int best = -1;
        float bestScore = 0.0f;
        for (std::size_t i = 0; i < options.size(); ++i)
        {
            if (options[i].level != level || !(options[i].score > 0.0f))
                continue;
            const float score = options[i].score + (options[i].action == current ? inertia : 0.0f);
            if (score >= floor && (best < 0 || score > bestScore))
            {
                best = static_cast<int>(i);
                bestScore = score;
            }
        }
        if (best >= 0)
            return best;
    }
    return -1;
}

// ---- pressure: how much fire comes in, 0 calm .. 1 pinned down

struct Pressure
{
    float value = 0.0f;
    double time = 0.0;

    // It halves every `halfLife` seconds.
    float at(double now, float halfLife) const
    {
        if (!(value > 0.0f) || now <= time)
            return value;
        return value * std::pow(0.5f, static_cast<float>(now - time) / (halfLife > 0.01f ? halfLife : 0.01f));
    }
    void add(float amount, double now, float halfLife)
    {
        value = clamp01(at(now, halfLife) + amount);
        time = now;
    }
};

// A round that passes close presses more than one further away; a hit presses most.
inline float shotPressure(float miss, bool hit) { return hit ? 0.45f : 0.18f * curve(miss, 10.0f, 0.5f); }

// ---- shells

// Seconds a soldier stays flat after a burst `away` metres off; 0 = it was too far to matter.
inline float diveTime(float away, float blastRadius, float range, float longest)
{
    const float reach = range > blastRadius * 2.0f ? range : blastRadius * 2.0f;
    if (away >= reach)
        return 0.0f;
    return longest * (0.45f + 0.55f * curve(away, reach, 0.0f));
}

// One shell some way off makes nobody stop running; a second one within a few seconds, or a burst close by, does.
inline bool throwsDown(float away, float blastRadius, bool another)
{
    return another || away < (blastRadius > 8.0f ? blastRadius : 8.0f) * 1.2f;
}

// ---- artillery: a salvo falls for half a minute about one place. Whoever lies there until it is over is hit by the third shell, or the fifth.

struct Barrage
{
    Vec3 middle = {0.0f, 0.0f, 0.0f};
    double last = -1000.0;
    int shells = 0;
    bool sure = false;

    bool takes(const Vec3& at, double time) const
    {
        const float x = at.x - middle.x, z = at.z - middle.z;
        return shells > 0 && time - last < 12.0 && x * x + z * z < 85.0f * 85.0f;
    }
    bool lasts(double time) const { return sure && time > last - 1.0 && time - last < 9.0; }      // the next shell is due
    // A howitzer of BF2 bursts over 15 m, one of AIX over 40.
    void add(const Vec3& at, double time, float blastRadius)
    {
        ++shells;
        sure = sure || shells > 1 || blastRadius >= 25.0f;
        const float part = 1.0f / static_cast<float>(shells < 6 ? shells : 6);
        middle.x += (at.x - middle.x) * part;
        middle.y += (at.y - middle.y) * part;
        middle.z += (at.z - middle.z) * part;
        last = time;
    }
};
// The next 45 metres of his way lead into it, and he is not in it yet.
inline bool entersBarrage(const Vec3& at, const Vec3& to, const Vec3& middle, float clear)
{
    const float x = to.x - at.x, z = to.z - at.z, length = std::sqrt(x * x + z * z);
    const float mx = middle.x - at.x, mz = middle.z - at.z;
    if (mx * mx + mz * mz < clear * clear || length < 0.1f)
        return false;
    float along = (mx * x + mz * z) / length;
    along = along < 0.0f ? 0.0f : along > length ? length : along;
    along = along > 45.0f ? 45.0f : along;
    const float dx = mx - x / length * along, dz = mz - z / length * along;
    return dx * dx + dz * dz < clear * clear;
}
// Seconds flat for a shell that far away: the first one surprises him; under the others he runs.
inline float barrageFlat(float away, bool first) { return first && away < 20.0f ? 0.5f : 0.0f; }
// Metres from its middle within which he runs. `runs`: he does already; `sinceOut`: seconds since he got out of it.
inline float barrageReach(bool runs, double sinceOut, float clear) { return runs ? clear + 10.0f : sinceOut < 20.0 ? clear - 14.0f : clear; }
inline bool takesRoof(float metresToIt, float metresOut) { return metresToIt < 0.6f * metresOut; }

// ---- postures

enum Posture { Standing, Crouching, Prone };

inline const char* postureName(int posture)
{
    return posture == Prone ? "prone" : posture == Crouching ? "crouched" : posture == Standing ? "standing" : "free";
}

struct PostureRules
{
    float dangerRange = 150.0f;             // a threat further away does not change how one stands
    float crouchFrom = 22.0f;               // metres to his target from which he kneels to shoot
    float lieFrom = 70.0f;                  // and from which he lies down
    float sneakMetres = 10.0f;              // behind something low he walks bent for the last metres at most
    float watchCrouchAfter = 2.0f;          // seconds still before crouching with no threat around
};

struct PostureInput
{
    bool moving = false;
    bool lies = false;                      // he does already
    float threat = -1.0f;                   // metres to the nearest one, < 0 = none known
    bool hiddenCrouched = false;            // from every known threat
    bool hiddenProne = false;
    bool hiddenStanding = false;
    bool hiding = false;                    // wants to be out of sight rather than to look
    bool armour = false;                    // a vehicle that can kill him is about: nobody lies down before it
    float pressure = 0.0f;
    float toGo = 0.0f;                      // metres left
    float still = 0.0f;                     // seconds without moving
};

// Lying hides him and kneeling does not, and they shoot at him: flat on the ground, if it is not far. Then he keeps to it until it is quiet.
inline bool crawlsOn(const PostureInput& in)
{
    if (!in.hiddenProne || in.hiddenStanding || in.armour)
        return false;
    if (in.hiddenCrouched)                  // something low, and it rains bullets: nothing of him over it
        return in.toGo < (in.lies ? 11.0f : 8.0f) && in.pressure > (in.lies ? 0.35f : 0.65f);
    return in.toGo < (in.lies ? 18.0f : 13.0f) && in.pressure > (in.lies ? 0.12f : 0.45f);
}

// How hard they have to shoot at him before he stays down where he is: harder than what keeps him there.
inline float ducksFrom(float nerve, bool ducks) { return nerve + (ducks ? 0.08f : 0.3f); }
// `left`: metres to the place he is on his way to, < 0: none. The last few he runs.
inline bool ducksOnWay(float left) { return left < 0.0f || left > 8.0f; }

inline Posture posture(const PostureInput& in, const PostureRules& rules)
{
    const bool threatened = in.threat >= 0.0f && in.threat < rules.dangerRange;
    if (in.moving && threatened && crawlsOn(in))
        return Prone;
    if (in.moving)                          // speed is what protects him
        return threatened && in.hiddenCrouched && !in.hiddenStanding && in.toGo < rules.sneakMetres ? Crouching : Standing;
    if (!threatened)
        return in.still > rules.watchCrouchAfter ? Crouching : Standing;
    if (in.hiddenCrouched || in.armour)
        return in.hiding && in.hiddenProne && !in.armour && in.pressure > 0.85f ? Prone : Crouching;
    if (in.hiding && in.hiddenProne)
        return Prone;
    return in.threat > rules.lieFrom && in.pressure > 0.25f && in.still > 1.0f ? Prone : Crouching;
}

// What a weapon is best fired from, as the mod says (weaponTemplate.setFiringPose): from the knee he kneels sooner and lies
// down later, lying he does both sooner. Standing says nothing, it is also what a weapon without that line has.
inline PostureRules firedFrom(PostureRules rules, Posture likes)
{
    if (likes != Standing)
        rules.crouchFrom *= 0.5f;
    if (likes != Standing)
        rules.lieFrom *= likes == Prone ? 0.7f : 1.5f;
    return rules;
}

// How far from its target a weapon is at its best (weaponTemplate.optimalRangePercentage); 0 = the mod does not say.
inline float bestRange(float least, float most, float percentage)
{
    return percentage >= 1.0f && most > least ? least + (most - least) * (percentage < 100.0f ? percentage : 100.0f) * 0.01f : 0.0f;
}

// From how far he stops on his way for a few shots: `most`, less with a weapon that is no good from there.
inline float stopsWithin(float most, float best) { return best > 0.0f && best * 1.2f < most ? best * 1.2f : most; }

// Of two targets the one he can shoot now goes first, whatever the other is worth: nobody hits what he has lost from sight.
inline bool goesBefore(bool can, float score, bool otherCan, float other) { return can != otherCan ? can : score > other; }

// How far he shoots with a weapon that reaches `most` metres by the files of the mod. From a rest an aimed shot goes further: `beyond`
// times, with a weapon that hits with its round (`straight`: no blast, nothing thrown) and reaches `from` metres at least.
inline float reaches(float most, bool rests, bool straight, float beyond, float from)
{
    return rests && straight && most >= from && beyond > 1.0f ? most * beyond : most;
}

// Out there he fires a round or two, a few from a belt.
inline int roundsAt(int rounds, float away, float most, bool belt)
{
    const int few = belt ? 4 : 2;
    return away > most && rounds > few ? few : rounds;
}

// Whether he stays at a gun that stands there: `sat` seconds since he sat down, `seen` since he saw an enemy from it (negative: nobody).
inline bool staysAtGun(double sat, double seen, float stay, float pressure)
{
    return pressure < 0.7f && (sat < stay || (seen >= 0.0 && seen < stay));
}

// What a weapon is worth to him now against a man on foot, times what the mod says: a scope is in his way at a few steps, and he does not
// change his mind with every step of the other.
inline float handy(float distance, bool precise, bool inHand)
{
    return (precise ? 0.45f + 0.55f * curve(distance, 10.0f, 24.0f) : 1.0f) * (inHand ? 1.12f : 1.0f);
}

// Whether it is one for aimed shots from afar: the mod says so, or it reaches far and has few rounds.
inline bool isPrecise(bool declared, float reach, int magazine) { return declared || (reach >= 130.0f && magazine > 0 && magazine < 30); }

// 0..1: how well the distance of a place from the enemy suits his weapon.
inline float rangeSuits(float distance, float best)
{
    if (!(best > 1.0f))
        return 1.0f;
    const float ratio = distance / best;
    return ratio > 1.0f ? curve(ratio, 2.0f, 1.0f) : curve(ratio, 0.05f, 0.35f);
}

// The posture he wants to shoot from; the caller goes up from there until his target is in a clear line.
inline Posture firingPosture(float away, bool inCover, bool steady, bool armour, float still, const PostureRules& rules)
{
    if (!armour && still > 1.2f && away > rules.lieFrom * (steady ? 0.6f : 1.0f))
        return Prone;
    return away < rules.crouchFrom && !inCover ? Standing : Crouching;
}

// ---- pace

struct PaceRules
{
    float least = 6.0f;                     // metres to go from which he starts to run
    float reserve = 0.3f;                   // the breath he keeps when nothing presses
    float fresh = 0.65f;                    // and from which he runs again
};

// Whether a point of his path is on the floor above or below him: no stairs are that steep.
inline bool isOtherFloor(const Vec3& feet, const Vec3& point)
{
    return std::fabs(point.y - feet.y) > 2.2f && flat(point, feet) < 2.5f;
}

// How high a polygon of the mesh lies at a place on it or beside it. Never beyond its corners: the plane of the front of
// a step is on other floors a hand's breadth further on.
inline bool floorAt(const std::vector<const Vec3*>& corners, const Vec3& at, float& height)
{
    if (corners.empty())
        return false;
    float least = corners[0]->y, most = corners[0]->y;
    for (std::size_t i = 1; i < corners.size(); ++i)
    {
        least = corners[i]->y < least ? corners[i]->y : least;
        most = corners[i]->y > most ? corners[i]->y : most;
    }
    height = (least + most) * 0.5f;
    for (std::size_t i = 2; i < corners.size(); ++i)
    {
        const Vec3 &a = *corners[0], &b = *corners[i - 1], &c = *corners[i];
        const float x = (b.y - a.y) * (c.z - a.z) - (b.z - a.z) * (c.y - a.y);
        const float y = (b.z - a.z) * (c.x - a.x) - (b.x - a.x) * (c.z - a.z);
        const float z = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::fabs(y) < 0.001f)
            continue;                       // these three lie in one line, or upright
        height = a.y - ((at.x - a.x) * x + (at.z - a.z) * z) / y;
        break;
    }
    height = height < least ? least : height > most ? most : height;
    return true;
}

// Whether to run; `breath` 0..1, `runs` = he does already.
inline bool hurries(float toGo, float breath, bool runs, bool pressed, const PaceRules& rules)
{
    if (toGo < (runs ? 2.5f : rules.least))
        return false;
    return breath > (pressed ? (runs ? 0.02f : 0.12f) : runs ? rules.reserve : rules.fresh);
}

// Whether to set out for a vehicle `away` metres off: not under fire, nor past the nearest threat, nor with an enemy seen
// a moment ago (`seen` seconds, < 0 = never). Who is on his way takes more to turn back than to start.
inline bool mayBoard(float away, float pressure, float seen, float threat, bool onHisWay)
{
    if (pressure > (onHisWay ? 0.6f : 0.35f))
        return false;
    if (away <= 12.0f)
        return true;
    if (seen >= 0.0f && seen < (onHisWay ? 25.0f : 40.0f))
        return false;
    return threat >= away * (onHisWay ? 0.4f : 1.0f);
}

// ---- a driver whose gun has a target (docs/navmesh.md)

struct DriverFacts
{
    double time = 0.0;
    bool sent = false;                      // he has somewhere to go, and is not there yet
    bool man = true;                        // the target is a soldier
    bool duels = false;                     // he sees it, and his gun reaches it
    bool vain = false;                      // he has seen it for a while and not fired: it stands too low, too high, or behind something
    bool must = false;                      // he falls back, or away from where he was caught: nothing stops him
};

struct DriverMind                           // kept from one target to the next: they change every other second
{
    double stood = -1000.0;                 // since when he has stood for a duel
    double passes = -1000.0;                // until when he does not stop for another
    bool stands = false;                    // for one, now
};

enum DriverMove { DriverGoesOn, DriverStands };

// Men he shoots at on the way. For a vehicle he stops, since a gun hits best standing; but not for ever, and he does not
// look for what went out of his sight. Nor does he rock between the two: his target changes every other second.
inline DriverMove driverMove(const DriverFacts& in, DriverMind& mind)
{
    const double kLeast = 3.0, kLongest = 12.0, kOnward = 6.0;
    if (in.time < mind.stood || in.time < mind.passes - kOnward)
        mind = DriverMind();                // another game
    const bool duels = in.duels && !in.man && !in.vain && !in.must;
    if (in.vain || in.must)
    {
        mind.stands = false;
        mind.passes = in.time + kOnward;
    }
    if (mind.stands && in.time - mind.stood >= (duels ? kLongest : kLeast))
    {
        mind.stands = false;
        mind.passes = in.time + kOnward;
    }
    else if (!mind.stands && duels && in.time >= mind.passes)
    {
        mind.stands = true;
        mind.stood = in.time;
    }
    return in.sent && !mind.stands ? DriverGoesOn : DriverStands;
}

// ---- eyes

const float kPi = 3.14159265f;

inline float wrapped(float angle)           // -pi .. pi
{
    while (angle > kPi)
        angle -= 2.0f * kPi;
    while (angle < -kPi)
        angle += 2.0f * kPi;
    return angle;
}

// Towards `wanted`, but no more than `most` off the way he goes: nobody walks sideways for long.
inline float turnedTo(float way, float wanted, float most)
{
    const float off = wrapped(wanted - way);
    return way + (off < -most ? -most : off > most ? most : off);
}

// The same for somebody he keeps an eye on as he goes. Right behind him one shoulder is as good as the other: he keeps to the one he looks
// over already (`side` -1 or 1, 0: none). Without that he looked over both in turn, at every step.
inline float turnedTo(float way, float wanted, float most, float& side)
{
    const float off = wrapped(wanted - way);
    if (std::fabs(off) < 2.4f || side == 0.0f)
        side = off < 0.0f ? -1.0f : 1.0f;
    return std::fabs(off) < most ? way + off : way + side * most;
}

// `to` as his eyes follow it: most of a turn in a sixth of a second.
inline float eases(float from, float to, float seconds) { return from + wrapped(to - from) * (1.0f - std::exp(-9.0f * seconds)); }

// A head turns like a head: it gathers speed and slows down before it is there. Without that a glance over the shoulder took one frame,
// went past it, and came back in three.
struct Turn
{
    double last = -1000.0;
    float angle = 0.0f, rate = 0.0f;

    // Once a frame: `now` is where he looks, `to` where he means to; about `seconds` until he does, `most` radians a second at most.
    float follow(double time, float now, float to, float seconds, float most)
    {
        const float step = static_cast<float>(time - last);
        const bool goesOn = step >= 0.0f && step < 0.3f && std::fabs(wrapped(now - angle)) < 0.6f;
        last = time;
        if (!goesOn)
        {
            angle = now;
            rate = 0.0f;
            return angle;
        }
        const float eager = 2.0f / seconds, x = eager * step, fades = 1.0f / (1.0f + x + 0.48f * x * x + 0.235f * x * x * x);
        const float all = wrapped(angle - to), reach = most * seconds, off = all < -reach ? -reach : all > reach ? reach : all;
        const float push = (rate + eager * off) * step;
        rate = (rate - eager * push) * fades;
        angle = wrapped(angle - off + (off + push) * fades);
        return angle;
    }
};

// `down` metres to the ground, so many metres ahead: steeper than some stairs (38 degrees), and he would slide or fall.
inline bool isDrop(float metres, float down) { return down > 0.85f * metres + 0.25f; }

// A sheer drop: nobody goes there on foot, whatever he follows. No stairs are that steep.
inline bool isCliff(float metres, float down) { return down > 1.6f * metres + 1.0f; }

// A number in 0..1 that stays the same for the same arguments: chances one can replay.
inline float chance(unsigned int a, unsigned int b, unsigned int c)
{
    unsigned int h = a * 2654435761u ^ (b + 0x9E3779B9u) * 2246822519u ^ (c + 0x7F4A7C15u) * 3266489917u;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return (h % 10000u) / 10000.0f;
}

// A short look aside every `every` seconds: radians off the way, 0 most of the time.
inline float glance(unsigned int who, double time, float every, float lasts, float wide)
{
    const double turn = time / every + chance(who, 1, 2);
    const unsigned int count = static_cast<unsigned int>(turn);
    if ((turn - count) * every > lasts)
        return 0.0f;
    const float where = chance(who, count, 17);
    return (where < 0.5f ? -1.0f : 1.0f) * wide * (0.6f + 0.8f * std::fabs(where - 0.5f));
}

// On watch the eyes wander over a sector, `wide` radians to each side.
inline float sweep(unsigned int who, double time, float every, float wide)
{
    return wide * (2.0f * chance(who, static_cast<unsigned int>(time / every + chance(who, 3, 5)), 23) - 1.0f);
}

// Stunned or blinded, his head goes to both sides of where he looked when it came. Not of where he looks by now: each step would add
// to the last one, and he would turn round and round.
inline float gropes(float faced, unsigned int who, double time) { return faced + sweep(who, time, 0.7f, 0.7f); }

// For the statistics, once a frame: whether he has turned right round himself, and whether his gun shakes (six times to and fro in a second).
struct Swings
{
    enum What { None, Spun, Shook };
    double last = -1000.0, since = 0.0, turnedAt[6] = {-1000.0, -1000.0, -1000.0, -1000.0, -1000.0, -1000.0};
    float yaw = 0.0f, sum = 0.0f, step = 0.0f;
    int next = 0;

    What add(double time, float to)
    {
        const float turn = std::remainder(to - yaw, 2.0f * kPi);
        const bool goesOn = time >= last && time - last < 0.3;
        last = time;
        yaw = to;
        if (!goesOn || turn * sum < 0.0f || time - since > 3.0)
        {
            sum = 0.0f;
            since = time;
        }
        if (!goesOn)
            return None;
        sum += turn;
        if (std::fabs(sum) > 1.9f * kPi)
        {
            sum = 0.0f;
            since = time;
            return Spun;
        }
        if (std::fabs(turn) < 0.006f)
            return None;
        const bool back = turn * step < 0.0f;
        step = turn;
        if (!back)
            return None;
        const double first = turnedAt[next];
        turnedAt[next] = time;
        next = (next + 1) % 6;
        if (time - first > 1.0)
            return None;
        for (int i = 0; i < 6; ++i)
            turnedAt[i] = -1000.0;
        return Shook;
    }
};

// ---- tactical points

enum Purpose { PurposeRefuge, PurposeBound, PurposeHold, PurposeFire, PurposeFlank, PurposeAmbush };

struct Spot
{
    float way = 0.0f;                       // metres to walk there
    float turn = 0.0f;                      // 0 = straight on as he runs now .. 1 = back where he came from
    float advance = 0.0f;                   // metres gained towards the objective (negative: lost)
    float wanted = 0.0f;                    // metres one wanted to gain
    bool hidesCrouched = false;             // from every threat that matters
    bool hidesProne = false;
    float cover = -1.0f;                    // 0..1, how much of what threatens him it hides him from; < 0 = as above
    bool view = false;                      // standing up there, the threat (or the sector) is in sight
    bool solid = false;                     // something stands within a step on the threat's side
    float threat = 60.0f;                   // metres to the nearest threat
    float mate = 100.0f;                    // metres to the nearest place a comrade has taken
    float exposedWay = 0.0f;                // 0..1 of the way in the threats' sight
    float height = 0.0f;                    // metres above the threat
    float suits = 1.0f;                     // 0..1: whether his weapon is good from there, rangeSuits
    float aside = 1.0f;                     // PurposeFlank: 0 = from where he comes, 1 = a right angle to it, or more; PurposeAmbush: roundGun
    float gun = 0.0f, reach = 0.0f;         // PurposeAmbush: metres to the tank, and how far his launcher goes
};

// Hidden from each of the threats, crouched 1, lying 0.5, not at all 0, the most pressing first: the second counts for
// half of the first, the third for a quarter.
inline float coverFrom(const float* hides, int count)
{
    float sum = 0.0f, all = 0.0f, weight = 1.0f;
    for (int i = 0; i < count; ++i, weight *= 0.5f)
    {
        sum += weight * hides[i];
        all += weight;
    }
    return all > 0.0f ? sum / all : 1.0f;
}

// Which side of a tank a place lies on, `x`, `z` from the tank to it, `gunX`, `gunZ` where its gun points: 0 before it, 0.7 beside it, 1 behind.
inline float roundGun(float gunX, float gunZ, float x, float z)
{
    const float length = std::sqrt((gunX * gunX + gunZ * gunZ) * (x * x + z * z));
    const float along = length > 0.01f ? (gunX * x + gunZ * z) / length : 1.0f;
    return along > 0.0f ? 0.7f * (1.0f - along) : 0.7f - 0.3f * along;
}

// How good a place is for a purpose, 0..1; 0 = useless.
// Whether a tank that has a clear line to him makes him run for cover. `aims`: its gun is on him; `onWay`: he is running somewhere.
inline bool mindsTank(bool aims, float away, bool onWay) { return aims || away < 45.0f || !onWay; }
// He has a launcher for it. Whether he shoots now, whatever else he is about: `aims`, its gun is on him; `low`, something hides him to the chest.
inline bool strikesNow(bool aims, float away, bool low) { return !aims || low || away > 45.0f; }
// How many of a side of `men` come back with a launcher when it knows of so many tanks: `each` for one, a quarter of them at most.
inline int huntersWanted(int tanks, int men, float each)
{
    const int most = men < 4 ? 1 : men / 4, wanted = static_cast<int>(tanks * each + 0.5f);
    return each <= 0.0f || tanks <= 0 ? 0 : wanted < most ? wanted : most;
}

// Whether he goes for a vehicle with a charge. `runs`: he is on his way; `aims`: its gun is on him; `most`: metres from which he sets out.
inline bool plantsNow(bool runs, bool aims, float away, float pressure, float most)
{
    if (!runs)
        return (!aims || away < 14.0f) && away < most && pressure < 0.6f;
    return (!aims || away < 28.0f) && away < 1.6f * most && pressure < 0.9f;    // half way there is no time to think again
}
// Whether somebody or something keeps him from laying a mine. `lays`: he has it in his hand; metres to an enemy he sees, < 0 without one, and to
// the nearest his squad knows of.
inline bool keptFrom(bool lays, float sees, float knows, float pressure)
{
    const float near = lays ? 18.0f : 45.0f;
    return (sees >= 0.0f && sees < near) || knows < (lays ? 18.0f : 32.0f) || pressure > (lays ? 0.55f : 0.35f);
}
// Seconds behind his cover before he comes out for a shot at it.
inline double outForTank(bool aims, float courage) { return (aims ? 1.8 : 0.6) + 1.4 * (1.0 - courage); }

// Whether he goes on to the cover he is on his way to, `left` metres off, instead of turning back to a nearer one.
inline bool runsOn(float left, float pressure) { return left < (pressure < 0.2f ? 34.0f : 22.0f); }

// With a new order on his way: whether he goes on to his place for a moment. `since`: seconds since he set out for it, `left`: metres to it.
inline bool goesOnFirst(double since, float left, float pressure) { return since < 2.5 && left > 3.0f && pressure < 0.3f; }

inline float spotScore(const Spot& spot, Purpose purpose)
{
    if (spot.mate < 2.0f || spot.threat < 6.0f)
        return 0.0f;
    const float cover = spot.cover >= 0.0f ? spot.cover : spot.hidesCrouched ? 1.0f : spot.hidesProne ? 0.5f : 0.0f;
    const float hides = 0.12f + 0.88f * clamp01(cover);
    const float spacing = 0.6f + 0.4f * curve(spot.mate, 2.0f, 6.0f);
    const float way = spot.way + 16.0f * clamp01(spot.turn);    // to stop, turn round and run again costs him that
    // What counts is the metres in sight: ten are a dash, thirty are a death.
    const float open = spot.way * clamp01(spot.exposedWay);
    const float covered = (1.0f - 0.5f * clamp01(spot.exposedWay)) * (0.1f + 0.9f * curve(open, 26.0f, 9.0f));
    const float solid = spot.solid ? 1.0f : 0.75f;
    if (purpose == PurposeRefuge)
    {
        if (cover < 0.4f)
            return 0.0f;
        const float near = curve(way, 35.0f, 2.0f);
        const float s[] = {hides, near, spacing, covered, solid};
        return together(s);
    }
    if (purpose == PurposeBound)
    {
        const float wanted = spot.wanted > 4.0f ? spot.wanted : 4.0f;
        if (spot.advance < wanted * 0.25f)
            return 0.0f;
        const float gain = spot.advance <= wanted ? 0.4f + 0.6f * curve(spot.advance, 0.0f, wanted)
                                                  : 1.0f - 0.5f * curve(spot.advance, wanted, wanted * 2.0f);
        const float detour = curve(way, wanted * 3.0f + 10.0f, wanted);
        const float s[] = {hides, gain, 0.3f + 0.7f * detour, spacing, covered, solid, spot.view ? 1.0f : 0.8f, 1.0f - 0.35f * clamp01(spot.turn)};
        return together(s);
    }
    if (purpose == PurposeFlank)
    {
        // Beside somebody who hides: it is there to see him.
        if (!spot.view)
            return 0.0f;
        const float near = 0.25f + 0.75f * curve(way, 90.0f, 15.0f);
        const float reach = spot.threat < 14.0f ? curve(spot.threat, 5.0f, 10.0f) : 1.0f - 0.6f * curve(spot.threat, 14.0f, 34.0f);
        const float s[] = {0.55f + 0.45f * hides, near, reach, spacing, covered};
        return together(s) * (0.4f + 0.6f * clamp01(spot.aside));
    }
    if (purpose == PurposeAmbush)
    {
        if (!spot.view || spot.gun < 12.0f || spot.gun > spot.reach * 0.92f)
            return 0.0f;
        const float s[] = {0.4f + 0.6f * hides, 0.25f + 0.75f * curve(way, 75.0f, 10.0f), covered, spacing, 1.0f - 0.35f * curve(spot.gun, 0.5f * spot.reach, spot.reach)};
        return together(s) * (0.4f + 0.6f * clamp01(spot.aside));
    }
    // To hold or to shoot from: it must see, and the closer the better.
    const float near = 0.35f + 0.65f * curve(way, purpose == PurposeFire ? 30.0f : 45.0f, 3.0f);
    const float high = 0.8f + 0.2f * curve(spot.height, 0.0f, 6.0f);
    const float s[] = {hides, spot.view ? 1.0f : 0.25f, near, spacing, high, solid};
    // However near and however good the view: in the open it is where he falls.
    return together(s) * (0.7f + 0.3f * clamp01(spot.suits)) * (0.6f + 0.4f * clamp01(cover * 1.6f));
}

// ---- noticing: an enemy in a clear line is seen sooner or later, and the less he shows the later

// Chance to notice him during one look, `range` being where that becomes hard.
inline float noticeChance(float distance, float range)
{
    return range > 0.0f ? curve(distance, range * 1.4f, range * 0.5f) : 0.0f;
}

// ---- the squad: one element moves, the other covers

struct BoundRules
{
    float arrivedShare = 0.6f;              // of the movers, before the others go
    float shortest = 2.0f;                  // seconds
    float longest = 14.0f;
};

// Seconds at a cover before he goes on. `few`: they are two at most; `sees`: an enemy; `danger`: they shoot at him, or are not far.
inline double pauseAt(float pause, float patience, bool few, bool sees, bool danger)
{
    double wait = pause * (1.0f + 2.0f * patience) * (few ? 1.4f : 1.0f);
    if (sees)
        wait += 1.5;                        // he shoots first
    if (danger)
        wait += 0.8f + 1.2f * patience;     // behind it, and a look, before he runs again: out at once he was half a bound from the next
    return wait;
}

// Even members in element 0, odd ones in element 1; a lone soldier is always in the one that moves.
inline int elementOf(int rank, int count) { return count < 2 ? 0 : rank & 1; }

// Whether the other element's turn has come.
inline bool boundOver(int movers, int arrived, double elapsed, const BoundRules& rules)
{
    if (movers <= 0 || elapsed > rules.longest)
        return true;
    return elapsed >= rules.shortest && arrived >= static_cast<int>(std::ceil(movers * rules.arrivedShare - 0.001f));
}

// The direction member `rank` of `count` watches: the threat first, then spread to both sides of it.
inline float sectorAngle(int rank, int count, float threatAngle, bool around)
{
    if (rank <= 0 || count < 2)
        return threatAngle;
    const float step = around ? 2.0f * kPi / count : (count > 5 ? kPi * 0.8f : kPi * 0.5f) / count;
    const int turns = (rank + 1) / 2;
    return threatAngle + (rank & 1 ? 1.0f : -1.0f) * step * turns;
}

// The point `metres` along a route, and the way that is left from the point of the route nearest to `at`.
inline float routeLength(const std::vector<Vec3>& route)
{
    float length = 0.0f;
    for (std::size_t i = 1; i < route.size(); ++i)
        length += flat(route[i - 1], route[i]);
    return length;
}

inline Vec3 routeAt(const std::vector<Vec3>& route, float metres)
{
    const Vec3 zero = {0.0f, 0.0f, 0.0f};
    if (route.empty())
        return zero;
    for (std::size_t i = 1; i < route.size(); ++i)
    {
        const float leg = flat(route[i - 1], route[i]);
        if (metres <= leg && leg > 0.0f)
        {
            const float share = metres < 0.0f ? 0.0f : metres / leg;
            const Vec3 point = {route[i - 1].x + (route[i].x - route[i - 1].x) * share,
                                route[i - 1].y + (route[i].y - route[i - 1].y) * share,
                                route[i - 1].z + (route[i].z - route[i - 1].z) * share};
            return point;
        }
        metres -= leg;
    }
    return route.back();
}

// Metres along the route of its point nearest to `at`.
inline float routeProgress(const std::vector<Vec3>& route, const Vec3& at)
{
    float done = 0.0f, best = 0.0f, bestAway = 1e9f;
    for (std::size_t i = 1; i < route.size(); ++i)
    {
        const float dx = route[i].x - route[i - 1].x, dz = route[i].z - route[i - 1].z;
        const float lengthSqr = dx * dx + dz * dz;
        const float share =
            lengthSqr > 0.0f ? clamp01(((at.x - route[i - 1].x) * dx + (at.z - route[i - 1].z) * dz) / lengthSqr) : 0.0f;
        const float x = route[i - 1].x + dx * share - at.x, z = route[i - 1].z + dz * share - at.z;
        const float away = std::sqrt(x * x + z * z);
        const float leg = std::sqrt(lengthSqr);
        if (away < bestAway)
        {
            bestAway = away;
            best = done + leg * share;
        }
        done += leg;
    }
    return best;
}

// How far along the route one first stands on dry ground from `along` on; < 0 without any within `furthest` metres.
template <typename Dry>
float ashore(const std::vector<Vec3>& route, float along, float furthest, const Dry& dry)
{
    const float end = std::min(routeLength(route), along + furthest);
    for (float on = std::min(along, end); !route.empty(); on = std::min(on + 2.0f, end))
    {
        if (dry(routeAt(route, on)))
            return on;
        if (on >= end)
            break;
    }
    return -1.0f;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
