// [CHOSEN, not recovered] docs/effects.md, "Tracers that shine". Tracers that the game says are lines of light (RendMisc/TracerViews.h), drawn after what adds its light to the picture, as
// their meshes would be.
#ifndef BF2_RENDDX9_TRACERLIGHTS_H
#define BF2_RENDDX9_TRACERLIGHTS_H

#include "../RendMisc/TracerViews.h"

namespace dice {
namespace hfe {
namespace dx9rend {
namespace tracerlights {

void ask();                             // once a picture, before the lamps are gathered: some light what they fly past
const TracersAsk& now();
void draw();
void releaseDeviceObjects();

} // namespace tracerlights
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_RENDDX9_TRACERLIGHTS_H
