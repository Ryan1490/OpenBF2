// [CHOSEN, not recovered] See Career.h.
#include "Career.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace dice {
namespace hfe {
namespace career {

namespace {

// Where points alone decided, the numbers that EA gave; the ranks that also took medals, or the best players of a month, lie between them.
const long kPoints[kRanks] = { 0, 150, 500, 800, 2500, 5000, 8000, 20000, 30000, 50000, 55000, 57500, 60000, 75000, 90000, 115000, 125000, 150000, 180000,
                               190000, 200000, 220000 };
const char kHead[] = "OpenBF2 career 1";

bool whole(const std::string& word, long low, long high, long& value)
{
    char* end = 0;
    const long read = std::strtol(word.c_str(), &end, 10);
    if (word.empty() || *end || read < low || read > high)
        return false;
    value = read;
    return true;
}

long since(long now, long last) { return now - last; }

} // anonymous namespace

void Numbers::add(const Numbers& more)
{
    points = (std::max)(0L, points + more.points);          // what he loses for shooting his own side is lost, and no more than he has
    teamwork = (std::max)(0L, teamwork + more.teamwork);
    kills += more.kills;
    deaths += more.deaths;
    teamKills += more.teamKills;
    seconds += more.seconds;
}

bool Numbers::operator==(const Numbers& other) const
{
    return points == other.points && teamwork == other.teamwork && kills == other.kills && deaths == other.deaths && teamKills == other.teamKills
        && seconds == other.seconds;
}

Record::Record() : rounds(0), won(0), best(0)
{
    std::fill(levels, levels + kClasses, 0);
}

bool Record::operator==(const Record& other) const
{
    return all == other.all && rounds == other.rounds && won == other.won && best == other.best && std::equal(levels, levels + kClasses, other.levels);
}

Rules::Rules() : share(100)
{
    std::copy(kPoints, kPoints + kRanks, points);
    for (int rank = 0; rank < kRanks; ++rank)
        unlocks[rank] = rank >= 2 ? 1 : 0;                  // from Lance Corporal on, as it was
}

void readRules(const std::string& text, Rules& rules, std::vector<std::string>& complaints)
{
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);)
    {
        std::istringstream words(line);
        std::string what, first, second, more;
        words >> what >> first >> second >> more;
        std::transform(what.begin(), what.end(), what.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
        long rank = 0, value = 0;
        if (what.empty() || what == "rem" || what.compare(0, 2, "//") == 0)
            continue;
        if (what == "career.rank" && more.empty() && whole(first, 1, kRanks - 1, rank) && whole(second, 1, 100000000, value))
            rules.points[rank] = value;
        else if (what == "career.unlocks" && more.empty() && whole(first, 1, kRanks - 1, rank) && whole(second, 0, 20, value))
            rules.unlocks[rank] = static_cast<int>(value);
        else if (what == "career.points" && second.empty() && whole(first, 1, 10000, value))
            rules.share = static_cast<int>(value);
        else
            complaints.push_back("cannot be understood: " + line);
    }
    for (int rank = 1; rank < kRanks; ++rank)
        rules.points[rank] = (std::max)(rules.points[rank], rules.points[rank - 1] + 1);
}

int rankOf(const Rules& rules, long points)
{
    int rank = 0;
    while (rank + 1 < kRanks && points >= rules.points[rank + 1])
        ++rank;
    return rank;
}

long pointsOf(const Rules& rules, int rank) { return rank >= 0 && rank < kRanks ? rules.points[rank] : -1; }

int opened(const Record& record)
{
    int sum = 0;
    for (const int level : record.levels)
        sum += level;
    return sum;
}

int toOpen(const Rules& rules, const Record& record)
{
    int given = 0;
    for (int rank = rankOf(rules, record.all.points); rank > 0; --rank)
        given += rules.unlocks[rank];
    return (std::max)(0, given - opened(record));
}

bool open(const Rules& rules, Record& record, int place, int highest)
{
    if (place < 0 || place >= kClasses || record.levels[place] >= highest || toOpen(rules, record) < 1)
        return false;
    ++record.levels[place];
    return true;
}

std::string write(const Record& record)
{
    std::ostringstream out;
    out << kHead << "\npoints " << record.all.points << "\nteamwork " << record.all.teamwork << "\nkills " << record.all.kills << "\ndeaths " << record.all.deaths
        << "\nteamKills " << record.all.teamKills << "\nseconds " << static_cast<long>(record.all.seconds + 0.5) << "\nrounds " << record.rounds << "\nwon "
        << record.won << "\nbest " << record.best << "\nopened";
    for (const int level : record.levels)
        out << ' ' << level;
    out << "\nend\n";
    return out.str();
}

bool read(const std::string& text, Record& record)
{
    std::istringstream lines(text);
    std::string line;
    if (!std::getline(lines, line))
        return false;
    if (!line.empty() && line[line.size() - 1] == '\r')
        line.erase(line.size() - 1);
    if (line != kHead)
        return false;
    Record read;
    bool ended = false;
    while (!ended && std::getline(lines, line))
    {
        std::istringstream words(line);
        std::string what, word;
        long value = 0;
        words >> what;
        if (what == "opened")
            for (int place = 0; place < kClasses && words >> word; ++place)
                read.levels[place] = whole(word, 0, 15, value) ? static_cast<int>(value) : 0;
        ended = what == "end";
        if (what == "opened" || ended || !(words >> word) || !whole(word, 0, 2000000000, value))
            continue;                       // a line of a later version is skipped
        if (what == "points") read.all.points = value;
        else if (what == "teamwork") read.all.teamwork = value;
        else if (what == "kills") read.all.kills = value;
        else if (what == "deaths") read.all.deaths = value;
        else if (what == "teamKills") read.all.teamKills = value;
        else if (what == "seconds") read.all.seconds = static_cast<double>(value);
        else if (what == "rounds") read.rounds = value;
        else if (what == "won") read.won = value;
        else if (what == "best") read.best = value;
    }
    if (!ended)                             // half a file: the computer was switched off while it was written
        return false;
    record = read;
    return true;
}

Numbers Meter::take(const Numbers& now, double seconds)
{
    Numbers more;
    // Kills and deaths only grow within a round: fewer of them than before is another one, whose counters began at nothing.
    if (m_begun && (now.kills < m_last.kills || now.deaths < m_last.deaths || now.teamKills < m_last.teamKills))
    {
        m_last = Numbers();
        m_round = Numbers();
    }
    if (m_begun)
    {
        more.points = since(now.points, m_last.points);
        more.teamwork = since(now.teamwork, m_last.teamwork);
        more.kills = since(now.kills, m_last.kills);
        more.deaths = since(now.deaths, m_last.deaths);
        more.teamKills = since(now.teamKills, m_last.teamKills);
        more.seconds = (std::max)(0.0, (std::min)(5.0, seconds));
        m_round.points += more.points;
        m_round.teamwork += more.teamwork;
        m_round.kills += more.kills;
        m_round.deaths += more.deaths;
        m_round.teamKills += more.teamKills;
        m_round.seconds += more.seconds;
    }
    m_begun = true;
    m_last = now;
    return more;
}

} // namespace career
} // namespace hfe
} // namespace dice
