// [CHOSEN, not recovered] docs/smoke-volume.md. What smoke leaves of the light of the sun and of the sky, for those who draw it: worked out beside the game whenever it has changed.
#ifndef GAME_SMOKE_SMOKELIGHT_H
#define GAME_SMOKE_SMOKELIGHT_H

#include "SmokeVolume.h"

namespace dice {
namespace hfe {
namespace world {
namespace smoke {

const int kLightAcross = kAcross / 2, kLightHigh = kHigh / 2;          // cells twice as wide as those of the smoke, over the same place

// Four bytes to a cell, x first, then height, then z: what gets there of the sun, and of the sky; two of nothing. `toSun` is one metre long; `clear`: metres that one sees into it.
void lightIn(const Cells& cells, const Moment& now, const Vec3& toSun, float clear, std::vector<unsigned char>& texels);

} // namespace smoke
} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_SMOKE_SMOKELIGHT_H
