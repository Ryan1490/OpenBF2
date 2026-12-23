// [CHOSEN, not recovered] See PageSheets.h.
#include "PageSheets.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace dice {
namespace hfe {
namespace pages {

namespace {

// The rules of a mod win over ours, also over those with an id and some classes: they begin with this.
const char* const kFirst = "#page.m1.m2.m3.m4";

std::string trimmed(const std::string& text)
{
    const std::size_t begin = text.find_first_not_of(" \t\r");
    return begin == std::string::npos ? std::string() : text.substr(begin, text.find_last_not_of(" \t\r") + 1 - begin);
}

std::vector<std::string> split(const std::string& text, char at)
{
    std::vector<std::string> parts;
    for (std::size_t from = 0; from <= text.size();)
    {
        const std::size_t end = std::min(text.find(at, from), text.size());
        parts.push_back(trimmed(text.substr(from, end - from)));
        from = end + 1;
    }
    return parts;
}

double valueOf(const std::string& word) { return std::strtod(word.c_str(), nullptr); }

std::string plain(double value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%.4g", std::fabs(value) < 0.00005 ? 0.0 : value);
    return text;
}

std::string lines(double value) { return plain(value) + "dp"; }
std::string lines(const std::string& word) { return lines(valueOf(word)); }

std::string colourOf(const std::vector<std::string>& words, std::size_t from)
{
    std::string text = "rgba( ";
    for (std::size_t i = 0; i < 4; ++i)
    {
        const double part = std::max(0.0, std::min(1.0, valueOf(words[from + i])));
        text += std::to_string(static_cast<int>(255.0 * part + 0.5)) + (i < 3 ? ", " : " )");
    }
    return text;
}

std::string escaped(const std::string& text)
{
    std::string safe;
    for (const char one : text)
        safe += one == '<' ? "&lt;" : one == '>' ? "&gt;" : one == '&' ? "&amp;" : one == '"' ? "&quot;" : one == '{' ? "(" : one == '}' ? ")" : std::string(1, one);
    return safe;
}

// The name of a file inside a decorator.
std::string fileOf(const std::string& word)
{
    std::string safe;
    for (const char one : word)
        safe += one == '"' || one == '\n' ? std::string() : std::string(1, one == '\\' ? '/' : one);
    return "\"game:" + safe + "\"";
}

// Properties as they stand in a rule: what would end it is left out.
std::string within(const std::string& properties)
{
    std::string safe = properties.substr(0, properties.find_first_of("{}"));
    safe = trimmed(safe);
    return safe.empty() || safe.back() == ';' ? safe : safe + ";";
}

bool counts(const Line& line, const std::string& page, double shape)
{
    return (line.page.empty() || line.page == page) && shape >= line.from && (line.to <= 0.0 || shape < line.to);
}

std::string attributeOf(const std::string& tag, const std::string& name)
{
    const std::size_t at = tag.find(" " + name + "=\"");
    const std::size_t from = at == std::string::npos ? at : at + name.size() + 3;
    return from == std::string::npos ? std::string() : tag.substr(from, tag.find('"', from) - from);
}

// Where it begins and ends in the page, with all that is in it, and the conditions of what it lies in: it is there only when they hold.
// False: it is not there.
bool extent(const std::string& rml, const std::string& id, std::size_t& begin, std::size_t& end, std::vector<std::string>& conditions)
{
    std::vector<std::string> open;          // data-if of each thing around it
    std::size_t depth = 0;
    bool found = false;
    for (std::size_t at = 0; at < rml.size();)
    {
        at = rml.find('<', at);
        if (at == std::string::npos)
            return false;
        if (rml.compare(at, 4, "<!--") == 0)
        {
            at = rml.find("-->", at);
            if (at == std::string::npos)
                return false;
            at += 3;
            continue;
        }
        std::size_t close = at + 1;
        for (char quote = 0; close < rml.size() && (quote || rml[close] != '>'); ++close)
            if (quote ? rml[close] == quote : rml[close] == '"' || rml[close] == '\'')
                quote = quote ? 0 : rml[close];
        if (close >= rml.size())
            return false;
        const std::string tag = rml.substr(at, close + 1 - at);
        const bool ends = tag[1] == '/', whole = tag[tag.size() - 2] == '/';
        if (!found && !ends && attributeOf(tag, "id") == id)
        {
            found = true;
            begin = at;
            depth = 0;
            for (const std::string& condition : open)
                if (!condition.empty())
                    conditions.push_back(condition);
        }
        else if (!found && ends && !open.empty())
            open.pop_back();
        else if (!found && !ends && !whole)
            open.push_back(attributeOf(tag, "data-if"));
        if (found && !whole)
            depth += ends ? static_cast<std::size_t>(-1) : 1;
        at = close + 1;
        if (found && depth == 0)
        {
            end = at;
            return true;
        }
    }
    return false;
}

// Where a block stands, out of all lines that say something about it.
struct Stand
{
    const Line* place = nullptr;
    const Line* size = nullptr;
    const Line* move = nullptr;
    const Line* scale = nullptr;
    const Line* layer = nullptr;
    bool        hidden = false;
    Moved       own;                        // what the player has done to it
    bool        pale = false;               // hidden by him, who is arranging the page
};

std::string originOf(const std::vector<std::string>& place)
{
    return std::string(place[1] == "center" ? "center" : place[1] == "right" ? "right" : "left") + (place[2] == "middle" ? " center" : place[2] == "bottom" ? " bottom" : " top");
}

std::string standing(const Stand& stand, const Name* name)
{
    std::string text, turns, origin = name && !name->from.empty() ? name->from : "center center";
    double width = 0.0, height = 0.0;
    if (stand.place)
    {
        const std::vector<std::string>& words = stand.place->words;
        const std::string &across = words[1], &down = words[2];
        const double x = valueOf(words[3]), y = valueOf(words[4]);
        width = words.size() > 5 ? valueOf(words[5]) : 0.0;
        height = words.size() > 6 ? valueOf(words[6]) : 0.0;
        if (stand.size && valueOf(stand.size->words[1]) > 0.0 && across != "wide")
            width = valueOf(stand.size->words[1]);
        if (stand.size && valueOf(stand.size->words[2]) > 0.0 && down != "tall")
            height = valueOf(stand.size->words[2]);
        text += "position: absolute; margin: 0; max-width: none; box-sizing: border-box; ";
        if (across == "wide")
            text += "left: " + lines(x) + "; right: " + lines(width) + "; width: auto; ";
        else
        {
            text += across == "right" ? "right: " + lines(x) + "; left: auto; " : across == "left" ? "left: " + lines(x) + "; right: auto; " : "left: 50%; right: auto; ";
            text += width > 0.0 ? "width: " + lines(width) + "; " : "width: auto; ";
            if (across == "center")
                text += "margin-left: " + lines(x - width / 2.0) + "; ";
            if (across == "center" && width <= 0.0)
                turns += "translateX(-50%) ";
        }
        if (down == "tall")
            text += "top: " + lines(y) + "; bottom: " + lines(height) + "; height: auto; ";
        else
        {
            text += down == "bottom" ? "bottom: " + lines(y) + "; top: auto; " : down == "top" ? "top: " + lines(y) + "; bottom: auto; " : "top: 50%; bottom: auto; ";
            text += height > 0.0 ? "height: " + lines(height) + "; " : "height: auto; ";
            if (down == "middle")
                text += "margin-top: " + lines(y - height / 2.0) + "; ";
            if (down == "middle" && height <= 0.0)
                turns += "translateY(-50%) ";
        }
        origin = originOf(words);
    }
    else if (stand.size)
    {
        if (valueOf(stand.size->words[1]) > 0.0)
            text += "width: " + lines(stand.size->words[1]) + "; max-width: none; flex: 0 0 auto; ";
        if (valueOf(stand.size->words[2]) > 0.0)
            text += "height: " + lines(stand.size->words[2]) + "; ";
    }
    if (stand.move)
        turns += "translate(" + lines(stand.move->words[1]) + ", " + lines(stand.move->words[2]) + ") ";
    if (stand.own.x != 0.0 || stand.own.y != 0.0)
        turns += "translate(" + lines(stand.own.x) + ", " + lines(stand.own.y) + ") ";
    if (stand.scale || stand.own.scale != 1.0)
        turns += "scale(" + plain((stand.scale ? std::max(0.1, std::min(4.0, valueOf(stand.scale->words[1]))) : 1.0) * stand.own.scale) + ") ";
    if (!turns.empty())
        text += "transform: " + trimmed(turns) + "; transform-origin: " + origin + "; ";
    if (stand.layer)
        text += "z-index: " + plain(std::floor(valueOf(stand.layer->words[1]))) + "; ";
    if (stand.own.alpha != 1.0 || stand.pale)
        text += "opacity: " + plain(stand.pale ? 0.2 : stand.own.alpha) + "; ";
    if (stand.hidden || (stand.own.hidden && !stand.pale))
        text += "display: none; ";
    return text;
}

// The map is a square with metres along two edges, a list and photos below it: another width makes all of that again, as home.rcss does for
// each window.
std::string mapSized(const std::string& where, const Stand& stand)
{
    const std::string of = std::string(kFirst) + " " + where + ":not(.filled) ";
    std::string text;
    if (stand.place)
        text += of + ".card { position: relative; left: auto; right: auto; top: auto; }\n";
    double width = stand.place && stand.place->words.size() > 5 && stand.place->words[1] != "wide" ? valueOf(stand.place->words[5]) : 0.0;
    if (stand.size && valueOf(stand.size->words[1]) > 0.0)
        width = valueOf(stand.size->words[1]);
    if (width < 200.0)
        return text;
    const double small = std::floor(0.615 * width), beside = small + 28.0;
    const auto square = [](double side) { return "width: " + lines(side) + "; height: " + lines(side) + "; "; };
    text += of + ".card { width: " + lines(width) + "; }\n";
    text += of + ".cardMap, " + of + ".cardPlan { " + square(width - 2.0) + "}\n";
    text += of + ".cardPlan.ruled { height: " + lines(width - 16.0) + "; }\n";
    text += of + ".cardAcross { width: " + lines(width - 36.0) + "; }\n" + of + ".cardUp { height: " + lines(width - 36.0) + "; }\n";
    text += of + ".ruled .cardMap { " + square(width - 36.0) + "}\n";
    text += of + ".cardPlan.listed, " + of + ".cardPlan.ruled.listed, " + of + ".cardPlan.photographed, " + of + ".cardPlan.ruled.photographed { height: " + lines(width + 80.0) + "; }\n";
    text += of + ".withFree .cardPlan.listed, " + of + ".withFree .cardPlan.photographed { height: " + lines(width + 128.0) + "; }\n";
    text += of + ".listed .cardMap, " + of + ".ruled.listed .cardMap { " + square(small) + "}\n";
    text += of + ".listed .cardTools { right: " + lines(width - small - 10.0) + "; }\n";
    text += of + ".cardTold { max-width: " + lines(0.6 * width) + "; }\n";
    text += of + ".listed .cardTold { left: " + lines(beside) + "; max-width: " + lines(width - beside - 16.0) + "; }\n";
    text += of + ".cardHint { left: " + lines(beside) + "; width: " + lines(width - beside - 16.0) + "; }\n";
    text += of + ".cardList.open { top: " + lines(small + 20.0) + "; }\n";
    return text;
}

// What a line says about the look of a thing. `paint`: its states, like "chosen", keep their own.
std::string looking(const Line& line, bool& paint)
{
    const std::vector<std::string>& words = line.words;
    const std::string& say = line.command;
    paint = say == "setBlockColor" || say == "setBlockTexture" || say == "setBlockBorder" || say == "setBlockTextColor" || say == "setBlockAlpha";
    if (say == "setBlockColor")
        return "background-color: " + colourOf(words, 1) + ";";
    if (say == "setBlockTexture")
    {
        const std::string fit = words.size() > 2 ? words[2] : "fill";
        return "decorator: image( " + fileOf(words[1]) + (fit == "tile" ? " repeat" : " " + fit) + " );";
    }
    if (say == "setBlockBorder")
        return "border: " + lines(words[1]) + " " + colourOf(words, 2) + ";";
    if (say == "setBlockCorner")
        return "border-radius: " + lines(words[1]) + ";";
    if (say == "setBlockAlpha")
        return "opacity: " + plain(std::max(0.0, std::min(1.0, valueOf(words[1])))) + ";";
    if (say == "setBlockPadding")
        return "padding: " + lines(words[2]) + " " + lines(words[3]) + " " + lines(words[4]) + " " + lines(words[1]) + ";";     // top right bottom left
    if (say == "setBlockGap")
        return "gap: " + lines(words[1]) + ";";
    if (say == "setBlockFlow")
        return std::string("display: flex; ") + (words[1] == "column" ? "flex-direction: column; flex-wrap: nowrap;" : words[1] == "rows" ? "flex-direction: row; flex-wrap: wrap;"
                                                                                                                                            : "flex-direction: row; flex-wrap: nowrap;");
    if (say == "setBlockFont")
        return "font-family: \"" + escaped(words[1]) + "\";" + (words.size() > 2 ? " font-weight: " + words[2] + ";" : std::string());
    if (say == "setBlockTextSize")
        return "font-size: " + lines(words[1]) + "; line-height: " + lines(std::ceil(1.32 * valueOf(words[1]))) + ";";
    if (say == "setBlockTextColor")
        return "color: " + colourOf(words, 1) + ";";
    if (say == "setBlockTextAlign")
        return "text-align: " + words[1] + ";";
    if (say == "setBlockTextCase")
        return std::string("text-transform: ") + (words[1] == "upper" ? "uppercase" : words[1] == "lower" ? "lowercase" : "none") + ";";
    if (say == "setBlockTextSpacing")
        return "letter-spacing: " + lines(words[1]) + ";";
    if (say == "setBlockTextEffect")
        return words[1] == "none" ? std::string("font-effect: none;")
             : "font-effect: " + words[1] + "( " + (words[1] == "shadow" ? lines(words[2]) + " " + lines(words[2]) : words[1] == "glow" ? "0dp " + lines(words[2]) : lines(words[2]))
                   + " " + colourOf(words, 3) + " );";
    if (say == "setBlockStyle")
        return within(words[1]);
    return std::string();
}

} // anonymous namespace

void Names::read(const std::string& text)
{
    for (const std::string& line : split(text, '\n'))
    {
        if (line.empty() || line[0] == '#')
            continue;
        const std::vector<std::string> parts = split(line, '|');
        if (parts.size() < 3 || parts[1].empty() || parts[2].empty())
            continue;
        Name name;
        name.page = lowered(parts[0]);
        name.name = lowered(parts[1]);
        name.where = parts[2];
        name.about = parts.size() > 3 ? parts[3] : std::string();
        name.from = parts.size() > 4 ? parts[4] : std::string();
        name.forMods = parts.size() > 5 && parts[5] == "mods";
        m_names.push_back(name);
    }
}

const Name* Names::find(const std::string& page, const std::string& name) const
{
    for (const Name& one : m_names)
        if ((one.page == page || one.page == "*") && one.name == name)
            return &one;
    return nullptr;
}

bool alike(const Book& book, const std::string& page, double shape, double other, const Layout* own)
{
    double from = 0.0, to = 0.0, first = 0.0, last = 0.0;
    windowOf(shape, from, to);
    windowOf(other, first, last);
    if (own && from != first && (!own->blocks(page, shape).empty() || !own->blocks(page, other).empty()))
        return false;
    return std::all_of(book.lines().begin(), book.lines().end(), [&](const Line& line) { return counts(line, page, shape) == counts(line, page, other); });
}

Page arranged(const std::string& rml, const std::string& page, double shape, const Names& names, const Book& book, const Worded& worded, bool outlined,
              const Sized& sized, const Layout* own, bool arranging)
{
    Page made;
    made.text = rml;
    std::map<std::string, std::string> added;               // name of a block of the mod: its id
    std::string things, rulesOfThings;
    for (const Line& line : book.lines())
    {
        if (line.command.compare(0, 3, "add") != 0 || !counts(line, page, shape))
            continue;
        const std::string name = line.words[0], id = "added-" + name;
        added[lowered(name)] = "#" + id;
        if (line.command == "addPicture")
            things += "<div id=\"" + id + "\" style=\"position: absolute; pointer-events: none; decorator: image( &quot;game:" + escaped(line.words[1]) + "&quot; contain );\"></div>\n";
        else if (line.command == "addText")
            things += "<div id=\"" + id + "\" style=\"position: absolute; pointer-events: none;\">" + escaped(worded(line.words[1])) + "</div>\n";
        else if (line.command == "addButton")
            things += "<div id=\"" + id + "\" class=\"button\" style=\"position: absolute;\" data-event-click=\"pageAct('" + name + "')\">" + escaped(worded(line.words[1])) + "</div>\n";
        else if (line.command == "addHudNode")
        {
            double width = 0.0, height = 0.0;
            if (sized && !sized(line.words[1], width, height))
                made.complaints.push_back("addHudNode " + name + ": the HUD of the mod has no " + line.words[1]);
            things += "<div id=\"" + id + "\" class=\"hudNode\" node=\"" + escaped(line.words[1]) + "\"></div>\n";
            rulesOfThings += "#" + id + " { position: absolute; width: " + lines(width) + "; height: " + lines(height) + "; }\n";      // a block of the mod says else
        }
    }

    // "kitt": which there are. Each is told once.
    const auto complain = [&](const std::string& name, const std::string& what) {
        std::string there;
        for (const Name& one : names.all())
            if (one.page == page && one.name.find('.') == std::string::npos)
                there += (there.empty() ? "" : ", ") + one.name;
        const std::string complaint = "\"" + name + "\" on the page " + page + ": " + (what.empty() ? "there is no such block; there are " + there : what);
        if (std::find(made.complaints.begin(), made.complaints.end(), complaint) == made.complaints.end())
            made.complaints.push_back(complaint);
    };
    // The selectors of a name, each with ours before it. `ending` goes to the end of each.
    const auto rule = [&](const std::string& where, const std::string& ending, const std::string& properties) {
        std::string selectors;
        for (const std::string& one : split(where, ','))
            selectors += (selectors.empty() ? "" : ", ") + std::string(one == "#page" ? "" : std::string(kFirst) + " ") + (one == "#page" ? kFirst : one) + ending;
        return selectors + " { " + properties + " }\n";
    };
    // Where a name is. One of its own state, "kit.hover", when the file does not have that: every thing has it.
    const auto whereOf = [&](const std::string& name, std::string& where) -> const Name* {
        where.clear();
        const auto own = added.find(name);
        if (own != added.end())
        {
            where = own->second;
            return nullptr;
        }
        const Name* const known = names.find(page, name);
        if (known)
        {
            where = known->where;
            return known;
        }
        const std::size_t dot = name.rfind('.');
        const std::string state = dot == std::string::npos ? std::string() : name.substr(dot + 1), of = name.substr(0, dot == std::string::npos ? 0 : dot);
        const auto mine = added.find(of);
        const Name* const whole = names.find(page, of);
        if ((whole || mine != added.end()) && (state == "hover" || state == "active" || state == "chosen" || state == "off"))
            for (const std::string& one : split(whole ? whole->where : mine->second, ','))
                where += (where.empty() ? "" : ", ") + one + (state == "hover" || state == "active" ? ":" : ".") + state;
        return nullptr;
    };

    std::string rules;
    bool moved = false;
    std::vector<std::string> order;
    std::map<std::string, Stand> stands;
    for (const Line& line : book.lines())
    {
        if (!counts(line, page, shape) || line.words.empty())
            continue;
        const std::string name = lowered(line.words[0]);
        if (line.command == "setStyle")
        {
            const std::string selector = trimmed(line.words[0].substr(0, line.words[0].find_first_of("{}"))), properties = within(line.words[1]);
            if (!selector.empty() && !properties.empty())
                rules += rule(selector, "", properties);
            continue;
        }
        const bool places = line.command == "placeBlock" || line.command == "moveBlock" || line.command == "sizeBlock" || line.command == "scaleBlock" || line.command == "layerBlock"
                         || line.command == "showBlock";
        bool paint = false;
        const std::string properties = places ? std::string() : looking(line, paint);
        if (!places && properties.empty())
            continue;                               // not about a block of a page
        std::string where;
        whereOf(name, where);
        if (where.empty())
        {
            complain(name, std::string());
            continue;
        }
        if (places)
        {
            if (stands.find(name) == stands.end())
                order.push_back(name);
            Stand& at = stands[name];
            if (line.command == "showBlock")
                at.hidden = line.words[1] == "0";
            else
                (line.command == "placeBlock" ? at.place : line.command == "sizeBlock" ? at.size : line.command == "moveBlock" ? at.move : line.command == "scaleBlock" ? at.scale : at.layer) = &line;
            continue;
        }
        // A colour of the thing itself is not one of its states: those have their own, ours or the mod's.
        std::string ending;
        if (paint && where.find(',') == std::string::npos)
            for (const Name& state : names.all())
                if ((state.page == page || state.page == "*") && state.name.compare(0, name.size() + 1, name + ".") == 0 && state.where.size() > where.size()
                    && state.where.compare(0, where.size(), where) == 0 && state.where.find_first_of(" ,", where.size()) == std::string::npos)
                    ending += ":not(" + state.where.substr(where.size()) + ")";
        rules += rule(where, ending, properties);
    }

    if (own)
        for (const std::string& name : own->blocks(page, shape))
        {
            std::string where;
            const Name* const known = whereOf(name, where);
            const Limits limits = limitsOf(book, page, shape, name);
            if (where.empty() || limits.fixed || (known ? known->from.empty() : added.find(name) == added.end()))
                continue;                       // the mod holds it now, or does not have it any more
            if (stands.find(name) == stands.end())
                order.push_back(name);
            Stand& at = stands[name];
            at.own = allowed(own->of(page, shape, name), limits);
            at.pale = at.own.hidden && arranging;
        }

    for (const std::string& name : order)
    {
        const Stand& stand = stands[name];
        std::string where;
        const Name* const known = whereOf(name, where);
        if (stand.place && added.find(name) == added.end())
        {
            std::size_t begin = 0, end = 0;
            std::vector<std::string> conditions;
            const bool single = where[0] == '#' && where.find_first_of(" ,.:>") == std::string::npos;
            if (!single || !known || known->from.empty() || !extent(made.text, where.substr(1), begin, end, conditions))
            {
                complain(name, "it cannot be placed, being a part of something; moveBlock, sizeBlock and scaleBlock work");
                continue;
            }
            std::string piece = made.text.substr(begin, end - begin);
            for (const std::string& condition : conditions)
                piece = "<div data-if=\"" + condition + "\">" + piece + "</div>";
            made.text.erase(begin, end - begin);
            const std::size_t last = made.text.rfind("</body>");
            made.text.insert(last == std::string::npos ? made.text.size() : last, piece + "\n");       // at once: another block may lie in it
            moved = true;
        }
        rules += rule(where, ":not(.filled)", standing(stand, known));      // the map on the whole screen keeps ours
        if (known && known->name == "map")
            rules += mapSized(where, stand);
    }

    if (outlined)
        for (const Name& name : names.all())
            if (name.page == page && name.name.find('.') == std::string::npos)
                rules += rule(name.where, "", "border: 2dp #ffcc00; decorator: text( \"" + name.name + "\" #ffcc00 top left );");

    if (rules.empty() && things.empty() && !moved)
        return made;
    const std::size_t body = made.text.find("<body");
    const std::size_t classes = body == std::string::npos ? body : made.text.find("class=\"", body);
    if (classes != std::string::npos && classes < made.text.find('>', body))
        made.text.insert(classes + 7, "m1 m2 m3 m4 ");
    if (body != std::string::npos)
        made.text.insert(body + 5, " id=\"page\"");
    const std::size_t foot = made.text.rfind("</body>");
    if (foot != std::string::npos)
        made.text.insert(foot, things);
    const std::size_t head = made.text.find("</head>");
    if (head != std::string::npos)
        made.text.insert(head, "<style>\n" + rulesOfThings + rules + "</style>\n");
    return made;
}

std::string growsFrom(const Names& names, const Book& book, const std::string& page, double shape, const std::string& block)
{
    const std::string name = lowered(block);
    const Name* const known = names.find(page, name);
    std::string from = known && !known->from.empty() ? known->from : "left top";
    for (const Line& line : book.lines())
        if (line.command == "placeBlock" && counts(line, page, shape) && lowered(line.words[0]) == name)
            from = originOf(line.words);
    return from;
}

} // namespace pages
} // namespace hfe
} // namespace dice
