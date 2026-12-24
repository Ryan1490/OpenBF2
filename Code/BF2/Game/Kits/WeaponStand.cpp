// [CHOSEN, not recovered] See WeaponStand.h.
#include "WeaponStand.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {
namespace kits {

namespace {

const float kWhole = 1.0f;                      // metres: this long, it fills the region
const float kTrue = 0.7f;                       // how far the sizes are the true ones: 0: all alike, 1: as in the world

} // anonymous namespace

void standing(const Bounds& bounds, const Region& region, const Turned& turned, float half, float aspect, float (&rows)[12])
{
    const float turn = turned.turn * 0.0174532925f, tilt = turned.tilt * 0.0174532925f;
    const float ct = std::cos(turn), st = std::sin(turn), cp = std::cos(tilt), sp = std::sin(tilt);
    // Its nose to the right and its right side to him; then turned about what is up, then tilted towards him.
    const float axes[3][3] = { { -st, 0.0f, -ct }, { 0.0f, 1.0f, 0.0f }, { ct, 0.0f, -st } };
    for (int i = 0; i < 3; ++i)
    {
        rows[3 * i] = axes[i][0];
        rows[3 * i + 1] = axes[i][1] * cp - axes[i][2] * sp;
        rows[3 * i + 2] = axes[i][1] * sp + axes[i][2] * cp;
    }
    // A ball about its middle would leave a long weapon small: as wide and as high as it is when it lies on its side, and no nearer than it is deep.
    float size[3], middle[3];
    for (int i = 0; i < 3; ++i)
    {
        size[i] = std::max(0.02f, bounds.most[i] - bounds.least[i]);
        middle[i] = 0.5f * (bounds.most[i] + bounds.least[i]);
    }
    const float length = 0.5f * size[2], height = 0.5f * size[1];
    const float wide = std::max(0.05f, region.width) * aspect * half, high = std::max(0.05f, region.height) * half;
    const float larger = std::max(0.4f, std::min(5.0f, turned.larger));
    const float fills = std::max(length / wide, height / high), whole = 0.5f * kWhole / wide;       // the distances from which it, and a thing of a metre, fill it
    const float from = fills < whole ? fills * std::pow(whole / fills, kTrue) : fills;
    const float away = std::max(1.12f * from / larger, 0.05f) + 0.5f * length * std::fabs(st) + 0.5f * size[0];
    const float at[3] = { (2.0f * region.left + region.width - 1.0f) * aspect * half * away, (1.0f - 2.0f * region.top - region.height) * half * away, away };
    for (int k = 0; k < 3; ++k)
        rows[9 + k] = at[k] - middle[0] * rows[k] - middle[1] * rows[3 + k] - middle[2] * rows[6 + k];
}

} // namespace kits
} // namespace hfe
} // namespace dice
