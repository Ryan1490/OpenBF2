// [CHOSEN, not recovered] docs/bot-soldiers.md, "The pose": how a soldier leans past the edge of a wall, waits with his back
// to it and holds his gun meanwhile. Laid over whatever animation runs, by turning a few bones of the third-person skeleton: no
// clip, nothing to do for each weapon. The skeleton is also what bullets hit, so the server and our clients turn the same bones.
// A client of EA sees none of it: as long as one of them plays, nobody leans.
#ifndef GAME_OBJECTS_GAME_COVERPOSE_H
#define GAME_OBJECTS_GAME_COVERPOSE_H

#include "../../../Math/Mat4.h"

namespace dice {
namespace hfe {
namespace coverpose {

struct Pose
{
    float lean = 0.0f;                      // -1 to his left .. 1 to his right, from the hips up
    float gun = 0.0f;                       // -1 its muzzle at the ground .. 1 up beside his face
    float hips = 0.0f;                      // -1 .. 1: his legs turned that way under him, his back to the wall
};

// ---- server: from the AI

void set(int playerId, const Pose& pose);
void forget(int playerId);                  // he dies, he leaves
void forgetAll();                           // a new map

// ---- client: from the server, OpenBF2Channel.h

void receive(const void* payload);

// ---- the skeleton

// What turns each bone of his for it at this moment of the game, eased from where he was. False: nothing.
struct Turns { Mat4 spine, head, arms, root; };
bool turnsOf(int playerId, float yawDegrees, Turns& turns);

} // namespace coverpose
} // namespace hfe
} // namespace dice

#endif
