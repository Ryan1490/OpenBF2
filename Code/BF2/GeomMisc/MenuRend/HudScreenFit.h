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

    // The new position of a point of a quad that reaches from `low` to `high`, from the centre.
    float place(float x, float low, float high) const
    {
        const float middle = 0.5f * (low + high), away = shownHalf - madeHalf;
        if (low <= 4.0f - madeHalf && high >= madeHalf - 4.0f)
            return away > 0.0f ? x * shownHalf / madeHalf : x;      // covers the screen: it still does
        if (middle < -kRetailHalf)
            return x - away;
        if (middle > kRetailHalf)
            return x + away;
        return x;
    }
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
