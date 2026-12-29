// [CHOSEN, not recovered] docs/effects.md, "Rounds" and "Marks". What a round of a mod takes along and leaves behind: tracer.effect, tracer.visibleFrom, tracer.burn, tracer.ricochet, and
// fx.mark of an effect. A tracer with tracer.color: TracerLights.h. It is only seen: where a round flies and what it does is the server's.
#ifndef GAME_EFFECTS_EFFECTROUNDS_H
#define GAME_EFFECTS_EFFECTROUNDS_H

#include "../../Math/Vec3.h"

#include <string>

namespace dice {
namespace hfe {
struct Plane3;
namespace world { class EffectBundle; class IObject; class IObjectTemplate; }
namespace effects {

struct Tracer;

// Whether this round has a tracer by our lines alone, without tracerTemplate.
bool hasTracer(const world::IObjectTemplate* round);

#if !DEDICATED
void traced(world::IObject& tracer, world::IObject& weapon);                                    // it has just left the muzzle
void landed(const world::IObject& round);               // its flight is over. The game keeps it for another shot: it is as it was
void struck(const world::IObject& tracer, const world::IObject* what, const Vec3& at, const Vec3& normal, const Vec3& way);        // the round that it shows, there
void leaves(world::EffectBundle& effect);               // it begins now: fx.mark
// The ground, the roof or the road under an effect that begins now, for what of it bounces. False: the mod has no lines of ours, or nothing is there.
bool shinesOf(const std::string& named, Tracer& all);                // the lines tracer. of a round, as large as its tracerSizeModifier says, or of a tracerTemplate. False: it does not shine
float partOfWay(world::EffectBundle& effect, const float* offset);   // fx.walls: of the way to one of its parts, 1 where nothing is between the two
bool floorUnder(world::EffectBundle& effect, Plane3& floor);
void rounds(float seconds);                             // once for each picture
// The share of `way` before the first thing on it, 1: nothing is there. `its`: what carries that does not count. `hit`: 0 when it is the ground.
float freeWay(const Vec3& from, const Vec3& way, const world::IObject* its, world::IObject** hit = 0, Vec3* faces = 0);
void roundsGone();
#endif

} // namespace effects
} // namespace hfe
} // namespace dice

#endif // GAME_EFFECTS_EFFECTROUNDS_H
