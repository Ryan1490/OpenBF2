// [CHOSEN, not recovered] See PageContents.h.
#include "PageContents.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>

namespace dice {
namespace hfe {
namespace pages {

namespace {

bool isNumber(const std::string& text, double& number)
{
    char* end = nullptr;
    number = std::strtod(text.c_str(), &end);
    return !text.empty() && end == text.c_str() + text.size() && std::isfinite(number);
}

std::vector<std::string> partsOf(const std::string& name)
{
    std::vector<std::string> parts(1);
    for (const char one : name)
        if (one == '.')
            parts.push_back(std::string());
        else
            parts.back() += one;
    return parts;
}

std::string quoted(const std::string& word)
{
    return word.empty() || word.find_first_of(" \t") != std::string::npos ? '"' + word + '"' : word;
}

// How many letters have to change for one name to become the other.
std::size_t apart(const std::string& a, const std::string& b)
{
    std::vector<std::size_t> row(b.size() + 1);
    for (std::size_t j = 0; j <= b.size(); ++j)
        row[j] = j;
    for (std::size_t i = 1; i <= a.size(); ++i)
    {
        std::size_t before = row[0];
        row[0] = i;
        for (std::size_t j = 1; j <= b.size(); ++j)
        {
            const std::size_t kept = row[j];
            row[j] = std::min(std::min(row[j] + 1, row[j - 1] + 1), before + (a[i - 1] == b[j - 1] ? 0 : 1));
            before = kept;
        }
    }
    return row[b.size()];
}

std::string listed(const std::vector<std::string>& names)
{
    std::string text;
    for (std::size_t i = 0; i < names.size(); ++i)
        text += (i == 0 ? "" : i + 1 == names.size() ? " or " : ", ") + names[i];
    return text;
}

std::string shortly(double number)
{
    std::string text = std::to_string(number);
    while (text.back() == '0')
        text.pop_back();
    if (text.back() == '.')
        text.pop_back();
    return text;
}

} // anonymous namespace

// "vehicle.boatOfMine.icon" is of the form of "vehicle.tank.icon": a mod can have kinds of its own.
std::string Contents::alikeValue(const std::string& name) const
{
    const std::vector<std::string> parts = partsOf(name);
    if (parts.size() < 3)
        return std::string();
    for (const auto& one : m_values)
    {
        const std::vector<std::string> other = partsOf(one.first);
        if (other.size() == parts.size() && lowered(other.front()) == lowered(parts.front()) && lowered(other.back()) == lowered(parts.back()))
            return one.first;
    }
    return std::string();
}

std::string Contents::alikeList(const std::string& name) const
{
    const std::vector<std::string> parts = partsOf(name);
    for (const auto& one : m_lists)
    {
        const std::vector<std::string> other = partsOf(one.first);
        if (other.size() == 3 && other[1] == "*" && parts.size() == 3 && lowered(other[0]) == lowered(parts[0]) && lowered(other[2]) == lowered(parts[2]))
            return one.first;
    }
    return std::string();
}

std::string Contents::nearest(const std::string& name) const
{
    std::string best;
    std::size_t least = name.size() / 3 + 2;
    for (const std::string& one : m_order)
    {
        const std::size_t far = apart(lowered(one), lowered(name));
        if (far < least)
        {
            least = far;
            best = one;
        }
    }
    return best;
}

std::string Contents::say(const Line& line, bool shipped)
{
    if (line.words.empty())
        return std::string();
    // The way contents.con writes it, whatever the mod's capitals are.
    std::string name = line.words[0];
    const auto known = [&](const auto& all) {
        for (const auto& one : all)
            if (lowered(one.first) == lowered(name))
            {
                name = one.first;
                return true;
            }
        return false;
    };
    const auto unknown = [&](const char* what) {
        const std::string near = nearest(name);
        return std::string("there is no ") + what + " \"" + name + "\"" + (near.empty() ? std::string() : "; is it \"" + near + "\"?") + " (pageBuilder.contents lists them)";
    };
    const std::string& command = line.command;
    if (command == "setValue")
    {
        Value value;
        value.least = 1.0;                      // any number
        value.word = line.words[1];
        value.isNumber = isNumber(value.word, value.number);
        if (shipped)
        {
            if (!m_values.count(name) && name.find('*') == std::string::npos)
                m_order.push_back(name);
            m_values[name] = value;
            return std::string();
        }
        std::string like = known(m_values) ? name : alikeValue(name);
        if (like.empty())
            return unknown("value");
        const Value& before = m_values[like];
        if (before.isNumber && !value.isNumber)
            return name + " is a number, \"" + value.word + "\" is none";
        if (before.isNumber && before.least <= before.most && (value.number < before.least || value.number > before.most))
            return name + " goes from " + shortly(before.least) + " to " + shortly(before.most) + ", " + value.word + " is out of that";
        value.least = before.least;
        value.most = before.most;
        value.isNumber = before.isNumber;       // a word that looks like a number is still one
        if (!m_values.count(name))
            m_order.push_back(name);
        m_values[name] = value;
        return std::string();
    }
    if (command == "limitValue")
    {
        if (!shipped)
            return "limitValue is for contents.con alone";
        const auto found = m_values.find(name);
        if (found == m_values.end())
            return unknown("value");
        isNumber(line.words[1], found->second.least);
        isNumber(line.words[2], found->second.most);
        return found->second.number < found->second.least || found->second.number > found->second.most ? name + " is out of its own limits" : std::string();
    }
    const std::vector<std::string> items(line.words.begin() + 1, line.words.end());
    if (shipped)
    {
        if (!m_lists.count(name) && name.find('*') == std::string::npos)
            m_order.push_back(name);
        List& list = m_lists[name];
        if (command == "allowInList")
        {
            list.closed = list.closed && items != std::vector<std::string>(1, "*");
            list.can.insert(list.can.end(), items.begin(), items.end());
            return std::string();
        }
        list.can.insert(list.can.end(), items.begin(), items.end());
        if (command == "setList")
            list.items.clear();
        list.items.insert(list.items.end(), items.begin(), items.end());
        return std::string();
    }
    if (command == "allowInList")
        return "allowInList is for contents.con alone";
    if (!known(m_lists))
    {
        const std::string like = alikeList(name);
        if (like.empty())
            return unknown("list");
        List made = m_lists[like];
        made.items.clear();
        m_lists[name] = made;
        m_order.push_back(name);
    }
    List& list = m_lists[name];
    std::vector<std::string> meant;
    for (const std::string& item : items)
    {
        std::string right = list.closed ? std::string() : item;
        for (const std::string& can : list.can)
            if (lowered(can) == lowered(item) && can != "*")
                right = can;
        if (right.empty())
            return "\"" + item + "\" cannot be in " + name + ", which can have " + listed(list.can);
        meant.push_back(right);
    }
    if (command == "setList")
        list.items = meant;
    else if (command == "addToList")                // the second word: before which one of the list; without it: at the end
    {
        list.items.erase(std::remove(list.items.begin(), list.items.end(), meant[0]), list.items.end());
        std::vector<std::string>::iterator at = list.items.end();
        if (meant.size() > 1)
            at = std::find(list.items.begin(), list.items.end(), meant[1]);
        list.items.insert(at, meant[0]);
    }
    else if (command == "removeFromList")
        for (const std::string& one : meant)
            list.items.erase(std::remove(list.items.begin(), list.items.end(), one), list.items.end());
    return std::string();
}

void Contents::take(const std::string& shipped, const std::vector<Line>& ofMod, std::vector<std::string>& complaints)
{
    m_values.clear();
    m_lists.clear();
    m_order.clear();
    Book book;
    std::vector<std::string> wrong;
    book.read(shipped, wrong);
    for (const Line& line : book.lines())
    {
        const std::string what = isContent(line.command) ? say(line, true) : "contents.con is for lists and values alone, not for " + line.command;
        if (!what.empty())
            wrong.push_back(what);
    }
    for (const std::string& one : wrong)
        complaints.push_back("contents.con: " + one);
    // What a list can have is told once, however often its lines say it.
    for (auto& one : m_lists)
    {
        std::set<std::string> seen;
        std::vector<std::string> once;
        for (const std::string& can : one.second.can)
            if (seen.insert(can).second)
                once.push_back(can);
        one.second.can.swap(once);
        const std::string form = one.first.find('*') == std::string::npos ? alikeList(one.first) : std::string();
        if (!form.empty() && !m_lists[form].closed)     // "match.*.values" can have anything, and so can "match.spawnTime.values"
            one.second.closed = false;
    }
    for (const Line& line : ofMod)
        if (isContent(line.command))
        {
            const std::string what = say(line, false);
            if (!what.empty())
                complaints.push_back((line.where.empty() ? std::string() : line.where + ": ") + what);
        }
}

const std::vector<std::string>& Contents::list(const std::string& name) const
{
    static const std::vector<std::string> none;
    const auto found = m_lists.find(name);
    return found == m_lists.end() ? none : found->second.items;
}

bool Contents::lists(const std::string& name, const std::string& item) const
{
    const std::vector<std::string>& all = list(name);
    return std::find(all.begin(), all.end(), item) != all.end();
}

const std::string& Contents::word(const std::string& name) const
{
    static const std::string none;
    const auto found = m_values.find(name);
    return found == m_values.end() ? none : found->second.word;
}

double Contents::number(const std::string& name) const
{
    const auto found = m_values.find(name);
    return found == m_values.end() ? 0.0 : found->second.number;
}

std::vector<std::string> Contents::between(const std::string& before, const std::string& after) const
{
    std::vector<std::string> names;
    for (const std::string& one : m_order)
        if (one.size() > before.size() + after.size() && one.compare(0, before.size(), before) == 0 && one.compare(one.size() - after.size(), after.size(), after) == 0)
        {
            const std::string middle = one.substr(before.size(), one.size() - before.size() - after.size());
            if (middle.find('.') == std::string::npos)
                names.push_back(middle);
        }
    return names;
}

std::string Contents::text(const std::string& part) const
{
    std::string text;
    for (const std::string& name : m_order)
    {
        if (lowered(name).find(lowered(part)) == std::string::npos)
            continue;
        const auto value = m_values.find(name);
        if (value != m_values.end())
        {
            text += "pageBuilder.setValue " + name + " " + quoted(value->second.word) + "\n";
            continue;
        }
        const std::vector<std::string>& items = list(name);
        // A line of the console has ten words at most.
        for (std::size_t i = 0; i < std::max<std::size_t>(items.size(), 1); i += i ? 1 : 9)
        {
            text += std::string("pageBuilder.") + (i ? "addToList " : "setList ") + name;
            for (std::size_t j = i; j < items.size() && j < i + (i ? 1 : 9); ++j)
                text += " " + quoted(items[j]);
            text += "\n";
        }
    }
    return text;
}

} // namespace pages
} // namespace hfe
} // namespace dice
