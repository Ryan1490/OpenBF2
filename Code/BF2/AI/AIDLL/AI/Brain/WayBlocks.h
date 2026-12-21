#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: what stands in a passage and stops the way up, a wreck or a vehicle nobody uses.
//
// Nothing here acts. What stands still is looked at once, when the mesh goes round it: a passage is where the ground beside it
// falls into parts, and no short way leads from one to the other.

#include <string>
#include <vector>

#include "BrainContracts.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

struct WayBlock
{
    unsigned int object = 0;
    std::string name;
    bool wreck = false;                     // else it is whole, and nobody sits in it
    float mass = 0.0f;                      // kilograms
    Vec3 at = {0.0f, 0.0f, 0.0f};           // its middle
    float half = 1.0f, reach = 2.0f;        // metres from there to its sides and to its ends
    double since = 0.0;                     // when it was found out
    int bodies = 0;                         // a bit to each body of the mesh that does not get by
    Vec3 sides[2] = {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};       // the ground on either side of it
};

void lookForBlocks(double time);            // twice a second or so
void forgetBlocks();
const std::vector<WayBlock>& wayBlocks();
const WayBlock* wayBlock(unsigned int object);
// Where something that stood in a passage stands now; false when it is gone.
bool standsNow(unsigned int object, Vec3& at);

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
