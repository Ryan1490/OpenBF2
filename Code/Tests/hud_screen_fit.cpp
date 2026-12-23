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

// "M. Cassidy [a10] R. Gimbel" on 16:9: it begins beside the 800 units and ends within them.
void theLines()
{
    dice::hfe::geom::screenfit::Fit fit;
    fit.set((4.0f / 3.0f) / (3440.0f / 1440.0f), 16.0f / 9.0f);
    dice::hfe::geom::screenfit::Line line;
    const auto moved = [&](float low, float wide, float up) { return line.letter(low, low + wide, up, up + 12.0f, fit.place(low, low, low + wide) - low); };
    const float first = moved(-560.0f, 7.0f, 20.0f);
    check(first > 183.0f && first < 184.0f, "a line beside the 800 units moves with the edge");
    bool whole = true;
    for (int i = 1; i < 30; ++i)
    {
        const float low = -560.0f + 8.0f * static_cast<float>(i) + (i > 12 ? 5.0f : 0.0f);       // a gap between two words
        whole = whole && moved(low, 7.0f, 20.0f) == first && moved(low + 1.0f, 7.0f, 21.0f) == first;       // each with its outline
    }
    check(whole, "and all of it does, also what lies within them");
    check(moved(-560.0f, 7.0f, 34.0f) == first, "so does the next line, which begins at the same place");
    check(moved(-120.0f, 7.0f, 34.0f) == 0.0f, "words farther along, a column of their own, stay");
    check(moved(-380.0f, 7.0f, 200.0f) == 0.0f, "a line that begins within the 800 units stays");
    check(moved(-372.0f, 7.0f, 200.0f) == 0.0f, "with all its letters");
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
