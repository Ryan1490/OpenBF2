// [CHOSEN, not recovered] docs/effects.md, "Tracers that shine". A tracer of a mod with tracer.color is a line of light. The game flies the round, thirty steps a second; this keeps what one
// sees of it: from the muzzle, however it was aimed, all the way to where it strikes, even when both are in one step, and beyond when it glances off. Nothing of it counts for anybody.
#ifndef GAME_EFFECTS_TRACERLIGHTS_H
#define GAME_EFFECTS_TRACERLIGHTS_H

#include "../../Math/Vec3.h"

#include <string>

namespace dice {
namespace hfe {
struct TracersAsk;
namespace world { class IObject; }
namespace effects {
struct Tracer;
namespace tracerlights {

#if !DEDICATED
bool drawn();                                           // there is a renderer that draws them
void begins(world::IObject& tracer, world::IObject& weapon, const Tracer& look);     // it has just been launched
void strikes(const world::IObject& tracer, const Vec3& at, const Vec3& normal, const Vec3& way);
void ends(const world::IObject& tracer);                // the game takes it back: it struck, or it has flown long enough
void frame(float seconds);                              // once a picture
void answer(TracersAsk& ask);
// openbf2.effects.tracer: one that nobody has fired, from here to there, metres a second; another one after so many seconds, 0: one alone. What became of it, for the console.
std::string play(const std::string& named, const Vec3& from, const Vec3& to, float speed, float every);
void stop();
void gone();                                            // with the level
#endif

} // namespace tracerlights
} // namespace effects
} // namespace hfe
} // namespace dice

#endif // GAME_EFFECTS_TRACERLIGHTS_H
