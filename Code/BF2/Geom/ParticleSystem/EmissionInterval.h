// [CHOSEN, not recovered] docs/retail-fixes.md, "An emitter of particles comes to an end". No engine: Code/Tests/particle_emission_interval.cpp.
#ifndef GEOM_PARTICLESYSTEM_EMISSIONINTERVAL_H
#define GEOM_PARTICLESYSTEM_EMISSIONINTERVAL_H

#include <cfloat>
#include <cmath>

namespace dice {
namespace hfe {
namespace geom {

// Seconds between two particles of an emitter whose clock says `now`: what the images have, except where the loop over the time that has passed would not get on. The clock is a
// float, and stands still when less than one of its steps is added to it; and an intensity out of all proportion leaves no time between two of them.
// The update of each kind goes on in steps of a hundredth of a second. How many there are is an unsigned number: a time that is no number, or before now, is billions of them, for each
// particle. Nothing is done then.
inline float psmEmissionInterval(double frequency, float now)
{
    const double most = 100000.0;
    const float  interval = static_cast<float>(1.0 / (frequency < most ? frequency : most));
    const float  least = std::nextafter(now, FLT_MAX) - now;
    return interval < least ? least : interval;
}

// docs/retail-fixes.md, "The flash comes after its shot". When the last particle was, for an emitter that has just begun: the first one comes one interval after that. The images say 0. Less than 0 here:
// it goes with a shot, and the first one with it. `before`: its clock before this picture. The others follow as they did, and there are no more of them. What a slow one does is meant so.
const float kWithShot = -1.0f;
inline float psmLastParticle(float last, float before, float interval)
{
    const float most = 0.1f;                            // seconds
    return last < 0.0f ? before - (interval < most ? interval : most) : last;
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_PARTICLESYSTEM_EMISSIONINTERVAL_H
