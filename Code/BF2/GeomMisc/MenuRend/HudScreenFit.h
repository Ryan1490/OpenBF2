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
    static bool value = false;
    return value;
}

inline float& zone()                        // openbf2.hud.zone: the shape of the screen that the player wants his HUD within, 0 the whole one
{
    static float value = 0.0f;
    return value;
}

struct Fit
{
    Fit() : madeHalf(kRetailHalf), shownHalf(kRetailHalf), readHalf(kRetailHalf) {}

    float madeHalf;                         // units from the centre to the edge of the screen the HUD was made for
    float shownHalf;                        // and of the one in use
    float readHalf;                         // and to where the player wants what stands at an edge

    // `factor` is the shader's, `shape` the width of the screen over its height, `part` how much of that width is for the HUD.
    void set(float factor, float shape, float part = 1.0f)
    {
        madeHalf = factor > 0.1f && factor < 10.0f ? kRetailHalf / factor : kRetailHalf;
        shownHalf = shape > 0.1f && shape < 20.0f ? kRetailHalf * shape / kRetailShape : madeHalf;
        readHalf = part < 1.0f && shownHalf * part > kRetailHalf ? shownHalf * part : part < 1.0f && shownHalf > kRetailHalf ? kRetailHalf : shownHalf;
    }
    float factor() const { return kRetailHalf / shownHalf; }
    bool  idle() const { return std::fabs(shownHalf - madeHalf) < 0.5f && std::fabs(readHalf - madeHalf) < 0.5f; }

    // A quad that reaches from `low` to `high`, from the centre: whether it covers the screen, and how far it moves if it does not.
    bool  covers(float low, float high) const { return low <= 4.0f - madeHalf && high >= madeHalf - 4.0f; }
    float shift(float low, float high) const
    {
        const float middle = 0.5f * (low + high), away = readHalf - madeHalf;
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

// Every letter of a text is a quad of its own, after another one for its shadow. The first one of a line says where the others go: a line
// that reaches over an edge of the 800 units would be torn in two there.
struct Line
{
    Line() : font(0), shadow(0), low(0.0f), high(0.0f), top(0.0f), bottom(0.0f), by(0.0f), away(0.0f) {}

    // How far a quad moves that shows a piece of the picture `of`, from `left` to `right` and from `head` to `foot`.
    float shift(const Fit& fit, const void* of, float left, float right, float head, float foot)
    {
        const float kLetter = 40.0f, kSpace = 12.0f;                        // units: no letter is larger, no space wider
        const bool letter = of && right - left < kLetter && foot - head < kLetter;
        // A text that ends at the right is drawn from its end. A shadow may be of another font, and lies under its letter.
        const bool beside = left <= high + kSpace && right >= low - kSpace;
        const bool known = of == font || of == shadow || (left < high && right > low);
        const float shared = (foot < bottom ? foot : bottom) - (head > top ? head : top);
        const float least = foot - head < bottom - top ? foot - head : bottom - top;
        const bool goesOn = letter && font && beside && known && shared > 0.3f * least && away == fit.readHalf - fit.madeHalf;
        if (!goesOn)
            by = fit.shift(left, right);
        shadow = !goesOn ? 0 : of != font ? font : shadow;
        top = goesOn && top < head ? top : head;
        bottom = goesOn && bottom > foot ? bottom : foot;
        away = fit.readHalf - fit.madeHalf;
        font = letter ? of : 0;
        low = left;
        high = right;
        return by;
    }

private:
    const void* font;                       // the picture of the quad before
    const void* shadow;                     // and the other one of the line
    float low, high;                        // of the quad before
    float top, bottom;                      // of the line so far
    float by, away;
};

// For whoever draws a part of the HUD at another place and size (Menu/Ref2System.cpp, addHudNode): the QuadDrawer answers with its own when it is
// asked for this interface. It is no interface, and only this engine knows it.
const unsigned int kPlainQuery = 0x4F423244u;           // for what is drawn now: of the picture that the card draws into, which can be a screen in the world
const unsigned int kPlainLayoutQuery = 0x4F423245u;     // for what is laid out before anything of this frame is drawn: of the view of the player, whatever was drawn last

struct Plain
{
    float squeeze;                          // what the shader of the mod multiplies all widths with now; 1 when it does not
    bool  on;                               // quads stay where they are put: nothing is moved with the edges of the screen
    const Fit* fit;                         // how they are moved otherwise; 0: not at all
    float zone;                             // openbf2.hud.zone
    float read;                             // units from the centre to where that ends, for a shader with a factor; 0: it has none
    float wide;                             // written by who paints a HUD of 800 units within a zone (Menu/Ref2System.cpp): the screen is so many times wider
};

// Within a zone the 800 units of a HUD without a factor no longer reach over the screen. What covers all of them, alone or as one half of two, still does; what
// is large and stands at their edge goes on to that of the screen; all the rest stays. `low` and `high` are the ends of a quad, `tall` its height.
inline float widened(float x, float low, float high, float tall, float wide)
{
    const float kEdge = 396.0f, kMiddle = 40.0f, kLarge = 200.0f;
    const bool  left = low <= -kEdge, right = high >= kEdge;
    if ((left && right) || (tall >= kLarge && ((left && std::fabs(high) < kMiddle) || (right && std::fabs(low) < kMiddle))))
        return x * wide;
    if (tall >= kLarge && high - low >= kLarge && ((left && x <= -kEdge) || (right && x >= kEdge)))
        return x * wide;
    return x;
}

} // namespace screenfit
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOMMISC_MENUREND_HUDSCREENFIT_H
