#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: rules of a ride, that need nothing from the engine.
// Tested by Code/Tests/bot_brain_rules.cpp.

#include <algorithm>
#include <vector>

#include "BrainRules.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

// ---- the stages of a ride

enum RidePhase
{
    RideGather,                             // the driver is on his way to it
    RideLoad,                               // he waits for those who have a seat
    RideRoll,
    RideUnload,                             // it stands, whoever gets off here gets off
    RidePost,                               // armour that stays where it stands
    RideClear,                              // it gets something out of its way
    RideOver,
    kRidePhases
};

inline const char* ridePhaseName(int phase)
{
    static const char* const names[kRidePhases] = {"gather", "load", "roll", "unload", "post", "clear", "over"};
    return phase >= 0 && phase < kRidePhases ? names[phase] : "?";
}

struct RideFacts
{
    double time = 0.0;
    bool driver = false;                    // somebody is at the wheel
    int awaited = 0;                        // men with a seat who are not in it
    double due = 0.0;                       // when the last of them should be there, by the way he has to walk
    bool coming = false;                    // one of them is under way
    bool close = false;                     // one of them is a few steps from it
    bool pressed = false;                   // it is shot at
    bool hopes = false;                     // he is alone in it, and somebody may still come along
    bool hasStop = false;                   // it is known where it goes
    bool there = false;                     // it stands there
    int leaving = 0;                        // men who are to get off and still sit in it
    bool stays = false;                     // armour: it goes on without them
    bool guard = false;                     // one stays at the gun of a car while the others take the flag
    bool idle = false;                      // and there is nobody left whom he covers
    bool onward = false;                    // it has somewhere else to be by now
    bool clears = false;                    // it goes to what stops the way up, or is at it
    bool lifts = false;                     // it goes to a human who has asked to be picked up
    bool told = false;                      // a human tells it to go
    bool waits = false;                     // his leader has sent him into it, and says next where it goes
};

struct RideRules
{
    float reach = 20.0f;                    // seconds the driver has to get to it
    float wait = 12.0f;                     // seconds he waits for the others, twice that for one who is nearly there
    float stubborn = 4.0f;                  // of these, while nobody is under way
    float lonely = 10.0f;                   // and for nobody in particular, rather than leave alone
    float closing = 4.0f;                   // under fire, for one who is a few steps from it
    float longest = 8.0f;                   // seconds to get off
};

struct RideMind
{
    RidePhase phase = RideGather;
    double since = 0.0;
    double came = 0.0;                      // when one of those who are awaited was last under way
    double calm = 0.0;                      // when it was last not shot at
    const char* why = "";
};

inline void enterPhase(RideMind& mind, RidePhase phase, double time, const char* why)
{
    mind.phase = phase;
    mind.since = mind.came = mind.calm = time;
    mind.why = why;
}

// True when the ride has entered another stage.
inline bool advance(const RideFacts& in, const RideRules& rules, RideMind& mind)
{
    const double lasts = in.time - mind.since;
    if (mind.phase != RideOver && mind.phase != RideGather && mind.phase != RideUnload && !in.driver
        && !(mind.phase == RidePost && in.guard))
    {
        if (lasts < 3.0)
            return false;                   // somebody else takes the wheel
        enterPhase(mind, RideGather, in.time, "nobody at the wheel");
        return true;
    }
    switch (mind.phase)
    {
    case RideGather:
        if (in.driver)
            enterPhase(mind, RideLoad, in.time, "the driver is in");
        else
        {
            if (in.coming)
                mind.came = in.time;
            // As long as he runs he has not given it up.
            if (lasts <= rules.reach || (in.time - mind.came <= 3.0 && lasts <= rules.reach * 2.0f))
                return false;
            enterPhase(mind, RideOver, in.time, "nobody has got to its wheel");
        }
        return true;
    case RideLoad:
        if (in.coming)
            mind.came = in.time;
        if (!in.pressed)
            mind.calm = in.time;
        if (in.waits)
            return false;
        if (in.told)
        {
            enterPhase(mind, RideRoll, in.time, "told to go");
            return true;
        }
        if (!in.awaited && in.hopes && !in.pressed && lasts < rules.lonely)
            return false;
        if (!in.awaited)
            enterPhase(mind, RideRoll, in.time, in.hopes ? "nobody comes along" : "everyone is in");
        else if (in.pressed && in.close && in.time - mind.calm < rules.closing)
            return false;
        else if (in.pressed)
            enterPhase(mind, RideRoll, in.time, "it is shot at");
        else if (lasts > (in.time < in.due ? 2.0f : 1.0f) * rules.wait)
            enterPhase(mind, RideRoll, in.time, "has waited long enough");
        else if (in.time - mind.came > rules.stubborn)
            enterPhase(mind, RideRoll, in.time, "nobody is under way");
        else
            return false;
        return true;
    case RideRoll:
        if (!in.hasStop || !in.there)
            return false;
        enterPhase(mind, in.clears ? RideClear : in.lifts ? RideLoad : RideUnload, in.time, in.lifts ? "somebody wants a lift" : "it is there");
        return true;
    case RideClear:
        if (in.clears)
            return false;
        enterPhase(mind, RideLoad, in.time, "goes on");
        return true;
    case RideUnload:
        if (in.leaving && lasts < rules.longest)
            return false;
        enterPhase(mind, (in.stays && in.driver) || in.guard ? RidePost : RideOver, in.time,
                   in.leaving ? "somebody does not get off" : in.guard ? "one covers them from its gun" : in.stays ? "it stays"
                                                                                                                 : "everyone is off");
        return true;
    case RidePost:
        if (in.guard && in.idle)
        {
            enterPhase(mind, RideUnload, in.time, "nobody left to cover");
            return true;
        }
        if (!in.guard && !in.stays && lasts > 3.0)
        {
            enterPhase(mind, RideUnload, in.time, "nobody at its gun");     // he has not got over to it from the wheel
            return true;
        }
        if (!in.onward)
            return false;
        enterPhase(mind, in.driver ? RideLoad : RideGather, in.time, "it goes on");
        return true;
    default:
        return false;
    }
}

// ---- when it has taken too much

// The share of a vehicle's health below which he gets out (a rule of the workshop, 21 December 2026): the line of his seat in the
// mod's files, else that of the driver's, 0 for never; without either the original's, for the one at the wheel and for the others.
// `nerve`: a little earlier or later than the next man, so that they do not all jump at once.
inline float getsOutBelow(float seat, float wheel, bool atWheel, float original, float nerve)
{
    const float line = seat >= 0.0f ? seat : wheel;
    if (line < 0.0f)
        return atWheel ? original * 0.3f : original;
    return line > 0.0f ? std::max(0.01f, std::min(line, 0.9f) + nerve) : 0.0f;
}

const float kNerves = 0.04f;                // the most that comes to

// And above which he takes that seat, or he would be out again at once.
inline float getsInAbove(float seat, float wheel, float original)
{
    return std::max(original + 0.1f, std::min(seat >= 0.0f ? seat : wheel, 0.9f) + kNerves + 0.05f);
}

// ---- what stands in its way

// How it gets something out of a passage (a rule of the workshop, 21 December 2026): a man gets in and moves what is whole and
// empty; a lighter wreck is pushed, until that has been in vain for some seconds; any other is shot to pieces, not with friends in
// reach of the blast; without a cannon it leaves the place to one who has it.
enum ClearWay
{
    ClearNone,
    ClearMoves,
    ClearPushes,
    ClearShoots,
    ClearWaits,                             // to shoot
    ClearYields
};

inline const char* clearWayName(int way)
{
    static const char* const names[] = {"nothing", "somebody moves it", "pushes it", "shoots it", "waits to shoot it", "leaves it to a cannon"};
    return way >= 0 && way <= ClearYields ? names[way] : "?";
}

struct ClearFacts
{
    bool wreck = true;                      // else it is whole, and nobody sits in it
    bool ours = true;                       // and one of ours may get in
    float mass = 0.0f, own = 0.0f;          // kilograms: what stands there, and what wants through
    bool cannon = false;                    // its gun breaks a wreck
    bool friends = false;                   // somebody of its side is in reach of the blast
    float vain = 0.0f;                      // seconds it has pushed, and it has not moved
};

inline ClearWay clearsBy(const ClearFacts& in, float patience = 4.0f)
{
    if (!in.wreck && in.ours)
        return ClearMoves;
    if (in.mass < in.own && in.vain < patience)
        return ClearPushes;
    if (!in.cannon || !in.wreck)            // nothing that is whole is shot at: it may be a human's
        return ClearYields;
    return in.friends ? ClearWaits : ClearShoots;
}

// Metres the way through it saves, a metre on foot being worth `walks` on wheels. `rest`: of the way there is, < 0 for none.
inline float savesBy(float rest, float onFoot, float through, float onFootThen, float walks = 2.5f)
{
    return (rest < 0.0f ? 1000.0f : rest) + onFoot * walks - through - onFootThen * walks;
}

// ---- what it goes for

// Orders come thick and fast, and whoever turns round for each gets nowhere. The one he is on stays until another has stood for
// `settles` seconds; it goes at once when it is done or lost (`stands` false), or when there was none. True: take the other.
struct Purposeful
{
    int kept = -1, other = -1;
    double otherSince = 0.0;
};

inline bool turnsTo(Purposeful& mind, int wanted, bool stands, double time, double settles)
{
    if (wanted == mind.kept)
    {
        mind.other = -1;
        return false;
    }
    if (mind.kept >= 0 && wanted >= 0 && stands)
    {
        if (mind.other != wanted)
        {
            mind.other = wanted;
            mind.otherSince = time;
        }
        if (time - mind.otherSince < settles)
            return false;
    }
    mind.kept = wanted;
    mind.other = -1;
    return true;
}

// ---- where they come back to life

struct SpawnFacts
{
    float away = 0.0f;                      // metres to what the squad is on
    int mates = 0;                          // of his squad who are there, or come to life there too
    int seats = 0;                          // of vehicles that nobody uses there
    bool hot = false;                       // an enemy is there
};

// Seconds until he is of use, and what the others are worth to him: the lowest is the best.
inline float spawnCost(const SpawnFacts& in)
{
    const float walk = in.away / 3.6f, ride = 14.0f + in.away / 9.0f;
    const float mates = static_cast<float>(in.mates < 3 ? in.mates : 3);
    return (in.seats > 0 && ride < walk ? ride : walk) - 14.0f * mates + (in.hot ? 25.0f : 0.0f);
}

// ---- worth it

// Seconds a man gains who walks `to` metres to it, rides `ride` and walks the last `after`, instead of walking `all`.
inline float rideGain(float all, float to, float ride, float after)
{
    const float walks = 3.6f, drives = 9.0f, gets = 6.0f;       // metres a second; seconds to get in, off, and under way
    return (all - to - after) / walks - ride / drives - gets;
}

// ---- seats

struct SeatOffer
{
    bool wheel = false;
    float gun = 0.0f;                       // what its weapons are worth, 0 = a seat
    float arc = 0.0f;                       // radians they turn through, 0 = all round
};

// Who stays in armour that covers the others: at the wheel or in a turret. A firing port looks out on one side only, and a man on
// foot takes a flag.
inline bool keepsSeat(const SeatOffer& offer) { return offer.wheel || (offer.gun > 0.0f && !(offer.arc > 0.0f && offer.arc < 2.0f)); }

// The order in which seats are filled: the wheel, the guns, the rest. Ranks of `seats`.
inline std::vector<int> seatOrder(const std::vector<SeatOffer>& seats)
{
    std::vector<int> order;
    for (std::size_t i = 0; i < seats.size(); ++i)
        order.push_back(static_cast<int>(i));
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        if (seats[a].wheel != seats[b].wheel)
            return seats[a].wheel;
        return seats[a].gun > seats[b].gun;
    });
    return order;
}

// ---- where it stops

// Metres along its way where it stops: `before` metres from the end, or the nearest place to that where `fits`, rather
// further back (`back` metres at most) than further on, never behind `from`. < 0 when there is none.
template <typename Fits>
float stopAlong(float length, float before, float from, float back, const Fits& fits)
{
    const float step = 4.0f, on = 24.0f;
    const float wanted = std::max(from, length - before);
    for (float off = 0.0f; off <= back && wanted - off >= from; off += step)
        if (fits(wanted - off))
            return wanted - off;
    for (float off = step; off <= on && wanted + off <= length; off += step)
        if (fits(wanted + off))
            return wanted + off;
    return -1.0f;
}

// ---- what is caught somewhere

const double kFrees = 5.0;                  // seconds that one try lasts
const int kMostFrees = 4;                   // tries before it is given up

// The keys of one try, `since` seconds after it began: back the way it came; back, to one side and to the other; to and fro. `ahead`: it was
// going forward when it was caught.
inline void freeKeys(int tries, double since, bool ahead, float& throttle, float& turn)
{
    throttle = turn = 0.0f;
    if (since < 0.0 || since > kFrees)
        return;
    const float back = ahead ? -1.0f : 1.0f;
    throttle = back;
    if (tries == 2)
        turn = since < 0.5 * kFrees ? 1.0f : -1.0f;
    else if (tries > 2)
    {
        throttle = static_cast<int>(since / 1.25) % 2 ? -back : back;
        turn = (tries % 2 ? 1.0f : -1.0f) * (since < 0.5 * kFrees ? 1.0f : -1.0f);
    }
}

// The last place of its trail that is so far from where it is caught, the first one if none is; -1 without a trail.
inline int backAlong(const std::vector<Vec3>& trail, const Vec3& caught, float metres)
{
    for (std::size_t i = trail.size(); i-- > 0;)
    {
        const float x = trail[i].x - caught.x, z = trail[i].z - caught.z;
        if (x * x + z * z >= metres * metres)
            return static_cast<int>(i);
    }
    return trail.empty() ? -1 : 0;
}

// Beside its way: metres to the right (left: negative) it stands, so that the widest of the others gets past. `left` and `right`:
// how far its middle can go to each side; `half`: its own half width; `keep`: what its mesh keeps off every wall; `lane`: what
// the others need; `room`: metres from wall to wall below which it is a passage. False where it would stop the way up.
inline bool besideWay(float left, float right, float half, float keep, float lane, float room, float most, float& aside)
{
    if (left + right + 2.0f * keep < std::max(room, 2.0f * half + lane))
        return false;
    aside = right >= 1.0f || right >= left ? std::min(right, most) : -std::min(left, most);
    // The lane left free is on the side it does not stand at.
    const float free = (aside >= 0.0f ? left + aside : right - aside) + keep - half;
    return free >= lane;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
