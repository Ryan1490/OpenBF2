// [CHOSEN, not recovered] docs/widescreen-hud.md, "Mods that lay their HUD out for one screen". A mod can widen its HUD
// beyond the 800 units of the retail one with a factor in its menu shader (Aix_Extended: fAspectComp), which holds the
// shape of the one screen it was made for. This gives the shader the shape of the screen in use, and moves what stands
// beside the 800 units with the edges of the screen. Nothing changes on the screen the HUD was made for.
#ifndef GEOMMISC_MENUREND_HUDSCREENFIT_H
#define GEOMMISC_MENUREND_HUDSCREENFIT_H

#include <cmath>

namespace dice {
namespace hfe {
namespace geom {
namespace screenfit {

const float kRetailShape = 4.0f / 3.0f;
const float kRetailHalf = 400.0f;           // units from the centre to an edge of the retail HUD
const float kMarker = 0.01f;                // the alpha by which AIX's shader knows a marker, which it leaves alone

inline bool& wanted()                       // openbf2.hud.fitScreen
{
    static bool value = true;
    return value;
}

struct Fit
{
    Fit() : madeHalf(kRetailHalf), shownHalf(kRetailHalf) {}

    float madeHalf;                         // units from the centre to the edge of the screen the HUD was made for
    float shownHalf;                        // and of the one in use

    // `factor` is the shader's, `shape` the width of the screen over its height.
    void set(float factor, float shape)
    {
        madeHalf = factor > 0.1f && factor < 10.0f ? kRetailHalf / factor : kRetailHalf;
        shownHalf = shape > 0.1f && shape < 20.0f ? kRetailHalf * shape / kRetailShape : madeHalf;
    }
    float factor() const { return kRetailHalf / shownHalf; }
    bool  idle() const { return std::fabs(shownHalf - madeHalf) < 0.5f; }

    // A quad that reaches from `low` to `high`, from the centre: whether it covers the screen, and how far it moves if it does not.
    bool  covers(float low, float high) const { return low <= 4.0f - madeHalf && high >= madeHalf - 4.0f; }
    float shift(float low, float high) const
    {
        const float middle = 0.5f * (low + high), away = shownHalf - madeHalf;
        return middle < -kRetailHalf ? -away : middle > kRetailHalf ? away : 0.0f;
    }

    // The new position of a point of such a quad.
    float place(float x, float low, float high) const
    {
        if (covers(low, high))
            return shownHalf > madeHalf ? x * shownHalf / madeHalf : x;     // it still does
        return x + shift(low, high);
    }
};

// Every letter of a text is a quad of its own. The first one of a line says where the others go: a line that reaches over an edge of
// the 800 units would be torn in two there.
struct Line
{
    Line() : picture(0), low(0.0f), high(0.0f), bottom(0.0f), by(0.0f), away(0.0f) {}

    // How far a quad moves that shows a piece of the picture `of`, from `left` to `right` and from `top` to `foot`.
    float shift(const Fit& fit, const void* of, float left, float right, float top, float foot)
    {
        const float kLetter = 40.0f, kSpace = 12.0f;                        // units: no letter is larger, no space wider
        const bool letter = of && right - left < kLetter && foot - top < kLetter;
        if (!letter || of != picture || left < low || left > high + kSpace || std::fabs(foot - bottom) >= kSpace || away != fit.shownHalf - fit.madeHalf)
            by = fit.shift(left, right);
        away = fit.shownHalf - fit.madeHalf;
        picture = letter ? of : 0;
        low = left;
        high = right;
        bottom = foot;
        return by;
    }

private:
    const void* picture;                    // of the letter before
    float low, high, bottom, by, away;
};

// For whoever draws a part of the HUD at another place and size (Menu/Ref2System.cpp, addHudNode): the QuadDrawer answers with its own when it is
// asked for this interface. It is no interface, and only this engine knows it.
const unsigned int kPlainQuery = 0x4F423244u;

struct Plain
{
    float squeeze;                          // what the shader of the mod multiplies all widths with now; 1 when it does not
    bool  on;                               // quads stay where they are put: nothing is moved with the edges of the screen
};

} // namespace screenfit
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOMMISC_MENUREND_HUDSCREENFIT_H
