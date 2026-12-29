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

// Whether he has orders, or a ride that will give him some, and a mesh of his vehicle's size. Asked once for each plan, and a plan lasts as long as
// its target: orders that come later are looked for by the plan itself.
bool leadsWheels(Bot* bot, Information* target);
// `reach`: metres his gun carries. Never ends by itself.
BAPStatement* driveAsTold(Bot* bot, unsigned int target, float reach, int patternId);
// He has stood for a while before somebody whom he sees, and not one of his weapons has gone off: they do not reach him from there. Or at his
// post, with a target that something hides from him.
bool aimsInVain(Bot* bot);
const char* drivesHow(Bot* bot);            // for the logs; empty when the shipped plan decides

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
