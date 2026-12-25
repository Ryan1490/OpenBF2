// [CHOSEN, not recovered] docs/bot-soldiers.md, "The pose": how a soldier stands with his back to a wall, sits behind a low one and
// leans out past its edge. Our own clips (CoverClips, or those of the mod) for his body, laid over whatever animation runs; his hands
// are put back on whatever he holds, so there is nothing to make for each weapon. The skeleton is also what bullets hit, so the server
// and our clients do the same with it. A client of EA sees none of it: as long as one of them plays, nobody does it.
#ifndef GAME_OBJECTS_GAME_COVERPOSE_H
#define GAME_OBJECTS_GAME_COVERPOSE_H

#include "CoverPoseRules.h"

namespace dice {
namespace anim { class Skeleton; }
namespace hfe {
struct Mat4;
namespace coverpose {

// ---- server: from the AI

void set(int playerId, const Pose& pose);
void forgetPeer(int connectionId);          // the next one with this number knows nothing yet
bool seenByAll();                           // nobody plays who would not see it

// ---- client: from the server, OpenBF2Channel.h

void receive(const void* payload);

// ---- both

bool hasClips();                            // all four of them, ours or those of the mod
void forget(int playerId);                  // he has left: the next one gets this number
void forgetAll();

// ---- the soldier

// Eases what he shows of it. False: nothing, and nothing else is to be called. `down`: he is on a knee.
bool shows(int playerId, bool down);
// Over the bones of a skeleton that is already posed. `mine`: his place in the world, `looks`: where he looks there.
void lay(int playerId, anim::Skeleton& skeleton, const Mat4& mine, const float looks[3]);
// How far he leans now, -1 to his left .. 1 to his right: his eyes go with it.
float leanOf(int playerId);

} // namespace coverpose
} // namespace hfe
} // namespace dice

#endif
