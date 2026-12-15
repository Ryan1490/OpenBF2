// [CHOSEN, not recovered] docs/retail-fixes.md: Soldiers wade. Depths are metres of water above the
// soldier's lowest foot point (IPhysicsNode::getUnderWater).

#ifndef GAME_OBJECTS_GAME_WADINGRULES_H
#define GAME_OBJECTS_GAME_WADINGRULES_H

namespace dice {
namespace hfe {
namespace world {
namespace wading {

// The material the physics already reports once when a soldier enters water ("Water_deep").
const int kWaterMaterial = 1;

// Below this depth the ground decides the footstep.
const float kStepDepth = 0.05f;

inline bool stepsInWater(float depth, bool swims)
{
    return !swims && depth > kStepDepth;
}

// 1 up to 0.2 m, then linear down to 1 - slowdown where the soldier starts to float (0.95 m).
inline float speedFactor(float depth, float slowdown)
{
    const float from = 0.2f, to = 0.95f;
    float share = (depth - from) / (to - from);
    if (!(share > 0.0f)) share = 0.0f;
    if (share > 1.0f) share = 1.0f;
    if (!(slowdown > 0.0f)) slowdown = 0.0f;
    if (slowdown > 0.9f) slowdown = 0.9f;
    return 1.0f - slowdown * share;
}

} // namespace wading
} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_GAME_WADINGRULES_H
