// [CHOSEN, not recovered] See Awards.h.
#include "Awards.h"

#include <algorithm>
#include <sstream>

namespace dice {
namespace hfe {
namespace career {

namespace {

const char* const kNames[CountEnd] = {
    "kills", "killsAs0", "killsAs1", "killsAs2", "killsAs3", "killsAs4", "killsAs5", "killsAs6",
    "killsKnife", "killsPistol", "killsBlast", "killsArmour", "killsHeli", "killsAir", "killsAntiAir", "killsGround",
    "firstAid", "repairs", "resupplies", "flags", "jumps",
    "points", "teamwork", "deaths",
    "timeAll", "timeCommands", "timeLeads", "timeSquad", "timeArmour", "timeHeli", "timeAir", "timeDrives",
    "timeUs", "timeMec", "timeChina", "timeEu", "timeAgainstMec", "timeAgainstChina", "timeAgainstUs",
    "first", "second", "third", "cleanRounds" };

const int  kClassBadges[7] = { 1031115, 1031109, 1031119, 1031121, 1031105, 1031113, 1031120 };       // in the order of the classes
const long kMinute = 60, kHour = 3600;
const char kHead[] = "OpenBF2 awards 1";

Need round(Count count, long least)
{
    Need one;
    one.count = count;
    one.round = true;
    one.least = least;
    return one;
}

Need all(Count count, long least)
{
    Need one = round(count, least);
    one.round = false;
    return one;
}

Need badges(int level)
{
    Need one;
    one.badges = level;
    return one;
}

Award badge(int id, Count count, long first, long second, long third)
{
    Award one;
    one.id = id;
    one.levels = { { round(count, first) }, { round(count, second) }, { round(count, third) } };
    return one;
}

Award single(int id, Kind kind, const std::vector<Need>& needs)
{
    Award one;
    one.id = id;
    one.kind = kind;
    one.levels = { needs };
    return one;
}

} // anonymous namespace

const char* countName(int count) { return count >= 0 && count < CountEnd ? kNames[count] : ""; }

int countNamed(const std::string& name)
{
    for (int i = 0; i < CountEnd; ++i)
        if (name == kNames[i])
            return i;
    return -1;
}

bool isTime(Count count) { return count >= TimeAll && count <= TimeAgainstUs; }

void Tallies::ends()
{
    for (Tally& one : of)
    {
        one.all += one.round;
        one.best = (std::max)(one.best, one.round);
        one.last = one.round;
        one.round = 0;
    }
}

Book standardBook()
{
    std::vector<Award> list;
    for (int place = 0; place < 7; ++place)
        list.push_back(badge(kClassBadges[place], static_cast<Count>(KillsAs0 + place), 5, 10, 20));
    list.push_back(badge(1031406, KillsKnife, 2, 4, 7));
    list.push_back(badge(1031619, KillsPistol, 3, 6, 10));
    list.push_back(badge(1032415, KillsBlast, 4, 8, 15));
    list.push_back(badge(1190601, FirstAid, 5, 10, 20));
    list.push_back(badge(1190507, Repairs, 5, 10, 20));
    list.push_back(badge(1191819, Resupplies, 5, 10, 20));
    list.push_back(badge(1190304, TimeCommands, 10 * kMinute, 20 * kMinute, 40 * kMinute));
    list.push_back(badge(1220118, KillsArmour, 5, 12, 24));
    list.push_back(badge(1222016, TimeDrives, 5 * kMinute, 15 * kMinute, 30 * kMinute));
    list.push_back(badge(1220803, KillsHeli, 4, 10, 20));
    list.push_back(badge(1220122, KillsAir, 4, 10, 20));
    list.push_back(badge(1220104, KillsAntiAir, 3, 7, 14));
    list.push_back(badge(1031923, KillsGround, 4, 10, 20));

    list.push_back(single(2051902, Medal, { all(Third, 1) }));
    list.push_back(single(2051919, Medal, { all(Second, 1) }));
    list.push_back(single(2051907, Medal, { all(First, 1) }));
    list.push_back(single(2020903, Medal, { badges(1) }));
    list.push_back(single(2020913, Medal, { badges(2) }));
    list.push_back(single(2020919, Medal, { badges(3) }));
    list.push_back(single(2190303, Medal, { all(Kills, 500) }));
    list.push_back(single(2190318, Medal, { all(KillsArmour, 300) }));
    list.push_back(single(2190308, Medal, { all(KillsHeli, 200) }));
    list.push_back(single(2190309, Medal, { all(KillsAir, 200) }));
    list.push_back(single(2191319, Medal, { all(Teamwork, 500) }));
    list.push_back(single(2020419, Medal, { all(TimeCommands, 3 * kHour), all(TimeLeads, 6 * kHour) }));
    list.push_back(single(2021322, Medal, { round(Points, 100) }));
    list.push_back(single(2191608, Medal, { round(Deaths, 20), round(Kills, 5) }));
    list.push_back(single(2190703, Medal, { all(CleanRounds, 30) }));
    list.push_back(single(2021403, Medal, { all(TimeUs, 15 * kHour), all(First, 2) }));
    list.push_back(single(2020719, Medal, { all(TimeMec, 15 * kHour), all(First, 2) }));
    list.push_back(single(2021613, Medal, { all(TimeChina, 15 * kHour), all(First, 2) }));
    list.push_back(single(2270521, Medal, { all(TimeEu, 15 * kHour), all(First, 2) }));

    list.push_back(single(3240301, Ribbon, { round(Kills, 18) }));
    list.push_back(single(3211305, Ribbon, { round(TimeSquad, 25 * kMinute), round(Teamwork, 20) }));
    list.push_back(single(3150914, Ribbon, { round(TimeLeads, 25 * kMinute) }));
    list.push_back(single(3151920, Ribbon, { round(TimeCommands, 28 * kMinute) }));
    list.push_back(single(3190409, Ribbon, { round(Teamwork, 40) }));
    list.push_back(single(3242303, Ribbon, { all(TimeCommands, 5 * kHour) }));
    list.push_back(single(3212201, Ribbon, { round(Points, 60), round(Teamwork, 20) }));
    list.push_back(single(3241213, Ribbon, { all(Teamwork, 1000) }));
    list.push_back(single(3190318, Ribbon, { all(TimeDrives, 3 * kHour) }));
    list.push_back(single(3190118, Ribbon, { all(TimeArmour, 5 * kHour) }));
    list.push_back(single(3190105, Ribbon, { all(TimeAir, 5 * kHour) }));
    list.push_back(single(3190803, Ribbon, { all(TimeHeli, 5 * kHour) }));
    list.push_back(single(3040109, Ribbon, { round(KillsAntiAir, 5) }));
    list.push_back(single(3040718, Ribbon, { round(KillsGround, 7) }));
    list.push_back(single(3240102, Ribbon, { all(Jumps, 10) }));
    list.push_back(single(3240703, Ribbon, { all(CleanRounds, 10) }));
    list.push_back(single(3191305, Ribbon, { all(TimeAgainstMec, 5 * kHour) }));
    list.push_back(single(3190605, Ribbon, { all(TimeAgainstChina, 5 * kHour) }));
    list.push_back(single(3271401, Ribbon, { all(TimeAgainstUs, 5 * kHour) }));
    list.push_back(single(3270519, Ribbon, { all(TimeEu, 5 * kHour) }));
    Book book;
    book.awards = list;
    book.accessories = { 10, 25, 40, 60, 80 };
    return book;
}

void readBook(const std::string& text, Book& book, std::vector<std::string>& complaints)
{
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);)
    {
        std::istringstream words(line);
        std::string what;
        words >> what;
        for (char& one : what)
            one = static_cast<char>(one >= 'A' && one <= 'Z' ? one + 32 : one);
        if (what == "career.accessories")
        {
            std::vector<long> steps;
            long least = 0;
            bool good = true;
            while (good && words >> least)
            {
                good = least >= 0 && (steps.empty() || least >= steps.back());
                steps.push_back(least);
            }
            if (good && !steps.empty() && words.eof())
                book.accessories = steps;
            else
                complaints.push_back(line + ": Career.accessories <kills> <kills> ..., none of them smaller than the one before");
            continue;
        }
        if (what != "career.award" && what != "career.noaward")
            continue;
        std::vector<Award>& awards = book.awards;
        const auto there = [&awards](int which) { return std::find_if(awards.begin(), awards.end(), [which](const Award& one) { return one.id == which; }); };
        int id = 0, level = 1;
        if (!(words >> id) || id < 1000000 || id > 3999999)
        {
            complaints.push_back(line + ": the number of an award has seven digits and begins with 1, 2 or 3");
            continue;
        }
        if (what == "career.noaward")
        {
            if (there(id) != awards.end())
                awards.erase(there(id));
            continue;
        }
        const int most = id < 2000000 ? 3 : 1;
        std::vector<Need> needs;
        std::string name, scope;
        long least = 0;
        bool good = static_cast<bool>(words >> level) && level >= 1 && level <= most;
        while (good && words >> name)
        {
            const int count = countNamed(name);
            good = words >> scope >> least && count >= 0 && (scope == "round" || scope == "all") && least > 0;
            if (good)
                needs.push_back(scope == "round" ? round(static_cast<Count>(count), least) : all(static_cast<Count>(count), least));
        }
        if (!good || needs.empty())
        {
            complaints.push_back(line + ": Career.award <id> <level> <count> <round|all> <least>, and more of the last three");
            continue;
        }
        auto it = there(id);
        if (it == awards.end())
        {
            Award one;
            one.id = id;
            one.kind = id < 2000000 ? Badge : id < 3000000 ? Medal : Ribbon;
            one.levels.resize(most, needs);
            awards.push_back(one);
            it = awards.end() - 1;
        }
        it->levels[level - 1] = needs;
    }
}

long forAccessory(const Book& book, int which)
{
    if (book.accessories.empty() || which < 0)
        return 0;
    return book.accessories[(std::min)(static_cast<std::size_t>(which), book.accessories.size() - 1)];
}

double part(const std::vector<Need>& needs, const Service& service, long& now, long& least)
{
    double worst = 2.0;
    now = least = 0;
    for (const Need& need : needs)
    {
        long is = 0, wanted = need.least;
        if (need.badges)
        {
            wanted = 7;
            for (const int id : kClassBadges)
            {
                const Levels::const_iterator one = service.has.find(id);
                is += one != service.has.end() && static_cast<int>(one->second.size()) >= need.badges;
            }
        }
        else
        {
            const Tally& tally = service.counted.of[need.count];
            is = need.round ? (std::max)(tally.best, tally.round) : tally.all + tally.round;
        }
        const double share = wanted > 0 ? (std::min)(1.0, static_cast<double>(is) / wanted) : 1.0;
        if (share >= worst)
            continue;
        worst = share;
        now = is;
        least = wanted;
    }
    return worst > 1.0 ? 0.0 : worst;
}

std::vector<Fresh> got(const Book& book, Service& service, const When& when)
{
    std::vector<Fresh> fresh;
    for (bool again = true; again;)
    {
        again = false;
        for (const Award& award : book.awards)
        {
            const Levels::const_iterator before = service.has.find(award.id);
            const std::size_t level = before == service.has.end() ? 0 : before->second.size();
            long now, least;
            if (level >= award.levels.size() || part(award.levels[level], service, now, least) < 1.0)
                continue;
            service.has[award.id].push_back(when);
            fresh.push_back({ award.id, static_cast<int>(level) + 1 });
            again = true;
        }
    }
    return fresh;
}

std::vector<Fresh> soon(const Book& book, const Service& service, std::size_t most)
{
    std::vector<std::pair<double, Fresh>> all;
    for (const Award& award : book.awards)
    {
        const Levels::const_iterator before = service.has.find(award.id);
        const std::size_t level = before == service.has.end() ? 0 : before->second.size();
        long now, least;
        const double share = level < award.levels.size() ? part(award.levels[level], service, now, least) : 1.0;
        if (share > 0.0 && share < 1.0)
            all.push_back(std::make_pair(share, Fresh{ award.id, static_cast<int>(level) + 1 }));
    }
    std::stable_sort(all.begin(), all.end(), [](const std::pair<double, Fresh>& a, const std::pair<double, Fresh>& b) { return a.first > b.first; });
    std::vector<Fresh> nearest;
    for (std::size_t i = 0; i < all.size() && i < most; ++i)
        nearest.push_back(all[i].second);
    return nearest;
}

std::string write(const Service& service)
{
    std::ostringstream out;
    out << kHead << '\n';
    for (int i = 0; i < CountEnd; ++i)
    {
        const Tally& one = service.counted.of[i];
        if (one.all || one.best || one.last)
            out << "count " << kNames[i] << ' ' << one.all << ' ' << one.best << ' ' << one.last << '\n';
    }
    for (const auto& one : service.has)
        for (const When& when : one.second)
            out << "award " << one.first << ' ' << when.day << ' ' << (when.place.empty() ? "-" : when.place) << '\n';
    for (const auto& one : service.with)
        out << "weapon " << one.first << ' ' << one.second << '\n';
    out << "recent";
    for (const long points : service.recent)
        out << ' ' << points;
    out << "\nround " << service.round.day << ' ' << (service.round.place.empty() ? "-" : service.round.place) << ' ' << service.seconds << "\nend\n";
    return out.str();
}

bool read(const std::string& text, Service& service)
{
    std::istringstream lines(text);
    std::string line;
    if (!std::getline(lines, line) || line.compare(0, sizeof kHead - 1, kHead) != 0)
        return false;
    Service read;
    bool ended = false;
    while (!ended && std::getline(lines, line))
    {
        std::istringstream words(line);
        std::string what, name;
        words >> what;
        long first = 0, second = 0, third = 0;
        if (what == "count" && words >> name >> first >> second)
        {
            const int count = countNamed(name);             // -1: of a later version
            words >> third;
            if (count >= 0 && first >= 0 && second >= 0)
            {
                read.counted.of[count].all = first;
                read.counted.of[count].best = second;
                read.counted.of[count].last = (std::max)(0L, third);
            }
        }
        else if (what == "award" && words >> first >> second && first > 0)
        {
            When when;
            when.day = static_cast<int>(second);
            words >> when.place;
            when.place = when.place == "-" ? std::string() : when.place;
            if (read.has[static_cast<int>(first)].size() < 3)
                read.has[static_cast<int>(first)].push_back(when);
        }
        else if (what == "weapon" && words >> name >> first && first > 0)
            read.with[name] = first;
        else if (what == "recent")
            while (words >> first && read.recent.size() < kRecent)
                read.recent.push_back(first);
        else if (what == "round" && words >> first >> name >> second)
        {
            read.round.day = static_cast<int>(first);
            read.round.place = name == "-" ? std::string() : name;
            read.seconds = second;
        }
        ended = what == "end";
    }
    if (!ended)                             // half a file: the computer was switched off while it was written
        return false;
    service = read;
    return true;
}

} // namespace career
} // namespace hfe
} // namespace dice
