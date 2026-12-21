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

} // anonymous namespace

int main()
{
    theHud();
    if (!g_failures)
        std::printf("HUD on other screens: all checks passed\n");
    return g_failures ? 1 : 0;
}
