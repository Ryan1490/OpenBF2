// [CHOSEN, not recovered] See HudModel.h.
#include "HudModel.h"

#include <algorithm>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

namespace {

char low(char one) { return one >= 'A' && one <= 'Z' ? static_cast<char>(one + 32) : one; }
bool letter(char one) { return (low(one) >= 'a' && low(one) <= 'z') || (one >= '0' && one <= '9') || one == '_'; }

bool same(const std::string& a, size_t from, const std::string& b)
{
    if (a.size() < from + b.size())
        return false;
    for (size_t i = 0; i < b.size(); ++i)
        if (low(a[from + i]) != low(b[i]))
            return false;
    return true;
}

} // anonymous namespace

bool readValue(const std::string& word, Values& into)
{
    const size_t mark = word.find('=');
    if (mark == 0 || mark == std::string::npos || (word[0] >= '0' && word[0] <= '9'))
        return false;
    for (size_t i = 0; i < mark; ++i)
        if (!letter(word[i]))
            return false;
    into.emplace_back(word.substr(0, mark), word.substr(mark + 1));
    return true;
}

const std::string* valueOf(const Values& values, const std::string& name)
{
    for (size_t i = values.size(); i-- > 0;)
        if (values[i].first.size() == name.size() && same(values[i].first, 0, name))
            return &values[i].second;
    return nullptr;
}

void Sheets::add(const std::string& sheet, const Values& values)
{
    for (std::pair<std::string, Values>& one : m_all)
        if (one.first.size() == sheet.size() && same(one.first, 0, sheet))
        {
            one.second.insert(one.second.end(), values.begin(), values.end());
            return;
        }
    m_all.emplace_back(sheet, values);
}

const Values* Sheets::of(const std::string& sheet) const
{
    for (const std::pair<std::string, Values>& one : m_all)
        if (one.first.size() == sheet.size() && same(one.first, 0, sheet))
            return &one.second;
    return nullptr;
}

bool Sheets::read(const std::string& word, Values& into) const
{
    if (readValue(word, into))
        return true;
    const Values* const sheet = of(word);
    if (sheet)
        into.insert(into.end(), sheet->begin(), sheet->end());
    return sheet != nullptr;
}

std::vector<std::string> Sheets::names() const
{
    std::vector<std::string> out;
    for (const std::pair<std::string, Values>& one : m_all)
        out.push_back(one.first);
    return out;
}

std::string filledIn(const std::string& line, const Values& values, std::string& unknown)
{
    std::string out;
    for (size_t i = 0; i < line.size();)
    {
        const bool braces = line[i] == '$' && i + 1 < line.size() && line[i + 1] == '{';
        const size_t from = i + (braces ? 2 : 1);
        if (line[i] != '$' || from >= line.size() || !letter(line[from]))
        {
            out += line[i++];
            continue;
        }
        size_t end = from;
        while (end < line.size() && letter(line[end]))
            ++end;
        const std::string* value = nullptr;
        if (braces)
        {
            if (end < line.size() && line[end] == '}')
                value = valueOf(values, line.substr(from, end - from));
        }
        else
            for (size_t to = end; to > from && !value; --to)            // "$NameBar": Name, when there is no NameBar
                if ((value = valueOf(values, line.substr(from, to - from))))
                    end = to;
        if (!value)
        {
            if (unknown.empty())
                unknown = line.substr(from, end - from);
            out += line[i++];
            continue;
        }
        out += *value;
        i = end + (braces ? 1 : 0);
    }
    return out;
}

std::string filledIn(const Model& model, const Values& own, std::vector<std::string>& unknown)
{
    Values all = model.values;
    all.insert(all.end(), own.begin(), own.end());
    std::string out;
    // A value can have another one in it: Icon="$Folder/tank.dds".
    for (std::pair<std::string, std::string>& one : all)
        for (int deep = 0; deep < 4 && one.second.find('$') != std::string::npos; ++deep)
        {
            std::string       missing;
            const std::string next = filledIn(one.second, all, missing);
            if (next == one.second || next.size() > 1000)
                break;
            one.second = next;
        }
    for (const std::string& line : model.lines)
    {
        std::string missing;
        out += filledIn(line, all, missing) + "\n";
        if (!missing.empty() && std::find(unknown.begin(), unknown.end(), missing) == unknown.end())
            unknown.push_back(missing);
    }
    return out;
}

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice
