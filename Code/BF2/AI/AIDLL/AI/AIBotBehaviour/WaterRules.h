// [CHOSEN, not recovered] docs/retail-fixes.md: Bots keep out of the water.

#ifndef AI_AIDLL_AI_AIBOTBEHAVIOUR_WATERRULES_H
#define AI_AIDLL_AI_AIBOTBEHAVIOUR_WATERRULES_H

#include <cmath>
#include <map>

namespace dice {
namespace hfe {
namespace ai {
namespace water {

// A soldier floats from 0.99 m of water.
const float kSwimDepth = 1.1f;
// A hull this far below the surface is sinking, not floating.
const float kSunkDepth = 1.5f;
// How far a swimming bot looks for a vehicle; retail looks 75 m around every bot.
const float kSearchRadius = 120.0f;
// A bot that left a stuck vehicle in the water does not swim back to it for this long.
const double kStrandedTime = 30.0;

// Whether leaving a vehicle here means swimming, while the vehicle is still worth sitting in.
// `level` and `ground` are the heights of the water and of the ground, `hull` the vehicle's height.
inline bool stayAboard(float level, float ground, float hull, float health, float bailHealth)
{
    return level - ground > kSwimDepth && hull > level - kSunkDepth && health > bailHealth;
}

// What a vehicle is worth to a swimming bot compared to one on land. Nothing extra for a vehicle
// farther away than the bot's goal (swimming there would be longer than going on), or for one that
// drives off. Squared distances; a negative goal distance means no goal.
inline float swimmerFactor(float vehicleSq, float goalSq, float vehicleSpeed)
{
    if (goalSq >= 0.0f && vehicleSq > goalSq)
        return 1.0f;
    if (vehicleSpeed > 3.0f && vehicleSq > 30.0f * 30.0f)
        return 1.0f;
    return 50.0f;
}

// ---- docs/retail-fixes.md: Bots use boats to cross water.

// A boat is worth boarding for this much deep water on the way, and at least a third of the way.
const float kCrossingMetres = 80.0f;
// What a boat is worth to a bot on foot that has to cross, compared to another vehicle.
const float kCrossingFactor = 5.0f;
// How long a bot that just boarded stays in a boat that touches the ground: the driver may wait 30 s
// for passengers (DepartureRules.h).
const double kDepartureTime = 45.0;
// A bot does not board the boat it left again for this long, nor any other boat after a crossing.
const double kLandedTime = 120.0;
// A boat that carried a bot this far has taken it somewhere.
const float kLandedMetres = 100.0f;
// On an islet any water a bot cannot walk through is worth a boat.
const float kCutMetres = 20.0f;
// A boat that moved less than kIdleMetres for this long takes nobody farther.
const double kIdleTime = 60.0;
const float kIdleMetres = 15.0f;
// How long a bot on an islet keeps off the boat it just left.
const double kBackTime = 15.0;

struct Crossing
{
    Crossing() : whole(0.0f), deep(0.0f), cut(false) {}
    float whole;            // metres to the goal
    float deep;             // metres of them too deep to walk
    bool cut;               // the navigation mesh says that nobody walks there
    bool needed() const
    {
        return (cut && deep >= kCutMetres) || (deep >= kCrossingMetres && deep * 3.0f >= whole);
    }
};

// `depth(x, z)` is the depth of the water there, negative on land.
template<class Depth>
Crossing measureCrossing(float x, float z, float goalX, float goalZ, Depth depth)
{
    Crossing crossing;
    const float dx = goalX - x, dz = goalZ - z;
    crossing.whole = std::sqrt(dx * dx + dz * dz);
    if (!(crossing.whole >= kCutMetres) || crossing.whole > 20000.0f)
        return crossing;
    int steps = static_cast<int>(crossing.whole / 10.0f);
    if (steps > 200)
        steps = 200;
    for (int i = 0; i < steps; ++i)
    {
        const float part = (i + 0.5f) / steps;
        if (depth(x + dx * part, z + dz * part) > kSwimDepth)
            crossing.deep += crossing.whole / steps;
    }
    return crossing;
}

// Whether a bot stays in a boat that touches the ground. On the way to a goal it cannot walk to, as
// long as the boat gets anywhere; otherwise only right after it boarded.
inline bool staysForCrossing(const Crossing& ahead, double aboardFor, double idleFor)
{
    return ahead.needed() && (ahead.cut ? idleFor < kIdleTime : aboardFor < kDepartureTime);
}

// What one bot did with boats. Game time starts again with each map, so times ahead of the clock by
// more than they were set for are old.
struct BoatMemory
{
    BoatMemory() : aboard(0xFFFFFFFFu), since(0.0), fromX(0.0f), fromZ(0.0f), stillSince(0.0), stillX(0.0f),
                   stillZ(0.0f), landed(0.0) {}
    unsigned int aboard;
    double since;
    float fromX, fromZ;                     // where it boarded
    double stillSince;
    float stillX, stillZ;                   // where the boat has been since then
    double landed;                          // until when it takes no boat at all
    std::map<unsigned int, double> left;    // the boats it left, by object, and until when it does not go back

    // Seconds the bot has been in this boat, which is at x, z.
    double sit(unsigned int boat, double now, float x, float z)
    {
        if (aboard != boat || now < since)
        {
            aboard = boat;
            since = now;
            fromX = stillX = x;
            fromZ = stillZ = z;
            stillSince = now;
        }
        const float dx = x - stillX, dz = z - stillZ;
        if (dx * dx + dz * dz >= kIdleMetres * kIdleMetres)
        {
            stillX = x;
            stillZ = z;
            stillSince = now;
        }
        return now - since;
    }
    // Seconds the boat has been in one place.
    double idle(double now) const { return now - stillSince; }
    void walk() { aboard = 0xFFFFFFFFu; }
    void leave(unsigned int boat, double now, float x, float z)
    {
        left[boat] = now + kLandedTime;
        const float dx = x - fromX, dz = z - fromZ;
        if (aboard == boat && dx * dx + dz * dz >= kLandedMetres * kLandedMetres)
            landed = now + kLandedTime;
        walk();
    }
    bool justLeft(unsigned int boat, double now, bool cut = false) const
    {
        const std::map<unsigned int, double>::const_iterator it = left.find(boat);
        return it != left.end() && holds(it->second, now)
               && (!cut || it->second - now > kLandedTime - kBackTime);
    }
    // It crossed and is ashore.
    bool justLanded(double now) const { return holds(landed, now); }

private:
    static bool holds(double until, double now) { return now < until && until - now <= kLandedTime; }
};

} // namespace water
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIBOTBEHAVIOUR_WATERRULES_H
