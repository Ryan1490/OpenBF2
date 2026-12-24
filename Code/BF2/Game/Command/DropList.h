// [CHOSEN, not recovered] docs/command-assets.md, "Vehicles". Which vehicles a commander can let fall for his side. The original game has one, gameLogic.setTeamDropVehicle; a map
// can add others in its Init.con, and say of each how long until the next one, how many in a round and at a time, and from when on; whoever makes a match on his own computer can
// have other ones for it. No engine: Code/Tests/drop_list.cpp.
#ifndef GAME_COMMAND_DROPLIST_H
#define GAME_COMMAND_DROPLIST_H

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace command {
namespace drops {

const std::size_t kMost = 12;               // of one side

struct Choice                               // below 0: nobody has said it
{
    std::string vehicle, name;              // the object, as it is written; name: a key of the texts or the text itself, empty: as the game calls it
    float reload = -1.0f;                   // seconds until there is another one of it. Whatever has fallen, nothing falls again before the asset itself is ready
    float first = -1.0f;                    // seconds of a round without it
    int   limit = -1;                       // how many in a round; 0: no end
    int   atOnce = -1;                      // how many on the map at a time; 0: as many as the side can have of all together
    int   players = -1;                     // in the match, bots included, for there to be one
};

inline bool alike(const std::string& a, const std::string& b)
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if ((a[i] >= 'A' && a[i] <= 'Z' ? a[i] + 32 : a[i]) != (b[i] >= 'A' && b[i] <= 'Z' ? b[i] + 32 : b[i]))
            return false;
    return true;
}
// The name of an object, as it stands in a script.
inline bool isVehicle(const std::string& text)
{
    if (text.empty() || text.size() > 64)
        return false;
    for (const char c : text)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'))
            return false;
    return true;
}
inline int placeOf(const std::vector<Choice>& all, const std::string& vehicle)
{
    for (std::size_t i = 0; i < all.size(); ++i)
        if (alike(all[i].vehicle, vehicle))
            return static_cast<int>(i);
    return -1;
}

// "reload", "first", "limit", "atonce", "players", "name". False: `why` says what it should have been.
inline bool set(Choice& one, const std::string& what, const std::string& value, std::string& why)
{
    if (what == "name")
    {
        why = value.empty() || value.size() > 48 ? "a text of up to 48 letters, or a key of the texts" : "";
        if (why.empty())
            one.name = value;
        return why.empty();
    }
    struct Known { const char* name; float Choice::* seconds; int Choice::* count; float most; const char* told; };
    static const Known all[] = {
        { "reload",  &Choice::reload, 0, 3600, "seconds until there is another one of it, 0 to 3600" },
        { "first",   &Choice::first,  0, 3600, "seconds of a round without it, 0 to 3600" },
        { "limit",   0, &Choice::limit,   99, "how many in a round, 1 to 99; 0: no end" },
        { "atonce",  0, &Choice::atOnce,  99, "how many on the map at a time, 1 to 99; 0: no limit of its own" },
        { "players", 0, &Choice::players, 256, "how many players there have to be, 0 to 256" } };
    char* end = 0;
    const double number = std::strtod(value.c_str(), &end);
    for (const Known& known : all)
        if (what == known.name)
        {
            why = value.empty() || *end || !(number >= 0.0 && number <= known.most) ? known.told : "";
            if (why.empty() && known.seconds)
                one.*known.seconds = static_cast<float>(number);
            else if (why.empty())
                one.*known.count = static_cast<int>(number + 0.5);
            return why.empty();
        }
    why = "reload, first, limit, atOnce, players or name";
    return false;
}

// What a map has said of its two sides, in the order of its lines.
class List
{
public:
    // gameLogic.setTeamDropVehicle: that of the original game. It stands at the first place, and those that have been added stay.
    void first(int team, const std::string& vehicle)
    {
        if (team != 1 && team != 2)
            return;
        std::vector<Choice>& all = m_all[team - 1];
        const int there = placeOf(all, vehicle);
        Choice one;
        one.vehicle = vehicle;
        if (there >= 0 && !vehicle.empty())
        {
            one = all[there];
            all.erase(all.begin() + there);
            m_given[team - 1] = m_given[team - 1] && there > 0;
        }
        if (m_given[team - 1] && !all.empty())
            all.erase(all.begin());
        m_given[team - 1] = !vehicle.empty();
        if (!vehicle.empty())
            all.insert(all.begin(), one);
        ++m_stamp;
    }
    // team 0: both
    bool add(int team, const std::string& vehicle, std::string& why)
    {
        why = team < 0 || team > 2 ? "the side is 1, 2, or 0 for both" : !isVehicle(vehicle) ? "the name of a vehicle" : "";
        for (int side = 1; side <= 2 && why.empty(); ++side)
            if ((team == 0 || team == side) && placeOf(m_all[side - 1], vehicle) < 0)
            {
                Choice one;
                one.vehicle = vehicle;
                if (m_all[side - 1].size() >= kMost)
                    why = "a side can have " + std::to_string(kMost) + " of them";
                else
                    m_all[side - 1].push_back(one);
            }
        ++m_stamp;
        return why.empty();
    }
    bool tune(int team, const std::string& vehicle, const std::string& what, const std::string& value, std::string& why)
    {
        bool found = false;
        why.clear();
        for (int side = 1; side <= 2 && why.empty(); ++side)
        {
            const int there = team == 0 || team == side ? placeOf(m_all[side - 1], vehicle) : -1;
            found = found || there >= 0;
            if (there >= 0)
                set(m_all[side - 1][there], what, value, why);
        }
        if (!found)
            why = "that side has no such vehicle; gameLogic.addTeamDropVehicle comes first";
        ++m_stamp;
        return why.empty();
    }
    void clear(int team)
    {
        for (int side = 1; side <= 2; ++side)
            if (team == 0 || team == side)
            {
                m_all[side - 1].clear();
                m_given[side - 1] = false;
            }
        ++m_stamp;
    }
    void total(int team, int count)                 // gameLogic.setNumDropVehiclesForTeam, for whoever reads a map without playing it
    {
        if (team == 1 || team == 2)
            m_total[team - 1] = (std::max)(0, count);
        ++m_stamp;
    }
    int most(int team) const { return m_total[team == 2 ? 1 : 0]; }         // -1: it has not said it
    const std::vector<Choice>& of(int team) const { return m_all[team == 2 ? 1 : 0]; }
    unsigned int stamp() const { return m_stamp; }          // another one whenever something has been said

private:
    std::vector<Choice> m_all[2];
    bool                m_given[2] = { false, false };       // the first one is that of the original line
    int                 m_total[2] = { -1, -1 };
    unsigned int        m_stamp = 0;
};

struct Use { int used = 0, there = 0; double ready = -1.0e9; };                // of one side in this round: how many have fallen, how many of them still stand, from when on there is another one
struct Case { double now = 0.0, round = 0.0; int players = 0; };
struct Answer { bool ready = false; const char* why = ""; float left = 0.0f, whole = 0.0f; int remain = -1; };         // why: few, empty, there, cooldown; remain: in this round, -1: no end

inline Answer judge(const Choice& one, const Use& use, const Case& now)
{
    Answer answer;
    answer.remain = one.limit > 0 ? (std::max)(0, one.limit - use.used) : -1;
    if (now.players < one.players)
    {
        answer.why = "few";
        return answer;
    }
    if (answer.remain == 0)
    {
        answer.why = "empty";
        return answer;
    }
    if (one.atOnce > 0 && use.there >= one.atOnce)
    {
        answer.why = "there";
        return answer;
    }
    const float begins = static_cast<float>(now.round + (std::max)(0.0f, one.first) - now.now), again = static_cast<float>((std::max)(0.0, use.ready - now.now));
    if (begins > 0.0f && begins <= one.first)
    {
        answer.left = begins;
        answer.whole = one.first;
    }
    if (again > answer.left && again <= (std::max)(0.0f, one.reload))
    {
        answer.left = again;
        answer.whole = one.reload;
    }
    answer.ready = !(answer.left > 0.0f);
    answer.why = answer.ready ? "" : "cooldown";
    return answer;
}

// As the server tells it to those of a side, a line for each: fields between bars.
inline std::string tell(const Choice& one)
{
    std::ostringstream out;
    std::string safe;
    for (const char c : one.name)
        safe += c == '|' || static_cast<unsigned char>(c) < 32 ? ' ' : c;
    out << "drop|" << one.vehicle << '|' << safe << '|' << one.reload << '|' << one.first << '|' << one.limit << '|' << one.atOnce << '|' << one.players;
    return out.str();
}
inline bool heard(const std::string& line, Choice& one)
{
    std::vector<std::string> fields(1);
    for (const char c : line)
        if (c == '|')
            fields.push_back(std::string());
        else if (c != '\r' && c != '\n')
            fields.back() += c;
    if (fields.size() != 8 || fields[0] != "drop" || fields[1].empty() || fields[1].size() > 64)
        return false;
    Choice next;
    next.vehicle = fields[1];
    next.name = fields[2].substr(0, 48);
    float numbers[5] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    for (int i = 0; i < 5; ++i)
    {
        char* end = 0;
        numbers[i] = static_cast<float>(std::strtod(fields[3 + i].c_str(), &end));
        if (end == fields[3 + i].c_str() || *end || !(numbers[i] >= -1.0f && numbers[i] <= 3600.0f))
            return false;
    }
    next.reload = numbers[0];
    next.first = numbers[1];
    next.limit = static_cast<int>(numbers[2]);
    next.atOnce = static_cast<int>(numbers[3]);
    next.players = static_cast<int>(numbers[4]);
    one = next;
    return true;
}

// ---- a match on one's own computer: the lists that were made for it, as one word of the file of settings

struct OfMatch
{
    std::string map;                        // the folder of the level: on another one it says nothing
    bool own[2] = { false, false };         // else the side has what the map gives it
    int  total[2] = { -1, -1 };             // how many of all of them together, gameLogic.setNumDropVehiclesForTeam; -1: as the map has it
    std::vector<Choice> all[2];
    bool says() const { return own[0] || own[1]; }
};
const int kMostTogether = 20;

// "dalian_plant*1=2!ch_jep~60~0~0~0~0;chtnk_type98~180~120~1~1~0/2=-1!", without a break. Empty: nothing of its own.
inline std::string write(const OfMatch& match)
{
    std::ostringstream out;
    bool any = false;
    for (int side = 0; side < 2; ++side)
        if (match.own[side])
        {
            out << (any ? "/" : "") << side + 1 << '=' << match.total[side] << '!';
            any = true;
            for (std::size_t i = 0; i < match.all[side].size(); ++i)
            {
                const Choice& one = match.all[side][i];
                out << (i ? ";" : "") << one.vehicle << '~' << one.reload << '~' << one.first << '~' << one.limit << '~' << one.atOnce << '~' << one.players;
            }
        }
    return any && isVehicle(match.map) ? match.map + "*" + out.str() : std::string();
}

inline std::vector<std::string> cut(const std::string& text, char at)
{
    std::vector<std::string> parts(1);
    for (const char c : text)
        if (c == at)
            parts.push_back(std::string());
        else
            parts.back() += c;
    return parts;
}
// What makes no sense is left out; the rest stays.
inline OfMatch matchOf(const std::string& text)
{
    OfMatch match;
    const std::string::size_type star = text.find('*');
    if (star == std::string::npos || !isVehicle(text.substr(0, star)))
        return match;
    match.map = text.substr(0, star);
    for (const std::string& part : cut(text.substr(star + 1), '/'))
    {
        const std::string::size_type equal = part.find('='), mark = part.find('!');
        if (equal != 1 || mark == std::string::npos || (part[0] != '1' && part[0] != '2'))
            continue;
        const int side = part[0] - '1';
        match.own[side] = true;
        match.total[side] = (std::max)(-1, (std::min)(kMostTogether, std::atoi(part.substr(2, mark - 2).c_str())));
        match.all[side].clear();
        for (const std::string& told : cut(part.substr(mark + 1), ';'))
        {
            const std::vector<std::string> fields = cut(told, '~');
            static const char* const kNames[5] = { "reload", "first", "limit", "atonce", "players" };
            Choice one;
            one.vehicle = fields[0];
            std::string why;
            for (std::size_t i = 1; i < fields.size() && i <= 5; ++i)
                if (fields[i] != "-1")
                    set(one, kNames[i - 1], fields[i], why);        // else it stays unsaid
            if (isVehicle(one.vehicle) && placeOf(match.all[side], one.vehicle) < 0 && match.all[side].size() < kMost)
                match.all[side].push_back(one);
        }
    }
    return match;
}

// What a side has: that of the match, else that of the map. The names are those of the map.
inline std::vector<Choice> together(const List& map, const OfMatch& match, int team)
{
    if ((team != 1 && team != 2) || !match.own[team - 1])
        return map.of(team);
    std::vector<Choice> all = match.all[team - 1];
    for (Choice& one : all)
        for (int side = 1; side <= 2 && one.name.empty(); ++side)
        {
            const int there = placeOf(map.of(side), one.vehicle);
            one.name = there < 0 ? std::string() : map.of(side)[there].name;
        }
    return all;
}

// The lines of a script that speak of it, for whoever reads a map without playing it. The console has the same words (DropConsole.cpp).
inline bool line(List& list, const std::string& what, const std::vector<std::string>& with, std::string& why)
{
    static const char* const kLines[][2] = { { "setdropvehiclereload", "reload" }, { "setdropvehiclefirst", "first" }, { "setdropvehiclelimit", "limit" },
        { "setdropvehicleatonce", "atonce" }, { "setdropvehicleplayers", "players" }, { "setdropvehiclename", "name" } };
    const std::string prefix = "gamelogic.";
    std::string word;
    for (const char c : what)
        word += c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
    why.clear();
    if (word.compare(0, prefix.size(), prefix) != 0 || with.empty())
        return false;
    word.erase(0, prefix.size());
    const int team = std::atoi(with[0].c_str());
    if (word == "setteamdropvehicle" && with.size() >= 2)
        list.first(team, with[1]);
    else if (word == "addteamdropvehicle" && with.size() >= 2)
        list.add(team, with[1], why);
    else if (word == "setnumdropvehiclesforteam" && with.size() >= 2)
        list.total(team, std::atoi(with[1].c_str()));
    else if (word == "clearteamdropvehicles")
        list.clear(team);
    else
    {
        for (const auto& one : kLines)
            if (word == one[0] && with.size() >= 3)
            {
                list.tune(team, with[1], one[1], with[2], why);
                return true;
            }
        return false;
    }
    return true;
}

} // namespace drops
} // namespace command
} // namespace hfe
} // namespace dice

#endif // GAME_COMMAND_DROPLIST_H
