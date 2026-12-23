// The styles of the pages (Menu/Modern/ModernMenuStyle.h).
// cl /std:c++14 /EHsc menu_style.cpp ..\BF2\Menu\Modern\ModernMenuStyle.cpp && menu_style
#include "../BF2/Menu/Modern/ModernMenuStyle.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace modernmenu;

static int s_failed = 0;
static void check(bool good, const char* what)
{
    if (!good)
    {
        ++s_failed;
        std::printf("FAILED: %s\n", what);
    }
}
static void checkEqual(const std::string& is, const std::string& wanted, const char* what)
{
    check(is == wanted, what);
    if (is != wanted)
        std::printf("   \"%s\" instead of \"%s\"\n", is.c_str(), wanted.c_str());
}

static double bright(const Colour& one) { return 0.3 * one.red + 0.59 * one.green + 0.11 * one.blue; }

int main()
{
    Colour colour = { 0, 0, 0 };
    check(colourOf("#4da3ff", colour) && colour.red == 0x4d && colour.green == 0xa3 && colour.blue == 0xff && textOf(colour) == "4da3ff", "a colour and its text");
    check(!colourOf("4da3f", colour) && !colourOf("blue", colour) && !colourOf("", colour), "what is no colour");
    bool same = true;
    for (int i = 0; i < 4096; ++i)
    {
        const Colour one = { (i & 15) * 17, (i >> 4 & 15) * 17, (i >> 8) * 17 }, back = colourOf(shadeOf(one));
        same = same && std::abs(back.red - one.red) <= 1 && std::abs(back.green - one.green) <= 1 && std::abs(back.blue - one.blue) <= 1;
    }
    check(same, "hue, saturation and lightness, there and back");
    const Shade red = { 0.0, 1.0, 0.5 }, green = { 1.0 / 3.0, 1.0, 0.5 };
    check(textOf(colourOf(red)) == "ff0000" && textOf(colourOf(green)) == "00ff00", "red and green by their hue");

    const Style plain;
    checkEqual(plain.dressed("a { color: $accent; background: $tint/1c; }", 0.87, false), "a { color: #4da3ff; background: #ffffff1c; }", "roles, and their cover");
    checkEqual(plain.dressed("$panel $panel/ec $font", 0.5, false), "#0c101680 #0c1016ec \"Interface\"", "the panel has the cover of the player, the font is a name");
    checkEqual(plain.dressed("$accentLight", 1.0, false), "#7fbdff", "one that is made of another");
    checkEqual(plain.dressed("a { border-radius: 16dp; animation: 0.3s cubic-out 1 arrive; }", 1.0, false),
               "a { border-radius: 16dp; animation: 0.3s cubic-out 1 arrive; }", "the usual look changes nothing");
    checkEqual(plain.dressed("a { animation: 0.3s cubic-out 1 arrive; left: 0; transition: color 0.12s; }", 1.0, true), "a {  left: 0;  }", "nothing moves");

    Style own;
    own.read("\xEF\xBB\xBF# a remark | with a bar\r\nname | Plain\r\nname.french | Sobre\r\ncolour.accent | #ff8800\r\ncolour.text | red\nshape.round | 0.5\nmotion.time | 2\nfont.family | Mine\n");
    check(own.title("french") == "Sobre" && own.title("german") == "Plain", "its name in the language of the player");
    checkEqual(textOf(own.colour("accent")), "ff8800", "a colour of the style");
    checkEqual(textOf(own.colour("text")), "e9eef5", "a line that is no colour leaves the one before");
    checkEqual(own.dressed("a { border-top-left-radius: 16dp 3dp; width: 16dp; animation: 0.3s cubic-out 1 arrive2s; transition: color 0.12s; } $font", 1.0, false),
               "a { border-top-left-radius: 8dp 1.5dp; width: 16dp; animation: 0.6s cubic-out 1 arrive2s; transition: color 0.24s; } \"Mine\"",
               "half as round, twice as slow, and nothing else");

    own.setColour("accent", "#101060");
    check(textOf(own.colour("onAccent")) == "ffffff" && bright(own.colour("accentLight")) > bright(own.colour("accent")), "white words on a dark colour");
    own.setColour("accent", "f0f040");
    check(bright(own.colour("onAccent")) < 60.0, "dark words on a light one");
    own.setColour("accent", "nothing");
    checkEqual(textOf(own.colour("accent")), "f0f040", "no colour changes nothing");
    own.setColour("panel", "f4f4f0");
    own.setColour("text", "202020");
    check(textOf(own.colour("tint")) == "000000" && bright(own.colour("soft")) > bright(own.colour("text")) && bright(own.colour("faint")) > bright(own.colour("soft"))
          && bright(own.colour("strong")) < bright(own.colour("text")), "a light panel turns light and shadow round");

    Style eyes;
    eyes.setPalette("style");
    checkEqual(textOf(eyes.colour("side1")), "ff8a7f", "the colours of the style");
    eyes.setPalette("deutan");
    check(textOf(eyes.colour("side1")) != "ff8a7f" && eyes.colour("side1").blue < 100 && eyes.colour("side2").blue > 200, "orange and blue");
    check(textOf(eyes.colour("good")) == "5cc2f0" && textOf(eyes.colour("danger")) == "c8641e", "good and bad for who confuses green and red");
    check(roles().size() == 18 && roles()[0] == "accent", "the parts that a style names");

    std::printf(s_failed ? "%d FAILED\n" : "menu style: all checks passed\n", s_failed);
    return s_failed != 0;
}
