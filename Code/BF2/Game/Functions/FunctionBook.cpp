// [CHOSEN, not recovered] docs/mod-functions.md. See FunctionBook.h.
#include "FunctionBook.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace dice {
namespace hfe {
namespace functions {

namespace {

std::string lowered(std::string text)
{
    for (char& one : text)
        one = one >= 'A' && one <= 'Z' ? static_cast<char>(one + 32) : one;
    return text;
}

std::string shown(double value)
{
    std::ostringstream out;
    out << value;
    return out.str();
}

// How many letters are to be changed, added, taken out or swapped with their neighbour.
int apart(const std::string& a, const std::string& b)
{
    std::vector<std::vector<int> > row(a.size() + 1, std::vector<int>(b.size() + 1));
    for (std::size_t i = 0; i <= a.size(); ++i)
        for (std::size_t k = 0; k <= b.size(); ++k)
        {
            if (!i || !k)
            {
                row[i][k] = static_cast<int>(i + k);
                continue;
            }
            row[i][k] = (std::min)((std::min)(row[i - 1][k], row[i][k - 1]) + 1, row[i - 1][k - 1] + (a[i - 1] != b[k - 1] ? 1 : 0));
            if (i > 1 && k > 1 && a[i - 1] == b[k - 2] && a[i - 2] == b[k - 1])
                row[i][k] = (std::min)(row[i][k], row[i - 2][k - 2] + 1);
        }
    return row[a.size()][b.size()];
}

} // anonymous namespace

const std::vector<Function>& all()
{
    static const std::vector<Function> functions = {
#define BF2_ONE(id, name, least, most, whole, about) { name, least, most, whole, about },
        BF2_FUNCTIONS(BF2_ONE)
#undef BF2_ONE
    };
    return functions;
}

int named(const std::string& name)
{
    const std::string low = lowered(name);
    for (int i = 0; i < kFunctions; ++i)
        if (lowered(all()[i].name) == low)
            return i;
    return -1;
}

std::string nearest(const std::string& name)
{
    const std::string low = lowered(name);
    std::string best;
    int least = (std::max)(1, static_cast<int>(low.size()) / 5) + 1;          // one letter in five, more is another word
    for (const Function& one : all())
    {
        const int away = apart(low, lowered(one.name));
        if (away < least)
        {
            least = away;
            best = one.name;
        }
    }
    return best;
}

Book::Book() { settle(); }

void Book::settle()
{
    for (int i = 0; i < kFunctions; ++i)
    {
        m_has[i] = m_said[OfMod][i].is || m_said[OfLevel][i].is || m_file[i].is;
        m_value[i] = !m_has[i] ? 0.0 : m_said[OfHost][i].is ? m_said[OfHost][i].value : start(static_cast<Id>(i));
    }
    ++m_version;
}

double Book::start(Id id) const
{
    return m_said[OfLevel][id].is ? m_said[OfLevel][id].value : m_said[OfMod][id].is ? m_said[OfMod][id].value : m_file[id].is ? m_file[id].value : 0.0;
}

std::string Book::where(Id id) const
{
    return m_said[OfLevel][id].is ? m_said[OfLevel][id].where : m_said[OfMod][id].is ? m_said[OfMod][id].where : m_file[id].where;
}

bool Book::say(Voice voice, const std::string& name, const std::string& word, const std::string& where, std::string& complaint)
{
    complaint.clear();
    const int id = named(name);
    if (id < 0)
    {
        const std::string meant = nearest(name);
        complaint = "there is no openbf2." + name + (meant.empty() ? std::string() : "; did you mean openbf2." + meant + "?");
        return false;
    }
    const Function& one = all()[id];
    char* end = 0;
    double value = std::strtod(word.c_str(), &end);
    if (word.empty() || *end || !std::isfinite(value))
    {
        complaint = "\"" + word + "\" should be a number from " + shown(one.least) + " to " + shown(one.most);
        return false;
    }
    const double told = value;
    value = (std::max)(one.least, (std::min)(one.most, one.whole ? std::floor(value + 0.5) : value));
    if (value != told)
        complaint = shown(told) + (one.whole && told >= one.least && told <= one.most ? " is no whole number" : " is not from " + shown(one.least) + " to " + shown(one.most)) + ": it is "
                  + shown(value);
    Said& said = m_said[voice][id];
    const bool same = said.is && said.value == value;
    said.is = true;
    said.value = value;
    said.where = where;
    if (!same)
        settle();
    return true;
}

void Book::declare(Id id, double value, const std::string& where)
{
    const bool same = m_file[id].is && m_file[id].value == value;
    m_file[id].is = true;
    m_file[id].value = value;
    m_file[id].where = where;
    if (!same)
        settle();
}

void Book::forget(Voice voice)
{
    bool any = false;
    for (int i = 0; i < kFunctions; ++i)
    {
        any = any || m_said[voice][i].is || (voice == OfMod && m_file[i].is);
        m_said[voice][i] = Said();
        if (voice == OfMod)
            m_file[i] = Said();
    }
    if (any)
        settle();
}

std::string Book::text() const
{
    std::string text;
    for (int i = 0; i < kFunctions; ++i)
        if (m_has[i])
            text += std::string("openbf2.") + all()[i].name + " " + shown(m_value[i]) + " // " + where(static_cast<Id>(i)) + "\n";
    return text;
}

std::vector<std::string> Book::ignored() const
{
    std::vector<std::string> lines;
    for (int i = 0; i < kFunctions; ++i)
        if (m_said[OfHost][i].is && !m_has[i])
            lines.push_back(std::string("openbf2.") + all()[i].name + " " + shown(m_said[OfHost][i].value));
    return lines;
}

} // namespace functions
} // namespace hfe
} // namespace dice
