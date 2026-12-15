// [CHOSEN, not recovered] docs/retail-fixes.md: Bots keep out of the water.

#ifndef AI_AIDLL_AI_AIBOTBEHAVIOUR_WATERRULES_H
#define AI_AIDLL_AI_AIBOTBEHAVIOUR_WATERRULES_H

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

} // namespace water
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIBOTBEHAVIOUR_WATERRULES_H
