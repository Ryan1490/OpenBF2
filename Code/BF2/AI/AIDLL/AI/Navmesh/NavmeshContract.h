// [CHOSEN, not recovered] docs/navmesh.md. What the rest of the AI knows of the navigation mesh made by the engine.

#ifndef AI_AIDLL_AI_NAVMESH_NAVMESHCONTRACT_H
#define AI_AIDLL_AI_NAVMESH_NAVMESHCONTRACT_H

#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {

// Who walks, drives or sails. Each has a mesh of its own, cut to his size.
enum NavmeshBody
{
    BodySoldier,
    BodyJeep,
    BodyArmour,
    BodyTank,
    BodyBoat,
    kNavmeshBodies
};

// How a point of a way is reached from the one before.
enum Crossing
{
    CrossWalk,
    CrossJump,
    CrossFall,
    CrossLadder,
    CrossSwim,
    CrossDoor,
    CrossLift,
    CrossBoard,
    CrossRope,                      // of a grappling hook, upwards; somebody has thrown it during the game, like the next one
    CrossZipline,
    CrossLeap                       // off an edge, by parachute
};

enum Posture
{
    PostureStand,
    PostureCrouch,
    PostureProne,
    PostureEdge                     // upright, along a drop or where his feet slip: there is no other way
};

// What a point is fixed to: the world, or the number of the object that carries it.
const unsigned int kWorldFrame = 0xFFFFFFFFu;

struct WayPoint
{
    Vec3 at;                        // in its frame
    unsigned int frame;
    unsigned char crossing;         // Crossing
    unsigned char posture;          // Posture
    short by;                       // what takes him there: the number of the ladder, -1 for his own feet
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
