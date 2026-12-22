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

// The mod has it like that, or each of them says what it changes.
bool canBeHad(const Rack& rack, const std::string& weapon, const std::vector<std::string>& accessories)
{
    if (accessories.empty() || !readyMade(rack, weapon, accessories).empty())
        return true;
    for (const std::string& name : accessories)
    {
        const Accessory* const one = accessoryOf(rack, name);
        if (!one || one->changes.empty())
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
                Accessory one;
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
            if (given < 3)
                complain("a weapon, a type and a rail are needed");
            else
                rack.rails[lower(words[1])].push_back(std::make_pair(words[2], words[3]));
        }
        else if (command == "weapontemplate.geometry")
        {
            if (given < 3)
                complain("a weapon, a type and a mesh are needed");
            else
                rack.bare[lower(words[1]) + " " + lower(words[2])] = words[3];
        }
        else if (command == "weapontemplate.variant")
        {
            if (given < 3)
                complain("a weapon, its accessories and the weapon that is both are needed");
            else
                rack.ready[keyOf(words[1], partsOf(words[2]))] = words[3];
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
    for (const Accessory& one : rack.accessories)
    {
        add(one.name + " " + one.type + " " + one.eye);
        for (const std::string& rail : one.rails)
            add(rail);
        for (const Change& change : one.changes)
            add(std::to_string(change.kind) + " " + change.what + " " + change.with + " " + change.place);
    }
    for (const auto& weapon : rack.rails)
        for (const std::pair<std::string, std::string>& rail : weapon.second)
            add(weapon.first + " " + rail.first + " " + rail.second);
    for (const auto& ready : rack.ready)
        add(ready.first + " " + ready.second);
    for (const auto& bare : rack.bare)
        add(bare.first + " " + bare.second);
    return print;
}

std::vector<const Accessory*> fitting(const Rack& rack, const std::string& weapon)
{
    std::vector<const Accessory*> all;
    const auto rails = rack.rails.find(lower(weapon));
    const std::string before = lower(weapon) + kBetween;
    for (const Accessory& one : rack.accessories)
    {
        bool fits = false;
        if (rails != rack.rails.end())
            for (const std::pair<std::string, std::string>& rail : rails->second)
                fits = fits || (same(rail.first, one.type) && named(one.rails, rail.second));
        for (auto made = rack.ready.lower_bound(before); !fits && made != rack.ready.end() && made->first.compare(0, before.size(), before) == 0; ++made)
            fits = (made->first + kBetween).find(kBetween + lower(one.name) + kBetween, lower(weapon).size()) != std::string::npos;
        if (fits)
            all.push_back(&one);
    }
    return all;
}

std::vector<std::string> chosen(const Rack& rack, const std::string& weapon, const std::vector<std::string>& wanted)
{
    const std::vector<const Accessory*> fits = fitting(rack, weapon);
    std::vector<const Accessory*> taken;
    for (const std::string& name : wanted)
        for (const Accessory* const one : fits)
            if (same(one->name, name)
                && std::find_if(taken.begin(), taken.end(), [&](const Accessory* before) { return same(before->type, one->type); }) == taken.end())
                taken.push_back(one);
    for (;; taken.pop_back())
    {
        std::vector<std::string> names;
        for (const Accessory* const one : fits)
            if (std::find(taken.begin(), taken.end(), one) != taken.end())
                names.push_back(one->name);
        if (canBeHad(rack, weapon, names))
            return names;
    }
}

std::vector<std::string> drawnFor(const Rack& rack, const std::string& weapon, const std::function<int(int)>& dice)
{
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

std::string variantName(const std::string& weapon, const std::vector<std::string>& accessories)
{
    std::string name = weapon;
    for (const std::string& one : accessories)
        name += kBetween + one;
    return name;
}

std::string readyMade(const Rack& rack, const std::string& weapon, const std::vector<std::string>& accessories)
{
    const auto made = accessories.empty() ? rack.ready.end() : rack.ready.find(keyOf(weapon, accessories));
    return made == rack.ready.end() ? std::string() : made->second;
}

std::string variantText(const Rack& rack, const std::string& weapon, const std::string& text, const std::vector<std::string>& accessories,
                        const std::function<bool(const std::string& name)>& there)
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

    for (const Accessory* const one : all)
    {
        const auto bare = rack.bare.find(lower(weapon) + " " + lower(one->type));
        for (std::string& line : own)
            if (bare != rack.bare.end() && isCommand(line, "ObjectTemplate.geometry") && wordsOf(line).size() > 1 && same(wordsOf(line)[1], weapon))
                line = "ObjectTemplate.geometry " + bare->second;
        for (const Change& change : one->changes)
        {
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
