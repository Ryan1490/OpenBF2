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
    fit.set(0.75f, 16.0f / 9.0f);
    check(line.shift(fit, &font, -530.0f, -523.0f, 100.0f, 110.0f) == 0.0f, "nothing moves on the screen it was made for");
}

} // anonymous namespace

int main()
{
    theHud();
    theLines();
    if (!g_failures)
        std::printf("HUD on other screens: all checks passed\n");
    return g_failures ? 1 : 0;
}
