// [CHOSEN, not recovered] docs/widescreen-hud.md: where the pieces of a HUD that was laid out for one shape of screen go on
// another. cl /EHsc /std:c++14 Code\Tests\hud_screen_fit.cpp && hud_screen_fit.exe
#include "../BF2/GeomMisc/MenuRend/HudScreenFit.h"

#include <cstdio>

namespace {

int g_failures = 0;

void check(bool ok, const char* what)
{
    if (!ok)
    {
        ++g_failures;
        std::printf("FAILED: %s\n", what);
    }
}

// AIX's HUD: made for 3440x1440, whose edges are 716.7 units from the centre.
void theHud()
{
    dice::hfe::geom::screenfit::Fit fit;
    const float factor = (4.0f / 3.0f) / (3440.0f / 1440.0f);
    fit.set(factor, 3440.0f / 1440.0f);
    check(fit.idle() && std::fabs(fit.factor() - factor) < 1.0e-5f, "the screen a HUD was made for changes nothing");
    fit.set(factor, 16.0f / 9.0f);
    check(std::fabs(fit.factor() - 0.75f) < 1.0e-5f, "the factor of 16:9");
    check(std::fabs(fit.place(-716.67f, -716.67f, -500.0f) + 533.33f) < 0.1f, "the left edge stays the left edge");
    check(std::fabs(fit.place(716.67f, 500.0f, 716.67f) - 533.33f) < 0.1f, "and the right one the right one");
    check(fit.place(-500.0f, -716.67f, -500.0f) - fit.place(-716.67f, -716.67f, -500.0f) > 216.6f, "the width stays");
    check(fit.place(120.0f, 100.0f, 200.0f) == 120.0f, "the middle does not move");
    check(fit.place(-717.0f, -717.0f, 717.0f) == -717.0f, "what covers the screen still does on a narrower one");
    fit.set(factor, 32.0f / 9.0f);
    check(fit.place(-717.0f, -717.0f, 717.0f) < -1066.0f, "and on a wider one");
}

// The player wants his HUD nearer to the middle: openbf2.hud.zone.
void theZone()
{
    namespace screenfit = dice::hfe::geom::screenfit;
    screenfit::Fit fit;
    const float shape = 3440.0f / 1440.0f, factor = (4.0f / 3.0f) / shape;
    fit.set(factor, shape, (16.0f / 9.0f) / shape);
    check(!fit.idle() && std::fabs(fit.readHalf - 533.33f) < 0.1f, "what stands at the edge of 21:9 goes to that of 16:9");
    check(std::fabs(fit.factor() - factor) < 1.0e-5f, "a unit stays as wide as it was");
    check(std::fabs(fit.place(716.67f, 500.0f, 716.67f) - 533.33f) < 0.1f, "the right edge is that of the zone");
    check(std::fabs(fit.place(-716.67f, -716.67f, 716.67f) + 716.67f) < 0.1f, "what covers the screen still does");
    check(fit.place(120.0f, 100.0f, 200.0f) == 120.0f, "the middle does not move");
    fit.set(factor, shape, 0.2f);
    check(fit.readHalf == 400.0f, "never within the 800 units");
    fit.set(factor, 0.0f, (16.0f / 9.0f) / shape);
    check(fit.shownHalf == fit.madeHalf && fit.readHalf < fit.madeHalf, "also with the factor of the mod itself");
    fit.set(0.0f, 0.0f, 1.0f);
    check(fit.idle(), "without a factor nothing moves");

    // A HUD of 800 units within a zone of 4:3 on 21:9: the screen is 1.79 times as wide.
    const float wide = shape / (4.0f / 3.0f);
    using screenfit::widened;
    check(widened(-400, -400, 400, 600, wide) < -716.0f && widened(400, -400, 400, 600, wide) > 716.0f, "a picture for the whole screen covers it");
    check(widened(-400, -400, 400, 40, wide) < -716.0f, "and so does a bar over all of its width");
    check(widened(-400, -400, 0, 300, wide) < -716.0f && widened(0, -400, 0, 300, wide) == 0.0f, "one half of a sight as well");
    check(widened(400, 0, 400, 300, wide) > 716.0f && widened(0, 0, 400, 300, wide) == 0.0f, "and the other");
    check(widened(-400, -400, -150, 300, wide) < -716.0f && widened(-150, -400, -150, 300, wide) == -150.0f, "a large panel at the edge goes on to that of the screen");
    check(widened(-400, -400, -380, 20, wide) == -400.0f && widened(-300, -300, -100, 300, wide) == -300.0f, "all the rest stays");
}

// Whether a line of forty letters moves by `away` in one piece, drawn as Menu/Bf2Style.cpp does it: every letter after its shadow, which lies
// a unit beside it and may be of another font. A text that ends at the right (`step` -1) is drawn from its end.
bool inOnePiece(const dice::hfe::geom::screenfit::Fit& fit, const void* font, const void* shadow, float x, float step, float away)
{
    dice::hfe::geom::screenfit::Line line;
    bool together = true;
    for (int letter = 0; letter < 40; ++letter)
    {
        const float width = letter % 3 ? 7.0f : 4.0f, left = step > 0.0f ? x : x - width;
        const float top = letter % 7 == 3 ? 100.0f : 103.0f, foot = letter % 7 == 3 ? 104.0f : letter % 5 ? 110.0f : 112.0f;   // 'J', '\'', 'g'
        together &= std::fabs(line.shift(fit, shadow, left + 1.0f, left + width + 1.0f, top + 1.0f, foot + 1.0f) - away) < 0.1f;
        together &= std::fabs(line.shift(fit, font, left, left + width, top, foot) - away) < 0.1f;
        x += step * (width + (letter % 6 == 5 ? 6.0f : 1.0f));
    }
    return together;
}

// The same with what comes between the letters of the fonts of the mods. 0: a space as nothing, 1: a space as a dot above the letters, 2: after a word
// something else of the HUD altogether, 3: a panel behind the words, one dot of the picture of the letters.
bool inOnePieceDespite(const dice::hfe::geom::screenfit::Fit& fit, int what, float x, float step, float away)
{
    dice::hfe::geom::screenfit::Line line;
    int font = 0, other = 0;
    bool together = true;
    for (int letter = 0; letter < 40; ++letter)
    {
        const float width = letter % 3 ? 5.0f : 2.0f, left = step > 0.0f ? x : x - width;
        together &= std::fabs(line.shift(fit, &font, left + 1.0f, left + width + 1.0f, 104.0f, 112.0f) - away) < 0.1f;
        together &= std::fabs(line.shift(fit, &font, left, left + width, 103.0f, 111.0f) - away) < 0.1f;
        x += step * (width + 1.0f);
        if (letter % 6 != 5)
            continue;
        if (what == 0)
            line.shift(fit, 0, x, x, 100.0f, 100.0f);
        else if (what == 1)
        {
            line.shift(fit, &font, x + 1.0f, x + 2.0f, 98.0f, 99.0f);
            line.shift(fit, &font, x, x + 1.0f, 97.0f, 98.0f);
        }
        else if (what == 2)
            line.shift(fit, &other, 12.0f, 36.0f, 300.0f, 324.0f);
        else
            line.shift(fit, 0, x - 300.0f, x + 300.0f, 90.0f, 120.0f);
        x += step * 9.0f;
    }
    return together;
}

// AIX as it is shipped, made for 16:9, on 3440x1440: the edge moves by 183.3 units. Every letter of a line is a quad of its own.
void theLines()
{
    using namespace dice::hfe::geom;
    screenfit::Fit fit;
    fit.set(0.75f, 3440.0f / 1440.0f);
    const float away = 716.67f - 533.33f;
    int font = 0, other = 0;

    screenfit::Line line;
    bool together = true;
    float x = -530.0f;
    for (int letter = 0; letter < 40; ++letter)                 // from the left edge to over the middle, with a gap of a space
    {
        const float width = letter % 3 ? 7.0f : 4.0f, low = letter % 2 ? 100.0f : 102.0f;
        together &= std::fabs(line.shift(fit, &font, x, x + width, low, 110.0f) + away) < 0.1f;
        x += width + (letter % 6 == 5 ? 6.0f : 1.0f);
    }
    check(x > -250.0f && together, "a line that reaches over the edge of the 800 units stays in one piece");
    check(std::fabs(line.shift(fit, &font, -530.0f, -523.0f, 112.0f, 122.0f) + away) < 0.1f, "and so does the one under it");
    check(line.shift(fit, &font, -300.0f, -293.0f, 112.0f, 122.0f) == 0.0f, "text further on in the same row goes by its own place");
    check(line.shift(fit, &font, -292.0f, -285.0f, 112.0f, 122.0f) == 0.0f, "with the letters after it");
    line.shift(fit, &font, -410.0f, -403.0f, 112.0f, 122.0f);
    check(line.shift(fit, &font, -399.0f, -392.0f, 212.0f, 222.0f) == 0.0f, "another row is another line");
    line.shift(fit, &font, -410.0f, -403.0f, 112.0f, 122.0f);
    check(line.shift(fit, &other, -399.0f, -392.0f, 112.0f, 122.0f) == 0.0f, "and so is another picture");
    line.shift(fit, &font, -480.0f, -403.0f, 112.0f, 122.0f);
    check(line.shift(fit, &font, -399.0f, -392.0f, 112.0f, 122.0f) == 0.0f, "and what is no letter");
    check(std::fabs(line.shift(fit, &font, -530.0f, -523.0f, 100.0f, 110.0f) + away) < 0.1f, "a text of one letter");
    check(inOnePiece(fit, &font, &font, -530.0f, 1.0f, -away), "a line with shadows");
    check(inOnePiece(fit, &font, &other, -530.0f, 1.0f, -away), "and with shadows of another font");
    check(inOnePiece(fit, &font, &font, 530.0f, -1.0f, away) && inOnePiece(fit, &font, &other, 530.0f, -1.0f, away), "and one drawn from its end");
    check(inOnePiece(fit, &font, &other, -390.0f, 1.0f, 0.0f), "one that starts within the 800 units stays");
    static const char* const between[4] = { "a line with spaces that are drawn as nothing", "with spaces that are a dot", "with something else drawn in between", "on a panel" };
    for (int what = 0; what < 4; ++what)
        check(inOnePieceDespite(fit, what, -560.0f, 1.0f, -away) && inOnePieceDespite(fit, what, -480.0f, 1.0f, -away) && inOnePieceDespite(fit, what, 560.0f, -1.0f, away), between[what]);
    line.shift(fit, &font, -410.0f, -403.0f, 100.0f, 112.0f);
    check(line.shift(fit, &font, -399.0f, -392.0f, 111.0f, 123.0f) == 0.0f, "rows of letters that touch are two lines");
    fit.set(0.75f, 16.0f / 9.0f);
    check(line.shift(fit, &font, -530.0f, -523.0f, 100.0f, 110.0f) == 0.0f, "nothing moves on the screen it was made for");

    // The other way round, a HUD made for 3440x1440 on 16:9: "M. Cassidy [a10] R. Gimbel" begins beside the 800 units and ends within them.
    fit.set((4.0f / 3.0f) / (3440.0f / 1440.0f), 16.0f / 9.0f);
    check(inOnePiece(fit, &font, &font, -560.0f, 1.0f, away) && inOnePiece(fit, &font, &other, -560.0f, 1.0f, away), "made for 21:9, a message on 16:9");
    check(line.shift(fit, &font, -120.0f, -113.0f, 103.0f, 110.0f) == 0.0f, "words farther along, a column of their own, stay");
    check(inOnePiece(fit, &font, &other, -380.0f, 1.0f, 0.0f), "and a line that begins within the 800 units");
}

} // anonymous namespace

int main()
{
    theHud();
    theZone();
    theLines();
    if (!g_failures)
        std::printf("HUD on other screens: all checks passed\n");
    return g_failures ? 1 : 0;
}
