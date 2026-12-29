// [CHOSEN, not recovered] docs/bot-brain.md, "What he throws". Exchanged by the engine and the AI: how what a weapon throws or fires
// flies, as the physics takes it (PointPhysicsNode, ThrownFireComp), and the first thing it meets.

#ifndef AI_AIINTERFACE_BFKNOWLEDGE_PROJECTILEFLIGHT_H
#define AI_AIINTERFACE_BFKNOWLEDGE_PROJECTILEFLIGHT_H

#include "../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {

struct ProjectileFlight
{
    float speed;                // m/s
    float gravityModifier;
    float drag;                 // of its speed, each second
    float life;                 // seconds; what goes off at the first touch goes off then at the latest
    bool bounces;
    float elasticity, friction;
    float builds;               // seconds the second button is held for all that speed; 0: that does nothing
};

struct SurfaceTouch
{
    Vec3 at, normal;
    float elasticity, friction;
    bool water;
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
