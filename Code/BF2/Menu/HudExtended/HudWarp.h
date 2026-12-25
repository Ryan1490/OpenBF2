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

// The first eleven are made of quads alone: they are the same in Direct3D 9 and 11/12, and cost nothing at 0. The last two are of a part as a whole (HudParts.cpp, Stage).
enum class Warp { Glitch, Scan, Ghost, Curve, Blur, Blocks, Lost, Roll, Split, Grey, Lines, Snow, Freeze, Count };
bool warpNamed(const std::string& name, Warp& out);
std::string warpNames();                                // all of them, for whoever has written another

struct Warps
{
    double strong[static_cast<int>(Warp::Count)] = {};      // 0 to 1
    double now = 0.0;                                       // seconds
    float  half = 400.0f;                                   // units from the middle of the screen to its edge
    float  top = -300.0f, foot = 300.0f;                    // of the picture that rolls

    bool   any() const;
    // Draws the quad as often as it takes. `pieces`: it can be cut into pieces of its picture (a letter cannot).
    void   draw(const meme::Quad& quad, bool pieces, const std::function<void(meme::Quad&)>& onto) const;
};

double chance(int a, int b);                            // 0 to 1, the same for the same two numbers
// White dots and dashes over this place, others thirty times in a second. For the white picture (HudExtended.h, white).
void   snow(double strong, double now, const meme::Rect& place, const std::function<void(meme::Quad&)>& onto);
// Nothing but noise, where a picture has no signal at all: rows of other greys thirty times in a second, and the dots over them. It covers the place.
void   noSignal(double now, const meme::Rect& place, const std::function<void(meme::Quad&)>& onto);
// Only what lies within these four. False: nothing of it does. `clip` holds the new clip for as long as the quad is in use.
bool   cutTo(meme::Quad& quad, meme::Rect& clip, float left, float top, float right, float foot);
// The place of a quad, upright, with its clip.
void   placeOf(const meme::Quad& quad, float& left, float& top, float& right, float& foot);
// A part of a quad, in shares of it from its left top, with that part of its picture and of its colours.
void   pieceOfQuad(meme::Quad& part, const meme::Quad& whole, float left, float top, float right, float foot);

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif
#endif // MENU_HUDEXTENDED_HUDWARP_H
