// [CHOSEN, not recovered] See Accessories.h.
#include "Accessories.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <set>

namespace dice {
namespace hfe {
namespace kits {

namespace {

const char kBetween[] = "__";                   // in the name of a variant, and so in no other

std::string lower(std::string text)
{
    for (char& letter : text)
        letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    return text;
}

bool same(const std::string& a, const std::string& b) { return lower(a) == lower(b); }

std::vector<std::string> linesOf(const std::string& text)
{
    std::vector<std::string> lines;
    for (std::string::size_type from = 0; from < text.size();)
    {
        const std::string::size_type end = (std::min)(text.find('\n', from), text.size());
        std::string line = text.substr(from, end - from);
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        lines.push_back(line);
        from = end + 1;
    }
    return lines;
}

// Between spaces, or between quotation marks; \" is one of the words.
std::vector<std::string> wordsOf(const std::string& line)
{
    std::vector<std::string> words;
    for (std::string::size_type i = 0; i < line.size();)
    {
        if (std::isspace(static_cast<unsigned char>(line[i])))
        {
            ++i;
            continue;
        }
        std::string word;
        if (line[i] == '"')
        {
            for (++i; i < line.size() && line[i] != '"'; ++i)
                word += line[i] == '\\' && i + 1 < line.size() && line[i + 1] == '"' ? line[++i] : line[i];
            ++i;
        }
        else
            for (; i < line.size() && !std::isspace(static_cast<unsigned char>(line[i])); ++i)
                word += line[i];
        words.push_back(word);
    }
    return words;
}

bool isCommand(const std::string& line, const char* command)
{
    const std::vector<std::string> words = wordsOf(line);
    return !words.empty() && same(words[0], command);
}

bool numberOf(const std::string& word, double& number)
{
    char* end = 0;
    number = std::strtod(word.c_str(), &end);
    return end != word.c_str() && *end == 0;
}

std::string written(double number)
{
    char text[40];
    std::snprintf(text, sizeof text, "%.6g", number);
    return text;
}

// "x1.05"
bool factorOf(const std::string& word, double& factor) { return word.size() > 1 && (word[0] == 'x' || word[0] == 'X') && numberOf(word.substr(1), factor); }

// The numbers of a word: 980, 0/0.05/0.46, or the first two of CRD_UNIFORM/1.45/1.5/0, whose last one is a yes or no.
std::string scaled(const std::string& word, double factor)
{
    const bool drawn = lower(word.substr(0, 4)) == "crd_";
    std::string all, part;
    int number = 0;
    for (std::string::size_type i = 0; i <= word.size(); ++i)
    {
        if (i < word.size() && word[i] != '/')
        {
            part += word[i];
            continue;
        }
        double value;
        if (numberOf(part, value))
            all += drawn && number++ > 1 ? part : written(value * factor);
        else
            all += part;
        if (i < word.size())
            all += '/';
        part.clear();
    }
    return all;
}

std::string replaced(std::string line, const std::string& what, const std::string& with)
{
    if (!what.empty())
        for (std::string::size_type at = lower(line).find(lower(what)); at != std::string::npos; at = lower(line).find(lower(what), at + with.size()))
            line.replace(at, what.size(), with);
    return line;
}

std::string keyOf(const std::string& weapon, std::vector<std::string> accessories)
{
    std::string key = lower(weapon);
    for (std::string& one : accessories)
        one = lower(one);
    std::sort(accessories.begin(), accessories.end());
    for (const std::string& one : accessories)
        key += kBetween + one;
    return key;
}

bool named(const std::vector<std::string>& list, const std::string& name)
{
    return std::find_if(list.begin(), list.end(), [&](const std::string& one) { return same(one, name); }) != list.end();
}

// What follows "+" in "acog+silencer".
std::vector<std::string> partsOf(const std::string& word)
{
    std::vector<std::string> parts(1);
    for (const char letter : word)
        if (letter == '+')
            parts.push_back(std::string());
        else
            parts.back() += letter;
    return parts;
}

// "0/0.1/-0.07": how many numbers there are, four at most.
int numbersOf(const std::string& text, double (&numbers)[4])
{
    int many = 0;
    for (std::size_t from = 0; many < 4 && from < text.size(); ++many)
    {
        const std::size_t end = std::min(text.find('/', from), text.size());
        const std::string word = text.substr(from, end - from);
        char* rest = 0;
        numbers[many] = std::strtod(word.c_str(), &rest);
        if (word.empty() || *rest)
            return 0;
        from = end + 1;
    }
    return many;
}

// "<file> <x/y/z> <glass> <degrees> [r/g/b or crosshair]", from that word on.
bool dotOf(const std::vector<std::string>& words, std::size_t from, std::vector<Dot>& dots)
{
    double at[4] = {}, half[4] = {}, colour[4] = { 1.0, 1.0, 1.0 }, across = 0.0;
    if (words.size() < from + 4 || numbersOf(words[from + 1], at) != 3)
        return false;
    const int  sizes = numbersOf(words[from + 2], half);
    const bool crosshair = words.size() > from + 4 && lower(words[from + 4]) == "crosshair";
    if (sizes < 1 || sizes > 2 || half[0] <= 0.0 || (sizes == 2 && half[1] <= 0.0) || !numberOf(words[from + 3], across) || across <= 0.0 || across > 60.0
        || (words.size() > from + 4 && !crosshair && numbersOf(words[from + 4], colour) != 3) || dots.size() >= kMostDots)
        return false;
    Dot dot = Dot();
    dot.texture = words[from];
    std::copy(at, at + 3, dot.glass);
    std::copy(colour, colour + 3, dot.colour);
    dot.round = sizes == 1;
    dot.wide = half[0];
    dot.high = dot.round ? half[0] : half[1];
    dot.across = across;
    dot.crosshair = crosshair;
    dots.push_back(dot);
    return true;
}

// "<place> [colour] [metres] [degrees] [infrared]", from word `from` on.
bool rayOf(const std::vector<std::string>& all, std::size_t from, bool lamp, std::vector<Ray>& rays)
{
    const bool                     infrared = all.size() > from + 1 && lower(all.back()) == "infrared";
    const std::vector<std::string> words(all.begin(), all.end() - (infrared ? 1 : 0));
    double at[4] = {}, colour[4] = { 1.0, lamp ? 0.95 : 0.06, lamp ? 0.85 : 0.03 };
    Ray ray = Ray();
    ray.lamp = lamp;
    ray.infrared = infrared;
    ray.reach = lamp ? 40.0 : 200.0;
    ray.wide = 36.0;
    if (words.size() <= from || rays.size() >= kMostRays || numbersOf(words[from], at) != 3 || (words.size() > from + 1 && numbersOf(words[from + 1], colour) != 3)
        || (words.size() > from + 2 && (!numberOf(words[from + 2], ray.reach) || ray.reach <= 0.0 || ray.reach > 1000.0))
        || (words.size() > from + 3 && (!numberOf(words[from + 3], ray.wide) || ray.wide <= 0.0 || ray.wide > 120.0)))
        return false;
    std::copy(at, at + 3, ray.from);
    std::copy(colour, colour + 3, ray.colour);
    rays.push_back(ray);
    return true;
}

// "<effect> <place> [on|always|fire|hot]", from word `from` on.
const char* const kHungWords = "an effect, its place in metres and on, always, fire or hot are needed; four on a weapon at most";
bool hungOf(const std::vector<std::string>& words, std::size_t from, std::vector<Hung>& hung)
{
    static const char* const kWhens[] = { "on", "always", "fire", "hot" };
    double at[4] = {};
    if (words.size() < from + 2 || hung.size() >= kMostHung || numbersOf(words[from + 1], at) != 3)
        return false;
    Hung one = Hung();
    one.effect = words[from];
    std::copy(at, at + 3, one.from);
    one.when = Hung::On;
    if (words.size() > from + 2)
    {
        const char* const* const when = std::find(kWhens, kWhens + 4, lower(words[from + 2]));
        if (when == kWhens + 4)
            return false;
        one.when = static_cast<Hung::When>(when - kWhens);
    }
    hung.push_back(one);
    return true;
}

// "night [gain] [colour]" or "<script> <script>".
bool viewOf(const std::vector<std::string>& words, std::size_t from, View& view)
{
    View one = View();
    one.there = true;
    one.night = words.size() > from && same(words[from], "night");
    if (one.night)
    {
        double colour[4] = { 0.35, 1.0, 0.45 };
        one.gain = 40.0;
        if ((words.size() > from + 1 && (!numberOf(words[from + 1], one.gain) || one.gain <= 0.0)) || (words.size() > from + 2 && numbersOf(words[from + 2], colour) != 3))
            return false;
        std::copy(colour, colour + 3, one.colour);
    }
    else
    {
        if (words.size() < from + 2)
            return false;
        one.on = words[from];
        one.off = words[from + 1];
    }
    view = one;
    return true;
}

// The weapon whose rails and places count for this one: that of which the mod has a variant.
std::string ownerOf(const Rack& rack, const std::string& weapon)
{
    const auto made = rack.variants.find(lower(weapon));
    return lower(made != rack.variants.end() ? made->second.first : weapon);
}

// What that accessory paints on that weapon: what is said of the two together comes first.
Textures texturesOn(const Rack& rack, const std::string& weapon, const Accessory& accessory)
{
    const auto together = rack.textures.find(ownerOf(rack, weapon) + " " + lower(accessory.name));
    Textures all = together != rack.textures.end() ? together->second : Textures();
    all.insert(all.end(), accessory.textures.begin(), accessory.textures.end());
    return all;
}

std::string added(const std::string& a, const std::string& b)
{
    double first[4] = {}, second[4] = {};
    if (numbersOf(a, first) < 3 || numbersOf(b, second) < 3)
        return b;
    return written(first[0] + second[0]) + "/" + written(first[1] + second[1]) + "/" + written(first[2] + second[2]);
}

// The mod has it like that, or each of them that is not on what it has says what it changes.
bool canBeHad(const Rack& rack, const std::string& weapon, const std::vector<std::string>& accessories)
{
    std::vector<std::string> left;
    startOf(rack, weapon, accessories, left);
    for (const std::string& name : left)
    {
        const Accessory* const one = accessoryOf(rack, name);
        if (!one || (one->changes.empty() && one->rays.empty() && one->hung.empty() && one->weapons.empty() && !one->view.there && texturesOn(rack, weapon, *one).empty()))
            return false;
    }
    return true;
}

// ---- the text of a weapon

// Where the lines about the child that is named in line `at` end.
std::size_t endOfChild(const std::vector<std::string>& lines, std::size_t at)
{
    for (++at; at < lines.size() && (isCommand(lines[at], "ObjectTemplate.setPosition") || isCommand(lines[at], "ObjectTemplate.setRotation")); ++at)
        ;
    return at;
}

void apply(const Change& change, std::vector<std::string>& lines, std::vector<std::string>& last)
{
    if (change.kind == Change::Line)
        last.push_back(change.what);
    else if (change.kind == Change::Part)
    {
        last.push_back("ObjectTemplate.addTemplate " + change.what);
        if (!change.place.empty())
            last.push_back("ObjectTemplate.setPosition " + change.place);
    }
    else if (change.kind == Change::Replace)
        for (std::string& line : lines)
            line = replaced(line, change.what, change.with);
    else if (change.kind == Change::Swap)
    {
        bool found = false;
        for (std::size_t i = 0; i < lines.size(); ++i)
        {
            const std::vector<std::string> words = wordsOf(lines[i]);
            if (words.size() < 2 || !same(words[0], "ObjectTemplate.addTemplate") || !same(words[1], change.what))
                continue;
            found = true;
            const std::size_t end = endOfChild(lines, i);
            if (change.with.empty())
            {
                lines.erase(lines.begin() + i, lines.begin() + end);
                --i;
                continue;
            }
            lines[i] = "ObjectTemplate.addTemplate " + change.with;
            if (change.place.empty())
                continue;
            lines.erase(lines.begin() + i + 1, lines.begin() + end);
            lines.insert(lines.begin() + i + 1, "ObjectTemplate.setPosition " + change.place);
        }
        if (!found && !change.with.empty())
        {
            last.push_back("ObjectTemplate.addTemplate " + change.with);
            if (!change.place.empty())
                last.push_back("ObjectTemplate.setPosition " + change.place);
        }
    }
    else
    {
        const std::string property = "ObjectTemplate." + change.what;
        double factor = 0.0;
        if (factorOf(change.with, factor))
        {
            bool found = false;
            for (std::string& line : lines)
            {
                const std::vector<std::string> words = wordsOf(line);
                if (words.empty() || !same(words[0], property))
                    continue;
                found = true;
                line = words[0] + " " + scaledWords(line.substr(line.find(words[0]) + words[0].size()), factor);
            }
            if (!found)
                last.push_back("scale " + property + " " + written(factor));
            return;
        }
        // "addZoomFactor" and the like take one value at a time
        std::vector<std::string> fresh;
        if (lower(change.what.substr(change.what.rfind('.') + 1)).compare(0, 3, "add") == 0)
            for (const std::string& value : wordsOf(change.with))
                fresh.push_back(property + " " + value);
        else
            fresh.push_back(property + " " + change.with);
        bool found = false;
        for (std::size_t i = 0; i < lines.size();)
            if (!isCommand(lines[i], property.c_str()))
                ++i;
            else
            {
                lines.erase(lines.begin() + i);
                if (found)
                    continue;
                found = true;
                lines.insert(lines.begin() + i, fresh.begin(), fresh.end());
                i += fresh.size();
            }
        if (!found)
            last.insert(last.end(), fresh.begin(), fresh.end());
    }
}

} // anonymous namespace

std::string scaledWords(const std::string& words, double factor)
{
    std::string all;
    for (const std::string& word : wordsOf(words))
        all += (all.empty() ? "" : " ") + scaled(word, factor);
    return all;
}

static const char* const kRayWords = "where it comes out, right/up/ahead in metres, is needed; then a colour, how far it goes in metres and, of a lamp, its cone in degrees can follow; four at most";
static const char* const kViewWords = "night, which a gain and a colour can follow, or two scripts, one to begin and one to end it, are needed";

void readAccessories(const std::string& text, Rack& rack, std::vector<std::string>& complaints)
{
    int number = 0;
    int current = -1;                           // in rack.accessories
    bool refused = false;                       // the lines about one that was refused go with it
    for (const std::string& line : linesOf(text))
    {
        ++number;
        const std::vector<std::string> words = wordsOf(line);
        if (words.empty() || same(words[0], "rem"))
            continue;
        const auto complain = [&](const std::string& why) { complaints.push_back("line " + std::to_string(number) + ": " + why); };
        const std::string command = lower(words[0]);
        const std::size_t given = words.size() - 1;
        if (command == "accessorytemplate.create")
        {
            current = -1;
            refused = true;
            if (given < 2)
                complain("a name and a type are needed");
            else if (words[1].find(kBetween) != std::string::npos || words[1].find_first_of("+ \t/\\\"") != std::string::npos)
                complain(words[1] + " is no name for an accessory");
            else if (accessoryOf(rack, words[1]))
                complain(words[1] + " is there already");
            else
            {
                Accessory one = Accessory();
                one.name = words[1];
                one.type = words[2];
                one.title = words[1];
                rack.accessories.push_back(one);
                current = static_cast<int>(rack.accessories.size()) - 1;
                refused = false;
            }
        }
        else if (command == "weapontemplate.rail")
        {
            const Rail rail = { given > 1 ? words[2] : std::string(), given > 2 ? words[3] : std::string(), given > 3 ? words[4] : std::string() };
            double at[4];
            if (given < 3)
                complain("a weapon, a type and a rail are needed");
            else if (!rail.place.empty() && numbersOf(rail.place, at) < 3)
                complain(rail.place + " is no place: right/up/ahead in metres");
            else
                rack.rails[lower(words[1])].push_back(rail);
        }
        else if (command == "weapontemplate.place" || command == "weapontemplate.eyepoint")
        {
            const bool place = command == "weapontemplate.place";
            const std::string where = given > (place ? 2u : 1u) ? words[place ? 3 : 2] : std::string();
            double at[4];
            if (numbersOf(where, at) < 3)
                complain(place ? "a weapon, an accessory and its place, right/up/ahead in metres, are needed"
                               : "a weapon and the place of the eye behind its sights, right/up/ahead in metres and how far its nose points up, are needed");
            else if (place)
                rack.places[lower(words[1]) + " " + lower(words[2])] = where;
            else
                rack.eyes[lower(words[1])] = where;
        }
        else if (command == "weapontemplate.dot")
        {
            if (given < 5 || !dotOf(words, 2, rack.dots[lower(words[1])]))
                complain("a weapon, a picture, the middle of the glass, half of its size in metres and the size of the picture in degrees are needed; four pictures at most");
        }
        else if (command == "weapontemplate.laser" || command == "weapontemplate.lamp")
        {
            if (given < 2 || !rayOf(words, 2, command == "weapontemplate.lamp", rack.rays[lower(words[1])]))
                complain(std::string("a weapon and ") + kRayWords);
        }
        else if (command == "weapontemplate.effect")
        {
            if (given < 3 || !hungOf(words, 2, rack.hung[lower(words[1])]))
                complain(std::string("a weapon, ") + kHungWords);
        }
        else if (command == "weapontemplate.view")
        {
            if (given < 2 || !viewOf(words, 2, rack.views[lower(words[1])]))
                complain(std::string("a weapon and ") + kViewWords);
        }
        else if (command == "weapontemplate.texture")
        {
            if (given < 4)
                complain("a weapon, an accessory and two textures, the one of the mesh and the one to have instead, are needed");
            else
                rack.textures[lower(words[1]) + " " + lower(words[2])].push_back(std::make_pair(words[3], words[4]));
        }
        else if (command == "weapontemplate.geometry")
        {
            if (given < 3)
                complain("a weapon, a type and a mesh are needed");
            else
                rack.bare[lower(words[1]) + " " + lower(words[2])] = words[3];
        }
        else if (command == "weapontemplate.hide")
        {
            double from[4], to[4];
            if (given < 4 || numbersOf(words[3], from) != 3 || numbersOf(words[4], to) != 3)
                complain("a weapon, a type and two corners of a box, right/up/ahead in metres, are needed");
            else
            {
                std::string low, high;          // whichever corners they are
                for (int i = 0; i < 3; ++i)
                {
                    low += (i ? "/" : "") + written(std::min(from[i], to[i]));
                    high += (i ? "/" : "") + written(std::max(from[i], to[i]));
                }
                rack.hidden[lower(words[1]) + " " + lower(words[2])].push_back(std::make_pair(low, high));
            }
        }
        else if (command == "weapontemplate.variant")
        {
            if (given < 3)
                complain("a weapon, its accessories and the weapon that is both are needed");
            else
            {
                rack.ready[keyOf(words[1], partsOf(words[2]))] = words[3];
                rack.variants.insert(std::make_pair(lower(words[3]), std::make_pair(words[1], partsOf(words[2]))));
            }
        }
        else if (command.compare(0, 18, "accessorytemplate.") != 0)
            complain(words[0] + " is not known here");
        else if (current < 0)
        {
            if (!refused)
                complain("of which accessory?");
        }
        else
        {
            Accessory& one = rack.accessories[current];
            const std::string what = command.substr(18);
            Change change;
            change.kind = Change::Set;
            if (what == "title" && given >= 1)
                one.title = words[1];
            else if (what == "icon" && given >= 1)
                one.icon = words[1];
            else if (what == "eye" && given >= 1)
                one.eye = words[1];
            else if (what == "eyepoint" && given >= 1)
                one.eyePoint = words[1];
            else if (what == "dot" && given >= 4)
            {
                if (!dotOf(words, 1, one.dots))
                    complain("a picture, the middle of the glass, half of its size in metres and the size of the picture in degrees are needed; four pictures at most");
            }
            else if (what == "laser" || what == "lamp")
            {
                if (!rayOf(words, 1, what == "lamp", one.rays))
                    complain(kRayWords);
            }
            else if (what == "effect")
            {
                if (!hungOf(words, 1, one.hung))
                    complain(kHungWords);
            }
            else if (what == "view")
            {
                if (!viewOf(words, 1, one.view))
                    complain(kViewWords);
            }
            else if (what == "weapon" && given >= 1)
                one.weapons.push_back(words[1]);
            else if (what == "texture" && given >= 2)
                one.textures.push_back(std::make_pair(words[1], words[2]));
            else if (what == "fits" && given >= 1)
                one.rails.push_back(words[1]);
            else if (what == "set" && given >= 2)
            {
                change.what = words[1];
                for (std::size_t i = 2; i < words.size(); ++i)
                    change.with += (i > 2 ? " " : "") + words[i];
                one.changes.push_back(change);
            }
            else if (what == "replace" && given >= 2)
            {
                change.kind = Change::Replace;
                change.what = words[1];
                change.with = words[2];
                one.changes.push_back(change);
            }
            else if (what == "swap" && given >= 2)
            {
                change.kind = Change::Swap;
                change.what = words[1];
                change.with = same(words[2], "none") ? std::string() : words[2];
                change.place = given >= 3 ? words[3] : std::string();
                one.changes.push_back(change);
            }
            else if (what == "part" && given >= 1)
            {
                change.kind = Change::Part;
                change.what = words[1];
                change.place = given >= 2 ? words[2] : std::string();
                one.changes.push_back(change);
            }
            else if (what == "line" && given >= 1)
            {
                change.kind = Change::Line;
                const std::string::size_type at = lower(line).find("line");
                change.what = line.substr(line.find_first_not_of(" \t", at + 4));
                one.changes.push_back(change);
            }
            else
                complain(words[0] + (given ? " is not known here, or needs more" : " needs more"));
        }
    }
}

const Accessory* accessoryOf(const Rack& rack, const std::string& name)
{
    for (const Accessory& one : rack.accessories)
        if (same(one.name, name))
            return &one;
    return 0;
}

unsigned int printOf(const Rack& rack)
{
    unsigned int print = 2166136261u;
    const auto add = [&](const std::string& text) {
        for (const char letter : text + "\n")
            print = (print ^ static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(letter)))) * 16777619u; };
    const auto three = [](const double (&numbers)[3]) { return " " + written(numbers[0]) + "/" + written(numbers[1]) + "/" + written(numbers[2]); };
    const auto shine = [&](const std::string& of, const std::vector<Ray>& rays) {
        for (const Ray& ray : rays)
            add(of + (ray.lamp ? " lamp" : " laser") + three(ray.from) + three(ray.colour) + " " + written(ray.reach) + " " + written(ray.wide) + (ray.infrared ? " infrared" : "")); };
    const auto hangs = [&](const std::string& of, const std::vector<Hung>& hung) {
        for (const Hung& effect : hung)
            add(of + " effect " + effect.effect + three(effect.from) + " " + std::to_string(static_cast<int>(effect.when))); };
    const auto look = [&](const std::string& of, const View& view) {
        if (view.there)
            add(of + (view.night ? " night " + written(view.gain) + three(view.colour) : " " + view.on + " " + view.off)); };
    const auto paint = [&](const std::string& of, const Textures& textures) {
        for (const auto& texture : textures)
            add(of + " " + texture.first + " " + texture.second); };
    for (const Accessory& one : rack.accessories)
    {
        add(one.name + " " + one.type + " " + one.eye + " " + one.eyePoint);
        for (const std::string& rail : one.rails)
            add(rail);
        for (const Change& change : one.changes)
            add(std::to_string(change.kind) + " " + change.what + " " + change.with + " " + change.place);
        shine(one.name, one.rays);
        hangs(one.name, one.hung);
        look(one.name, one.view);
        paint(one.name, one.textures);
        for (const std::string& weapon : one.weapons)
            add(one.name + " brings " + weapon);
    }
    for (const auto& weapon : rack.rays)
        shine(weapon.first, weapon.second);
    for (const auto& weapon : rack.hung)
        hangs(weapon.first, weapon.second);
    for (const auto& weapon : rack.views)
        look(weapon.first, weapon.second);
    for (const auto& both : rack.textures)
        paint(both.first, both.second);
    for (const auto& weapon : rack.rails)
        for (const Rail& rail : weapon.second)
            add(weapon.first + " " + rail.type + " " + rail.rail + " " + rail.place);
    for (const auto& place : rack.places)
        add(place.first + " " + place.second);
    for (const auto& eye : rack.eyes)
        add(eye.first + " " + eye.second);
    for (const auto& ready : rack.ready)
        add(ready.first + " " + ready.second);
    for (const auto& bare : rack.bare)
        add(bare.first + " " + bare.second);
    for (const auto& hidden : rack.hidden)
        for (const std::pair<std::string, std::string>& box : hidden.second)
            add(hidden.first + " " + box.first + " " + box.second);
    return print;
}

const char* const kNothing = "none";

bool isVariant(const Rack& rack, const std::string& weapon, std::string& base, std::vector<std::string>& with)
{
    const auto known = rack.variants.find(lower(weapon));
    if (known == rack.variants.end() || same(known->second.first, weapon))
        return false;
    base = known->second.first;
    with = known->second.second;
    return true;
}

std::vector<const Accessory*> fitting(const Rack& rack, const std::string& weapon)
{
    std::string base;
    std::vector<std::string> with;
    if (isVariant(rack, weapon, base, with) && rack.rails.find(lower(weapon)) == rack.rails.end())
        return fitting(rack, base);
    std::vector<const Accessory*> all;
    const auto rails = rack.rails.find(lower(weapon));
    const std::string before = lower(weapon) + kBetween;
    for (const Accessory& one : rack.accessories)
    {
        bool fits = false;
        if (rails != rack.rails.end())
            for (const Rail& rail : rails->second)
                fits = fits || (same(rail.type, one.type) && named(one.rails, rail.rail));
        for (auto made = rack.ready.lower_bound(before); !fits && made != rack.ready.end() && made->first.compare(0, before.size(), before) == 0; ++made)
            fits = (made->first + kBetween).find(kBetween + lower(one.name) + kBetween, lower(weapon).size()) != std::string::npos;
        if (fits)
            all.push_back(&one);
    }
    return all;
}

std::vector<std::string> worn(const Rack& rack, const std::string& weapon, const std::vector<std::string>& choice)
{
    std::string base;
    std::vector<std::string> with;
    if (!isVariant(rack, weapon, base, with))
        return chosen(rack, weapon, choice);
    if (choice.empty())
        return with;
    return choice.size() == 1 && same(choice[0], kNothing) ? std::vector<std::string>() : chosen(rack, base, choice);
}

std::vector<std::string> choiceFor(const Rack& rack, const std::string& weapon, const std::vector<std::string>& worn)
{
    std::string base;
    std::vector<std::string> with;
    if (!isVariant(rack, weapon, base, with))
        return chosen(rack, weapon, worn);
    const std::vector<std::string> can = chosen(rack, base, worn);
    if (keyOf(base, can) == keyOf(base, with))
        return std::vector<std::string>();
    return can.empty() ? std::vector<std::string>(1, kNothing) : can;
}

std::vector<std::string> chosen(const Rack& rack, const std::string& weapon, const std::vector<std::string>& wanted)
{
    std::string base;
    std::vector<std::string> with;
    if (!wanted.empty() && isVariant(rack, weapon, base, with))
    {
        const std::vector<std::string> can = chosen(rack, base, wanted);
        return can.empty() && !named(wanted, kNothing) ? can : choiceFor(rack, weapon, can);
    }
    const std::vector<const Accessory*> fits = fitting(rack, weapon);
    std::vector<const Accessory*> taken;
    for (const std::string& name : wanted)
        for (const Accessory* const one : fits)
            if (same(one->name, name)
                && std::find_if(taken.begin(), taken.end(), [&](const Accessory* before) { return same(before->type, one->type); }) == taken.end())
                taken.push_back(one);
    const auto inOrder = [&](const std::vector<const Accessory*>& some) {
        std::vector<std::string> names;
        for (const Accessory* const one : fits)
            if (std::find(some.begin(), some.end(), one) != some.end())
                names.push_back(one->name);
        return names; };
    std::vector<const Accessory*> first = taken, each;
    while (!canBeHad(rack, weapon, inOrder(first)))
        first.pop_back();
    // Or without what cannot be had, whatever comes after it.
    for (const Accessory* const one : taken)
    {
        each.push_back(one);
        if (!canBeHad(rack, weapon, inOrder(each)))
            each.pop_back();
    }
    return inOrder(each.size() > first.size() ? each : first);
}

std::vector<std::string> pressed(const Rack& rack, const std::string& weapon, const std::vector<std::string>& on, const std::string& accessory)
{
    std::string base = weapon;
    std::vector<std::string> with, wanted;
    isVariant(rack, weapon, base, with);
    const bool goes = named(on, accessory);
    if (!goes)
        wanted.push_back(accessory);                            // the first of its type counts
    for (const std::string& one : on)
        if (!same(one, accessory))
            wanted.push_back(one);
    const std::vector<std::string> can = chosen(rack, base, wanted);
    if (goes || named(can, accessory))
        return can;
    std::vector<std::string> nearest;
    int most = -1;
    const std::string before = lower(base) + kBetween;
    for (auto made = rack.ready.lower_bound(before); made != rack.ready.end() && made->first.compare(0, before.size(), before) == 0; ++made)
    {
        std::vector<std::string> together;
        int stay = 0;
        for (const Accessory& one : rack.accessories)
            if ((made->first + kBetween).find(kBetween + lower(one.name) + kBetween, lower(base).size()) != std::string::npos)
            {
                together.push_back(one.name);
                stay += named(on, one.name) ? 1 : 0;
            }
        if (!named(together, accessory) || stay < most || (stay == most && together.size() >= nearest.size()))
            continue;
        nearest = together;
        most = stay;
    }
    return nearest;
}

std::vector<std::string> drawnFor(const Rack& rack, const std::string& weapon, const std::function<int(int)>& dice)
{
    std::string base;
    std::vector<std::string> with;
    if (isVariant(rack, weapon, base, with))
        return chosen(rack, weapon, drawnFor(rack, base, dice));
    std::vector<std::vector<std::string>> types;
    std::vector<std::string> names, wanted;
    for (const Accessory* const one : fitting(rack, weapon))
    {
        const std::size_t at = std::find_if(names.begin(), names.end(), [&](const std::string& name) { return same(name, one->type); }) - names.begin();
        if (at == names.size())
        {
            names.push_back(one->type);
            types.push_back(std::vector<std::string>());
        }
        types[at].push_back(one->name);
    }
    for (const std::vector<std::string>& type : types)
    {
        const int side = dice(static_cast<int>(type.size()) + 2);
        if (side >= 2)
            wanted.push_back(type[side - 2]);
    }
    return chosen(rack, weapon, wanted);
}

// The origin of the accessory on the weapon: the mod says it for the two, or for the rail.
static std::string placeOn(const Rack& rack, const std::string& weapon, const Accessory& accessory)
{
    const auto own = rack.places.find(ownerOf(rack, weapon) + " " + lower(accessory.name));
    if (own != rack.places.end())
        return own->second;
    const auto rails = rack.rails.find(ownerOf(rack, weapon));
    if (rails != rack.rails.end())
        for (const Rail& rail : rails->second)
            if (same(rail.type, accessory.type) && named(accessory.rails, rail.rail) && !rail.place.empty())
                return rail.place;
    return std::string();
}

std::string aimedWith(const Rack& rack, const std::string& weapon, const Accessory& accessory)
{
    if (!accessory.eye.empty())
        return accessory.eye;
    const auto own = rack.eyes.find(lower(weapon));
    double eye[4] = {}, point[4] = {}, place[4] = {};
    if (own == rack.eyes.end() || numbersOf(accessory.eyePoint, point) < 3 || numbersOf(own->second, eye) < 3)
        return std::string();
    numbersOf(placeOn(rack, weapon, accessory), place);
    // Aiming with its own sights brings his eye to `eye`; with this on it, it has to come to `place` and `point`, and straight behind it.
    std::string text;
    for (int i = 0; i < 3; ++i)
        text += written(eye[i] - place[i] - point[i]) + "/";
    return text + written(eye[3]);
}

std::vector<Dot> dotsWith(const Rack& rack, const std::string& weapon, const std::vector<std::string>& accessories, double& up, const std::string& mesh)
{
    const std::string shown = lower(mesh.empty() ? weapon : mesh);
    double own[4] = {}, moved[4] = {}, place[4] = {};
    const auto eye = rack.eyes.find(shown);
    const bool known = eye != rack.eyes.end() && numbersOf(eye->second, own) == 4;
    std::vector<Dot> dots;
    for (const std::string& name : accessories)
    {
        const Accessory* const one = accessoryOf(rack, name);
        if (!one || one->dots.empty())
            continue;
        dots = one->dots;
        if (numbersOf(placeOn(rack, weapon, *one), place) >= 3)
            for (Dot& dot : dots)
                for (int i = 0; i < 3; ++i)
                    dot.glass[i] += place[i];
        numbersOf(aimedWith(rack, weapon, *one), moved);
        break;
    }
    const auto its = rack.dots.find(shown);
    if (dots.empty() && its != rack.dots.end())
        dots = its->second;
    up = known ? own[3] - moved[3] : 0.0;
    return dots;
}

std::vector<Hung> hungWith(const Rack& rack, const std::string& weapon, const std::vector<std::string>& accessories, const std::string& mesh)
{
    std::vector<Hung> hung;
    for (const std::string& name : accessories)
        if (const Accessory* const one = accessoryOf(rack, name))
        {
            double place[4] = {};
            numbersOf(placeOn(rack, weapon, *one), place);
            for (Hung effect : one->hung)
            {
                for (int i = 0; i < 3; ++i)
                    effect.from[i] += place[i];
                hung.push_back(effect);
            }
        }
    std::vector<std::string> meshes(1, lower(weapon));
    if (!mesh.empty() && !same(mesh, weapon))
        meshes.push_back(lower(mesh));
    for (const std::string& one : meshes)
    {
        const auto own = rack.hung.find(one);
        if (own != rack.hung.end())
            hung.insert(hung.end(), own->second.begin(), own->second.end());
    }
    if (hung.size() > kMostHung)
        hung.resize(kMostHung);
    return hung;
}

std::vector<Ray> raysWith(const Rack& rack, const std::string& weapon, const std::vector<std::string>& accessories, const std::string& mesh)
{
    std::vector<Ray> rays;
    for (const std::string& name : accessories)
        if (const Accessory* const one = accessoryOf(rack, name))
        {
            double place[4] = {};
            numbersOf(placeOn(rack, weapon, *one), place);
            for (Ray ray : one->rays)
            {
                for (int i = 0; i < 3; ++i)
                    ray.from[i] += place[i];
                rays.push_back(ray);
            }
        }
    std::vector<std::string> meshes(1, lower(weapon));
    if (!mesh.empty() && !same(mesh, weapon))
        meshes.push_back(lower(mesh));
    for (const std::string& one : meshes)
    {
        const auto own = rack.rays.find(one);
        if (own != rack.rays.end())
            rays.insert(rays.end(), own->second.begin(), own->second.end());
    }
    if (rays.size() > kMostRays)
        rays.resize(kMostRays);
    return rays;
}

bool viewWith(const Rack& rack, const std::string& weapon, const std::vector<std::string>& accessories, View& view, const std::string& mesh)
{
    const auto own = rack.views.find(lower(mesh.empty() ? weapon : mesh));
    view = own != rack.views.end() ? own->second : View();
    for (const std::string& name : accessories)
        if (const Accessory* const one = accessoryOf(rack, name))
            if (one->view.there)
                view = one->view;
    return view.there;
}

std::string accessoryInName(const Rack& rack, const std::string& weapon, const std::string& base)
{
    const std::string name = lower(weapon), before = lower(base) + '_';
    if (base.empty() || name.size() <= before.size() || name.compare(0, before.size(), before) != 0)
        return std::string();
    const Accessory* const one = accessoryOf(rack, name.substr(before.size()));
    return one ? one->name : std::string();
}

std::string variantName(const std::string& weapon, const std::vector<std::string>& accessories)
{
    std::string name = weapon;
    for (const std::string& one : accessories)
        name += kBetween + one;
    return name;
}

std::string startOf(const Rack& rack, const std::string& weapon, const std::vector<std::string>& accessories, std::vector<std::string>& left)
{
    left = accessories;
    std::string start = weapon;
    const std::string before = lower(weapon) + kBetween;
    for (auto made = rack.ready.lower_bound(before); made != rack.ready.end() && made->first.compare(0, before.size(), before) == 0; ++made)
    {
        const auto has = rack.variants.find(lower(made->second));
        if (has == rack.variants.end())
            continue;
        std::vector<std::string> rest;
        for (const std::string& one : accessories)
            if (!named(has->second.second, one))
                rest.push_back(one);
        if (rest.size() + has->second.second.size() != accessories.size() || rest.size() >= left.size())
            continue;                           // it has something that is not wanted, or fewer of them
        left = rest;
        start = made->second;
    }
    return start;
}

std::string readyMade(const Rack& rack, const std::string& weapon, const std::vector<std::string>& accessories)
{
    const auto made = accessories.empty() ? rack.ready.end() : rack.ready.find(keyOf(weapon, accessories));
    return made == rack.ready.end() ? std::string() : made->second;
}

std::string meshText(const Rack& rack, const std::string& weapon, const std::string& text, const std::vector<std::string>& accessories, std::string& name)
{
    name.clear();
    std::vector<std::pair<std::string, std::string>> boxes;
    std::string ending;
    for (const std::string& one : accessories)
    {
        const Accessory* const accessory = accessoryOf(rack, one);
        if (!accessory)
            continue;
        const auto hidden = rack.hidden.find(ownerOf(rack, weapon) + " " + lower(accessory->type));
        if (hidden == rack.hidden.end())
            continue;
        boxes.insert(boxes.end(), hidden->second.begin(), hidden->second.end());
        ending += kBetween + lower(accessory->type);
    }
    if (boxes.empty())
        return std::string();
    std::string mesh, fresh;
    for (const std::string& line : linesOf(text))
        if (isCommand(line, "ObjectTemplate.geometry") && wordsOf(line).size() > 1 && mesh.empty())
            mesh = wordsOf(line)[1];
    bool own = false;                           // the lines about that mesh: how far away it gets simpler, how much it shines
    for (const std::string& line : linesOf(text))
    {
        const std::vector<std::string> words = wordsOf(line);
        if (words.empty() || lower(words[0]).compare(0, 17, "geometrytemplate.") != 0)
            continue;
        if (same(words[0], "GeometryTemplate.create") || same(words[0], "GeometryTemplate.active") || same(words[0], "GeometryTemplate.activeSafe"))
            own = words.size() > 1 && same(words.back(), mesh);
        else if (own)
            fresh += line + "\n";
    }
    if (mesh.empty())
        return std::string();
    name = mesh + ending;
    std::string all = "GeometryTemplate.create BundledMesh " + name + "\nGeometryTemplate.meshOf " + mesh + "\n" + fresh;
    for (const std::pair<std::string, std::string>& box : boxes)
        all += "GeometryTemplate.hideBox " + box.first + " " + box.second + "\n";
    return all;
}

std::vector<std::string> weaponsWith(const Rack& rack, const std::vector<std::string>& accessories)
{
    std::vector<std::string> weapons;
    for (const std::string& name : accessories)
        if (const Accessory* const one = accessoryOf(rack, name))
            weapons.insert(weapons.end(), one->weapons.begin(), one->weapons.end());
    return weapons;
}

bool isHeavy(const Rack& rack, const std::string& weapon, const Accessory& accessory)
{
    const std::string both = ownerOf(rack, weapon) + " " + lower(accessory.type);
    return !accessory.changes.empty() || rack.hidden.count(both) != 0 || rack.bare.count(both) != 0;
}

std::string paintText(const Rack& rack, const std::string& weapon, const std::vector<std::string>& accessories, const std::string& name)
{
    std::string all;
    for (const std::string& one : accessories)
        if (const Accessory* const accessory = accessoryOf(rack, one))
            for (const auto& texture : texturesOn(rack, weapon, *accessory))
                all += "GeometryTemplate.paint " + name + " " + texture.first + " " + texture.second + "\n";
    return all;
}

std::string swatchOf(const Rack& rack, const std::string& weapon, const std::string& accessory)
{
    const Accessory* const one = accessoryOf(rack, accessory);
    std::string first;
    if (one)
        for (const auto& texture : texturesOn(rack, weapon, *one))
        {
            const bool others = lower(texture.first).compare(0, 3, "3p_") == 0;         // on the mesh that the others see
            if (first.empty() || !others)
                first = texture.second;
            if (!others)
                break;
        }
    return first;
}

std::string variantText(const Rack& rack, const std::string& weapon, const std::string& text, const std::vector<std::string>& accessories,
                        const std::function<bool(const std::string& name)>& there, bool meshes)
{
    std::vector<const Accessory*> all;
    std::vector<std::string> names;
    for (const std::string& name : accessories)
        if (const Accessory* const one = accessoryOf(rack, name))
        {
            all.push_back(one);
            names.push_back(one->name);
        }
    if (all.empty())
        return text;

    // The weapon, and the templates that its files make beside it: sounds, mostly.
    struct Block { std::string name; std::vector<std::string> lines, by; };
    std::vector<std::string> own, last;
    std::vector<Block> others;
    std::string kind = "GenericFireArm";
    int now = -1;                               // in others; -1: the weapon
    for (const std::string& line : linesOf(text))
    {
        if (line.find_first_not_of(" \t") == std::string::npos || isCommand(line, "rem") || lower(line.substr(line.find_first_not_of(" \t"), 17)) == "geometrytemplate.")
            continue;
        const std::vector<std::string> words = wordsOf(line);
        const bool made = words.size() > 2 && (same(words[0], "ObjectTemplate.create") || same(words[0], "ObjectTemplate.activeSafe"));
        const bool again = words.size() > 1 && same(words[0], "ObjectTemplate.active");
        if (made || again)
        {
            const std::string& name = words[made ? 2 : 1];
            now = -1;
            for (std::size_t i = 0; i < others.size(); ++i)
                if (same(others[i].name, name))
                    now = static_cast<int>(i);
            if (made && same(name, weapon))
                kind = words[1];
            else if (now < 0 && !same(name, weapon))
            {
                const Block one = { name, std::vector<std::string>(), std::vector<std::string>() };
                others.push_back(one);
                now = static_cast<int>(others.size()) - 1;
            }
        }
        (now < 0 ? own : others[now].lines).push_back(line);
    }

    std::string cut;
    if (meshes)
        meshText(rack, weapon, text, names, cut);
    for (std::string& line : own)
        if (!cut.empty() && isCommand(line, "ObjectTemplate.geometry"))
            line = "ObjectTemplate.geometry " + cut;
    for (const Accessory* const one : all)
    {
        const auto bare = rack.bare.find(ownerOf(rack, weapon) + " " + lower(one->type));
        for (std::string& line : own)
            if (bare != rack.bare.end() && isCommand(line, "ObjectTemplate.geometry") && wordsOf(line).size() > 1 && same(wordsOf(line)[1], weapon))
                line = "ObjectTemplate.geometry " + bare->second;
        const std::string place = placeOn(rack, weapon, *one);
        for (const Change& told : one->changes)
        {
            Change change = told;
            if (change.kind == Change::Part && !place.empty())
                change.place = change.place.empty() ? place : added(place, change.place);
            apply(change, own, last);
            for (Block& other : others)
            {
                const std::vector<std::string> before = other.lines;
                for (std::string& line : other.lines)
                    if (change.kind == Change::Replace)
                        line = replaced(line, change.what, change.with);
                if (other.lines != before && !named(other.by, one->name))
                    other.by.push_back(one->name);
            }
        }
    }
    // One that has another below it changes with that one.
    for (bool more = true; more;)
    {
        more = false;
        for (Block& other : others)
            for (const std::string& line : other.lines)
                for (const Block& below : others)
                    if (isCommand(line, "ObjectTemplate.addTemplate") && wordsOf(line).size() > 1 && same(wordsOf(line)[1], below.name))
                        for (const std::string& name : below.by)
                            if (!named(other.by, name))
                            {
                                other.by.push_back(name);
                                more = true;
                            }
    }

    // What an accessory leaves as it is stays the weapon's. What it changes is named after those that change it, and so is the same one
    // with whatever else is on the weapon: the game loads meshes and sounds with the level only, and has it by then.
    std::map<std::string, std::string> fresh;
    fresh[lower(weapon)] = variantName(weapon, names);
    for (Block& other : others)
    {
        if (other.by.empty())
            continue;
        const std::string changed = replaced(other.name, weapon, variantName(weapon, other.by));
        fresh[lower(other.name)] = changed != other.name ? changed : variantName(other.name, other.by);
    }
    const auto renamed = [&](const std::string& line) {
        const std::vector<std::string> words = wordsOf(line);
        const bool two = words.size() > 2 && (same(words[0], "ObjectTemplate.create") || same(words[0], "ObjectTemplate.activeSafe"));
        const bool one = words.size() > 1 && (same(words[0], "ObjectTemplate.active") || same(words[0], "ObjectTemplate.addTemplate"));
        const auto name = two || one ? fresh.find(lower(words[two ? 2 : 1])) : fresh.end();
        return name == fresh.end() ? line : words[0] + (two ? " " + words[1] : std::string()) + " " + name->second;
    };
    std::string whole;
    for (const std::string& line : own)
        whole += renamed(line) + "\n";
    for (const Block& other : others)
        if (!other.by.empty() && !(there && there(fresh[lower(other.name)])))
            for (const std::string& line : other.lines)
                whole += renamed(line) + "\n";
    if (!last.empty())
        whole += "ObjectTemplate.activeSafe " + kind + " " + fresh[lower(weapon)] + "\n";
    for (const std::string& line : last)
        whole += line + "\n";
    return whole;
}

} // namespace kits
} // namespace hfe
} // namespace dice
