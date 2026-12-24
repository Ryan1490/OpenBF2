// [CHOSEN, not recovered] docs/modern-menu.md, "Styles". What the pages look like: colours by the part they play, how round the
// corners are, how long movements last. A style is a folder with a style.txt, of a mod or of this program; the player changes
// single colours of it. The sheets say "$accent" where a colour of the style goes. No RmlUi here: Code/Tests/menu_style.cpp
#ifndef MENU_MODERN_STYLE_H
#define MENU_MODERN_STYLE_H

#include <map>
#include <string>
#include <vector>

namespace modernmenu {

struct Colour
{
    int red, green, blue;                   // 0 to 255
};

bool        colourOf(const std::string& text, Colour& colour);      // "#4da3ff" or "4da3ff"
std::string textOf(const Colour& colour);                           // "4da3ff"

// Hue, saturation and lightness, each 0 to 1.
struct Shade
{
    double hue, saturation, lightness;
};
Shade  shadeOf(const Colour& colour);
Colour colourOf(const Shade& shade);

class Style
{
public:
    Style();                                // the look that the pages were made with

    // Adds the lines of a style.txt, "name | value"; the last word on a name counts. "#" begins a remark.
    void read(const std::string& text);
    // A colour of the player: those that follow from it in the pages do so again, whatever the style said of them.
    void setColour(const std::string& role, const std::string& colour);
    static std::string nearColour(const std::string& role);     // the one that was meant when there is none of this name; empty: there is, or nothing is like it
    // Colours that the eye tells apart where red and green, or blue and yellow, are alike: "deutan" or "tritan". Others: nothing.
    void setPalette(const std::string& palette);

    std::string line(const std::string& name, const std::string& otherwise = std::string()) const;
    double      number(const std::string& name, double otherwise) const;
    std::string title(const std::string& language) const;           // of the style, "name.french" or else "name"

    // The colour of a part, or black. Known are those of kRoles, and what is made of them: "accentLight".
    Colour colour(const std::string& role) const;

    // A sheet as RmlUi reads it. "$accent" is a colour, "$accent/40" the same with that much cover, "$panel" has `panel` 0 to 1,
    // "$font" is the family. Round corners and times are multiplied by those of the style; `still`: nothing moves.
    std::string dressed(const std::string& sheet, double panel, bool still) const;
    std::string coloured(const std::string& sheet, double panel) const;     // the colours and the family alone

private:
    std::map<std::string, std::string> m_lines;
};

// The parts that a style.txt names and the player can change, "accent" first.
const std::vector<std::string>& roles();

} // namespace modernmenu

#endif // MENU_MODERN_STYLE_H
