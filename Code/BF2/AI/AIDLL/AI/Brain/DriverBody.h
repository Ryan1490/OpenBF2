#pragma once
// [CHOSEN, not recovered] docs/navmesh.md: where a driver goes while his gun has a target. The shipped plan turns him towards every
// target in turn, every few seconds. One who has been sent somewhere goes on there, and stops only to shoot it out with a vehicle.

namespace dice {
namespace hfe {
namespace ai {

class BAPStatement;
class Bot;
class Information;

namespace brain {

// Whether he has orders, and a way there over the mesh of his vehicle's size.
bool leadsWheels(Bot* bot, Information* target);
// `reach`: metres his gun carries. Never ends by itself.
BAPStatement* driveAsTold(Bot* bot, unsigned int target, float reach, int patternId);
const char* drivesHow(Bot* bot);            // for the logs; empty when the shipped plan decides

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
