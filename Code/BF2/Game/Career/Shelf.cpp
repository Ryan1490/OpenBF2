// [CHOSEN, not recovered] See Shelf.h.
#include "Shelf.h"

#include <sstream>

namespace dice {
namespace hfe {
namespace career {

namespace {

const char kFrom[] = "mod ";

std::string plain(const std::string& text)  // a tab parts what is on a line
{
    std::string all = text;
    for (char& one : all)
        one = one == '\t' || one == '\n' || one == '\r' ? ' ' : one;
    return all;
}

std::vector<std::string> parts(const std::string& line)
{
    std::vector<std::string> all(1);
    for (const char one : line)
        if (one == '\t')
            all.push_back(std::string());
        else if (one != '\r')
            all.back() += one;
    return all;
}

// Where the part of the mod begins and ends; the end of the text for both when there is none.
void place(const std::string& text, const std::string& mod, std::size_t& from, std::size_t& to)
{
    const std::string head = kFrom + plain(mod) + "\n";
    from = text.compare(0, head.size(), head) == 0 ? 0 : text.find("\n" + head);
    if (from == std::string::npos)
    {
        from = to = text.size();
        return;
    }
    from += text.compare(from, 1, "\n") == 0 ? 1 : 0;
    const std::size_t next = text.find(std::string("\n") + kFrom, from + 1);
    to = next == std::string::npos ? text.size() : next + 1;
}

} // anonymous namespace

bool Shelf::any() const
{
    for (const ShelfClass& one : classes)
        if (!one.guns.empty())
            return true;
    return false;
}

std::string keep(const std::string& text, const std::string& mod, const Shelf& shelf)
{
    std::ostringstream out;
    out << kFrom << plain(mod) << '\n';
    for (int place = 0; place < kClasses; ++place)
    {
        const ShelfClass& one = shelf.classes[place];
        if (one.guns.empty())
            continue;
        out << "class\t" << place << '\t' << plain(one.name) << '\t' << plain(one.icon) << '\n';
        for (const ShelfGun& gun : one.guns)
        {
            out << "gun\t" << gun.level << '\t' << plain(gun.id) << '\t' << plain(gun.name) << '\t' << plain(gun.icon) << "\nfacts";
            for (const double value : gun.facts.value)
                out << '\t' << value;
            out << '\t' << gun.facts.pellets << '\t' << gun.facts.least << '\t' << gun.facts.from << '\t' << gun.facts.to << '\t' << gun.facts.head << '\t' << gun.facts.life << '\n';
            for (const ShelfFit& fit : gun.fits)
                out << "fit\t" << plain(fit.id) << '\t' << plain(fit.name) << '\t' << plain(fit.icon) << '\n';
        }
    }
    std::size_t from, to;
    std::string all;
    for (const char one : text)
        if (one != '\r')
            all += one;
    if (!all.empty() && all.back() != '\n')
        all += '\n';
    place(all, mod, from, to);
    return all.substr(0, from) + out.str() + all.substr(to);
}

Shelf find(const std::string& text, const std::string& mod)
{
    Shelf shelf;
    std::string all;
    for (const char one : text)
        if (one != '\r')
            all += one;
    std::size_t from, to;
    place(all, mod, from, to);
    std::istringstream lines(all.substr(from, to - from));
    ShelfClass* in = 0;
    for (std::string line; std::getline(lines, line);)
    {
        const std::vector<std::string> words = parts(line);
        const auto number = [&words](std::size_t at) { std::istringstream word(at < words.size() ? words[at] : std::string()); double value = 0.0; word >> value; return value; };
        if (words[0] == "class" && words.size() == 4)
        {
            const int which = static_cast<int>(number(1));
            in = which >= 0 && which < kClasses ? &shelf.classes[which] : 0;
            if (in)
                in->name = words[2], in->icon = words[3];
        }
        else if (words[0] == "gun" && words.size() == 5 && in)
        {
            ShelfGun gun;
            gun.level = static_cast<int>(number(1));
            gun.id = words[2];
            gun.name = words[3];
            gun.icon = words[4];
            in->guns.push_back(gun);
        }
        else if (words[0] == "facts" && words.size() == arsenal::FactCount + 7 && in && !in->guns.empty())
        {
            arsenal::Facts& facts = in->guns.back().facts;
            for (int i = 0; i < arsenal::FactCount; ++i)
                facts.value[i] = number(1 + i);
            facts.pellets = static_cast<int>(number(arsenal::FactCount + 1));
            facts.least = number(arsenal::FactCount + 2);
            facts.from = number(arsenal::FactCount + 3);
            facts.to = number(arsenal::FactCount + 4);
            facts.head = number(arsenal::FactCount + 5);
            facts.life = number(arsenal::FactCount + 6);
        }
        else if (words[0] == "fit" && words.size() == 4 && in && !in->guns.empty())
            in->guns.back().fits.push_back({ words[1], words[2], words[3] });
    }
    return shelf;
}

} // namespace career
} // namespace hfe
} // namespace dice
