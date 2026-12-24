// [CHOSEN, not recovered] See ModernMenuStyle.h.
#include "ModernMenuStyle.h"
#include "../../Core/NearWord.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace modernmenu {

namespace {

// What the pages were made with. styles/modern/style.txt says the same and explains each line.
const char* const kColours[][2] = {
    { "accent", "4da3ff" }, { "onAccent", "07121f" }, { "text", "e9eef5" }, { "strong", "ffffff" }, { "soft", "a4b0c0" }, { "faint", "8c99ab" },
    { "panel", "0c1016" }, { "ground", "0a0d12" }, { "veil", "05080c" }, { "tint", "ffffff" }, { "shade", "000000" }, { "warn", "ffb454" },
    { "danger", "d2453d" }, { "good", "7bd88f" }, { "side1", "ff8a7f" }, { "side2", "7fbcff" }, { "free", "e2e6ec" }, { "mark", "ff3b30" } };

// What is made of another colour when no line names it: so much of the way to white, or to black.
const struct { const char* role; const char* from; double white, black; } kMade[] = {
    { "accentLight", "accent", 0.28, 0.0 }, { "accentPale", "accent", 0.65, 0.0 }, { "accentDark", "accent", 0.0, 0.32 },
    { "warnLight", "warn", 0.45, 0.0 }, { "warnGround", "warn", 0.0, 0.80 }, { "side1Dark", "side1", 0.0, 0.52 }, { "side2Dark", "side2", 0.0, 0.52 },
    { "groundLight", "ground", 0.12, 0.0 } };

double between(double low, double value, double high) { return value < low ? low : value > high ? high : value; }

int part(double value) { return static_cast<int>(between(0.0, value, 255.0) + 0.5); }

Colour mixed(const Colour& a, const Colour& b, double much)
{
    const Colour colour = { part(a.red + (b.red - a.red) * much), part(a.green + (b.green - a.green) * much), part(a.blue + (b.blue - a.blue) * much) };
    return colour;
}

// How bright it looks, 0 to 1 (Rec. 709 on linear light).
double brightness(const Colour& colour)
{
    const auto linear = [](int value) { return std::pow(value / 255.0, 2.2); };
    return 0.2126 * linear(colour.red) + 0.7152 * linear(colour.green) + 0.0722 * linear(colour.blue);
}

std::string trimmed(const std::string& text)
{
    const std::size_t begin = text.find_first_not_of(" \t\r");
    return begin == std::string::npos ? std::string() : text.substr(begin, text.find_last_not_of(" \t\r") + 1 - begin);
}

std::string shortNumber(double value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%.3f", value);
    std::string plain = text;
    while (plain.find('.') != std::string::npos && (plain.back() == '0' || plain.back() == '.'))
    {
        const bool point = plain.back() == '.';
        plain.pop_back();
        if (point)
            break;
    }
    return plain;
}

// Multiplies the numbers before `unit` from `from` to `to`; that is where the text ends afterwards.
void multiply(std::string& text, std::size_t from, std::size_t to, const std::string& unit, double by)
{
    for (std::size_t at = from; at < to;)
    {
        if (!std::isdigit(static_cast<unsigned char>(text[at])) || (at && (std::isalnum(static_cast<unsigned char>(text[at - 1])) || text[at - 1] == '#')))
        {
            ++at;
            continue;
        }
        std::size_t end = at;
        while (end < to && (std::isdigit(static_cast<unsigned char>(text[end])) || text[end] == '.'))
            ++end;
        const bool fits = text.compare(end, unit.size(), unit) == 0
                       && (end + unit.size() >= text.size() || !std::isalnum(static_cast<unsigned char>(text[end + unit.size()])));
        if (fits)
        {
            const std::string now = shortNumber(std::atof(text.substr(at, end - at).c_str()) * by);
            to += now.size();
            to -= end - at;
            text.replace(at, end - at, now);
            end = at + now.size();
        }
        at = end;
    }
}

} // anonymous namespace

const std::vector<std::string>& roles()
{
    static const std::vector<std::string> all = [] {
        std::vector<std::string> names;
        for (const auto& one : kColours)
            names.push_back(one[0]);
        return names;
    }();
    return all;
}

bool colourOf(const std::string& text, Colour& colour)
{
    const std::string plain = !text.empty() && text[0] == '#' ? text.substr(1) : text;
    if (plain.size() != 6 || plain.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
        return false;
    const long value = std::strtol(plain.c_str(), 0, 16);
    colour.red = static_cast<int>(value >> 16);
    colour.green = static_cast<int>(value >> 8 & 255);
    colour.blue = static_cast<int>(value & 255);
    return true;
}

std::string textOf(const Colour& colour)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%02x%02x%02x", colour.red, colour.green, colour.blue);
    return text;
}

Shade shadeOf(const Colour& colour)
{
    const double red = colour.red / 255.0, green = colour.green / 255.0, blue = colour.blue / 255.0;
    const double high = (std::max)(red, (std::max)(green, blue)), low = (std::min)(red, (std::min)(green, blue)), apart = high - low;
    Shade shade = { 0.0, 0.0, (high + low) / 2.0 };
    if (apart <= 0.0)
        return shade;
    shade.saturation = apart / (1.0 - std::fabs(2.0 * shade.lightness - 1.0));
    shade.hue = (high == red ? (green - blue) / apart + (green < blue ? 6.0 : 0.0) : high == green ? (blue - red) / apart + 2.0 : (red - green) / apart + 4.0) / 6.0;
    return shade;
}

Colour colourOf(const Shade& shade)
{
    const double full = (1.0 - std::fabs(2.0 * shade.lightness - 1.0)) * shade.saturation, low = shade.lightness - full / 2.0;
    const auto one = [&](double turned) {
        const double at = shade.hue * 6.0 + turned, place = at - 6.0 * std::floor(at / 6.0);        // 0 to 6
        return part(255.0 * (low + full * between(0.0, std::fabs(place - 3.0) - 1.0, 1.0)));
    };
    const Colour colour = { one(0.0), one(4.0), one(2.0) };
    return colour;
}

Style::Style()
{
    for (const auto& one : kColours)
        m_lines[std::string("colour.") + one[0]] = one[1];
}

void Style::read(const std::string& text)
{
    std::size_t at = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    while (at < text.size())
    {
        std::size_t end = text.find('\n', at);
        if (end == std::string::npos)
            end = text.size();
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        const std::size_t bar = line.find('|');
        const std::string name = trimmed(line.substr(0, bar));
        if (bar == std::string::npos || name.empty() || name[0] == '#')
            continue;
        const std::string value = trimmed(line.substr(bar + 1));
        Colour colour;
        if (name.compare(0, 7, "colour.") == 0 && !colourOf(value, colour))
            continue;                       // a slip of the pen leaves the colour that was there
        m_lines[name] = value;
    }
}

void Style::setColour(const std::string& role, const std::string& colour)
{
    Colour wanted;
    if (!colourOf(colour, wanted))
        return;
    m_lines["colour." + role] = textOf(wanted);
    for (const auto& one : kMade)
        if (role == one.from)
            m_lines.erase(std::string("colour.") + one.role);
    const auto follow = [this](const char* name, const Colour& to) { m_lines[std::string("colour.") + name] = textOf(to); };
    const Colour white = { 255, 255, 255 }, black = { 0, 0, 0 };
    if (role == "accent")                   // the words on it, dark or white
        follow("onAccent", brightness(wanted) > 0.26 ? mixed(wanted, black, 0.90) : white);
    if (role == "text" || role == "panel")
    {
        const Colour text = this->colour("text"), panel = this->colour("panel");
        if (role == "text")
            follow("strong", brightness(wanted) > brightness(panel) ? mixed(text, white, 0.8) : mixed(text, black, 0.6));
        else
        {
            const bool light = brightness(wanted) > 0.35;       // paper: what lay on it as light becomes shadow
            follow("tint", light ? black : white);
            follow("shade", light ? white : black);
            follow("ground", light ? mixed(wanted, black, 0.06) : mixed(wanted, black, 0.18));
            follow("veil", light ? mixed(wanted, white, 0.3) : mixed(wanted, black, 0.5));
        }
        follow("soft", mixed(text, panel, 0.28));
        follow("faint", mixed(text, panel, 0.42));
    }
}

std::string Style::nearColour(const std::string& role)
{
    std::vector<std::string> names;
    for (const auto& one : kColours)
        names.push_back(one[0]);
    for (const auto& one : kMade)
        names.push_back(one.role);
    return std::find(names.begin(), names.end(), role) != names.end() ? std::string() : dice::hfe::nearWord(role, names, 2);
}

void Style::setPalette(const std::string& palette)
{
    // Orange and blue for eyes without red or green, red and turquoise for those without blue: the pairs of Okabe and Ito.
    if (palette != "deutan" && palette != "tritan")
        return;
    const bool deutan = palette == "deutan";
    setColour("side1", deutan ? "f0a13c" : "ff7a6b");
    setColour("side2", deutan ? "6db6ff" : "4fd0c8");
    setColour("warn", deutan ? "ffe14d" : "ff9fc0");
    setColour("danger", deutan ? "c8641e" : "d2453d");
    setColour("good", deutan ? "5cc2f0" : "4fd0c8");
    setColour("mark", deutan ? "ffe14d" : "ff3b30");
}

std::string Style::line(const std::string& name, const std::string& otherwise) const
{
    const std::map<std::string, std::string>::const_iterator found = m_lines.find(name);
    return found == m_lines.end() ? otherwise : found->second;
}

double Style::number(const std::string& name, double otherwise) const
{
    const std::string text = line(name);
    char* end = 0;
    const double value = std::strtod(text.c_str(), &end);
    return text.empty() || *end ? otherwise : value;
}

std::string Style::title(const std::string& language) const { return line("name." + language, line("name")); }

Colour Style::colour(const std::string& role) const
{
    Colour colour = { 0, 0, 0 };
    if (colourOf(line("colour." + role), colour))
        return colour;
    for (const auto& one : kMade)
        if (role == one.role)
        {
            const Colour white = { 255, 255, 255 }, black = { 0, 0, 0 };
            return mixed(mixed(this->colour(one.from), white, one.white), black, one.black);
        }
    return colour;
}

std::string Style::coloured(const std::string& sheet, double panel) const
{
    std::string dressed;
    dressed.reserve(sheet.size() + sheet.size() / 8);
    for (std::size_t at = 0; at < sheet.size();)
    {
        const std::size_t sign = sheet.find('$', at);
        dressed.append(sheet, at, sign == std::string::npos ? std::string::npos : sign - at);
        if (sign == std::string::npos)
            break;
        std::size_t end = sign + 1;
        while (end < sheet.size() && std::isalnum(static_cast<unsigned char>(sheet[end])))
            ++end;
        const std::string role = sheet.substr(sign + 1, end - sign - 1);
        at = end;
        if (role == "font")
        {
            dressed += "\"" + line("font.family", "Interface") + "\"";
            continue;
        }
        dressed += "#" + textOf(colour(role));
        if (end + 2 < sheet.size() && sheet[end] == '/' && std::isxdigit(static_cast<unsigned char>(sheet[end + 1]))
            && std::isxdigit(static_cast<unsigned char>(sheet[end + 2])))
        {
            dressed.append(sheet, end + 1, 2);
            at = end + 3;
        }
        else if (role == "panel")
        {
            char cover[16];
            std::snprintf(cover, sizeof(cover), "%02x", part(between(0.0, panel, 1.0) * 255.0));
            dressed += cover;
        }
    }
    return dressed;
}

std::string Style::dressed(const std::string& sheet, double panel, bool still) const
{
    std::string dressed = coloured(sheet, panel);
    const double round = between(0.0, number("shape.round", 1.0), 4.0), time = still ? 0.0 : between(0.0, number("motion.time", 1.0), 10.0);
    if (round != 1.0)
        for (std::size_t at = 0; (at = dressed.find("-radius:", at)) != std::string::npos; ++at)
            multiply(dressed, at, dressed.find_first_of(";}", at) == std::string::npos ? dressed.size() : dressed.find_first_of(";}", at), "dp", round);
    if (time != 1.0)
        for (const char* moving : { "animation:", "transition:" })
            for (std::size_t at = 0; (at = dressed.find(moving, at)) != std::string::npos;)
            {
                const std::size_t end = dressed.find(';', at);
                if (time > 0.0)
                {
                    multiply(dressed, at, end == std::string::npos ? dressed.size() : end, "s", time);
                    at += std::strlen(moving);
                }
                else
                    dressed.erase(at, end == std::string::npos ? std::string::npos : end + 1 - at);
            }
    return dressed;
}

} // namespace modernmenu
