// [CHOSEN, not recovered] docs/mod-functions.md. See FunctionBook.h.
#include "FunctionBook.h"
#include "../../Core/NearWord.h"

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

// One goes by a word, as the systems of the bots do. A number is understood as well.
std::string shown(int id, double value) { return id == RadarSystem ? (value != 0.0 ? "Advanced" : "Legacy") : shown(value); }

} // anonymous namespace

std::vector<int> needs(int id)
{
    struct Need { Id id; std::vector<int> one; };
    static const std::vector<Need> needs = {
        { PagesSquad, { PagesSpawn } }, { PagesArsenal, { PagesSpawn } }, { PagesCommand, { PagesSpawn } }, { PagesCareer, { PagesMenu } }, { PagesArrange, { PagesMenu, PagesSpawn } },
        { SpawnPlaceView, { PagesSpawn } }, { SpawnFlyIn, { PagesSpawn } }, { SpawnWeaponView, { PagesSpawn } },
        { KitsBots, { KitsMixing, KitsAccessories } },
        { SquadsNameAgain, { PagesSquad } }, { SquadsIdleLeader, { PagesSquad } }, { SquadsCameras, { PagesSquad } }, { SquadsRecords, { PagesSquad, PagesCommand } },
        { CommandPlans, { PagesCommand } }, { CommandSky, { PagesCommand } }, { CommandCameras, { PagesCommand } }, { CommandLinkRange, { CommandRange } },
    };
    for (const Need& need : needs)
        if (need.id == id)
            return need.one;
    return std::vector<int>();
}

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
    std::vector<std::string> names;
    for (const Function& one : all())
        names.push_back(one.name);
    return nearWord(name, names, (std::max)(1, static_cast<int>(name.size()) / 5));        // one letter in five, more is another word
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
    const std::string low = id == RadarSystem ? lowered(word) : std::string();
    const std::string number = low == "legacy" ? "0" : low == "advanced" ? "1" : word;
    char* end = 0;
    double value = std::strtod(number.c_str(), &end);
    if (number.empty() || *end || !std::isfinite(value))
    {
        complaint = "\"" + word + "\" should be " + (id == RadarSystem ? std::string("Legacy or Advanced") : "a number from " + shown(one.least) + " to " + shown(one.most));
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
            text += std::string("openbf2.") + all()[i].name + " " + shown(i, m_value[i]) + " // " + where(static_cast<Id>(i)) + "\n";
    return text;
}

std::vector<std::string> Book::ignored() const
{
    std::vector<std::string> lines;
    for (int i = 0; i < kFunctions; ++i)
        if (m_said[OfHost][i].is && !m_has[i])
            lines.push_back(std::string("openbf2.") + all()[i].name + " " + shown(i, m_said[OfHost][i].value));
    return lines;
}

std::vector<std::pair<std::string, std::string> > Book::unseen() const
{
    std::vector<std::pair<std::string, std::string> > lines;
    for (int i = 0; i < kFunctions; ++i)
    {
        const std::vector<int> others = needs(i);
        std::string missing;
        bool any = others.empty();
        for (const int other : others)
        {
            any = any || m_has[other];
            missing += (missing.empty() ? "openbf2." : " or openbf2.") + std::string(all()[other].name);
        }
        if (m_has[i] && !any)
            lines.push_back(std::make_pair(where(static_cast<Id>(i)), std::string("openbf2.") + all()[i].name + " does nothing without " + missing));
    }
    if (m_has[KitsUnlocks] && m_value[KitsUnlocks] == 2.0 && !m_has[PagesCareer])
        lines.push_back(std::make_pair(where(KitsUnlocks), std::string("openbf2.kits.unlocks 2 goes by the career, which is not there without openbf2.pages.career: everybody has all weapons")));
    return lines;
}

} // namespace functions
} // namespace hfe
} // namespace dice
