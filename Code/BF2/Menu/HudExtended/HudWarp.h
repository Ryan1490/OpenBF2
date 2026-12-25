// [CHOSEN, not recovered] docs/hud-extended.md. What hudBuilder.setLayerNodeEffect does to all that is drawn in a part: a disturbed picture, an old screen, a ghost, a
// blur. Each quad is cut, moved and drawn again instead of going through a shader: it is the same with Direct3D 9 and with DirectX 12, and costs nothing while its
// strength is 0. No engine here but the quad: Code/Tests/hud_warp.cpp.
#ifndef MENU_HUDEXTENDED_HUDWARP_H
#define MENU_HUDEXTENDED_HUDWARP_H
#include "../../Core/BuildConfig.h"
#if !DEDICATED

#include "HudQuad.h"

#include <functional>
#include <string>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

enum class Warp { Glitch, Scan, Ghost, Curve, Blur, Count };
bool warpNamed(const std::string& name, Warp& out);
std::string warpNames();                                // all of them, for whoever has written another

struct Warps
{
    double strong[static_cast<int>(Warp::Count)] = {};      // 0 to 1
    double now = 0.0;                                       // seconds
    float  half = 400.0f;                                   // units from the middle of the screen to its edge

    bool   any() const;
    // Draws the quad as often as it takes. `pieces`: it can be cut into pieces of its picture (a letter cannot).
    void   draw(const meme::Quad& quad, bool pieces, const std::function<void(meme::Quad&)>& onto) const;
};

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif
#endif // MENU_HUDEXTENDED_HUDWARP_H
