// [CHOSEN, not recovered] docs/command-assets.md, "Along a way". A way that a drone flies along: where it is after so many metres, what it has the time for, the corners
// of a line drawn by hand, and how it is said to the server. No engine: Code/Tests/flight_route.cpp.
#ifndef GAME_COMMAND_ROUTE_H
#define GAME_COMMAND_ROUTE_H

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace command {
namespace route {

struct Place { float x = 0.0f, z = 0.0f; };

const std::size_t kPlaces = 12;             // the server takes no more of them. The first one is where it begins
const float kSpeed = 22.0f;                 // metres a second, where nobody has written how fast

// At the end it stays there, turns back, or goes on to the first place and around again. "still": it has no way.
enum End { Still = -1, Once, Back, Loop };
inline int endOf(const std::string& word) { return word == "once" ? Once : word == "back" ? Back : word == "loop" ? Loop : Still; }

// Not hypot: Python's headers make a macro of that name.
inline float apart(const Place& a, const Place& b) { return std::sqrt((b.x - a.x) * (b.x - a.x) + (b.z - a.z) * (b.z - a.z)); }

// The places as it comes to them, and for a loop the first one again.
inline std::vector<Place> legs(const std::vector<Place>& way, int end)
{
    std::vector<Place> all = way;
    if (end == Loop && way.size() > 1)
        all.push_back(way.front());
    return all;
}

inline float lengthOf(const std::vector<Place>& all)
{
    float metres = 0.0f;
    for (std::size_t i = 1; i < all.size(); ++i)
        metres += apart(all[i - 1], all[i]);
    return metres;
}

struct Stand { Place at; float heading = 0.0f; bool moves = false; };          // heading: where it goes, or has gone, in degrees from north

inline Stand after(const std::vector<Place>& way, int end, float metres)
{
    Stand now;
    if (way.empty())
        return now;
    const std::vector<Place> all = legs(way, end);
    const float whole = lengthOf(all);
    now.at = way.front();
    if (!(whole > 0.0f))
        return now;
    metres = (std::max)(0.0f, metres);
    bool returns = false;
    now.moves = true;
    if (end == Loop)
        metres = std::fmod(metres, whole);
    else if (end == Back)
    {
        metres = std::fmod(metres, 2.0f * whole);
        returns = metres > whole;
        metres = returns ? 2.0f * whole - metres : metres;
    }
    else if (metres >= whole)
    {
        metres = whole;
        now.moves = false;
    }
    for (std::size_t i = 1; i < all.size(); ++i)
    {
        const float leg = apart(all[i - 1], all[i]);
        if (!(leg > 0.0f))
            continue;
        const float part = (std::min)(1.0f, metres / leg), x = all[i].x - all[i - 1].x, z = all[i].z - all[i - 1].z;
        now.at.x = all[i - 1].x + part * x;
        now.at.z = all[i - 1].z + part * z;
        const float turn = 57.2957795f * std::atan2(returns ? -x : x, returns ? -z : z);
        now.heading = turn < 0.0f ? turn + 360.0f : turn;
        if (metres <= leg)
            break;
        metres -= leg;
    }
    return now;
}

// What it flies over in so many metres, once along it, and the rest that it never comes to.
inline void split(const std::vector<Place>& way, int end, float metres, std::vector<Place>& flown, std::vector<Place>& never)
{
    flown.clear();
    never.clear();
    for (const Place& next : legs(way, end))
    {
        if (!never.empty() || flown.empty())
        {
            (never.empty() ? flown : never).push_back(next);
            continue;
        }
        const float leg = apart(flown.back(), next);
        if (leg <= metres)
        {
            metres -= leg;
            flown.push_back(next);
            continue;
        }
        const float part = leg > 0.0f ? (std::max)(0.0f, metres) / leg : 0.0f;
        Place there;
        there.x = flown.back().x + part * (next.x - flown.back().x);
        there.z = flown.back().z + part * (next.z - flown.back().z);
        flown.push_back(there);
        never.push_back(there);
        never.push_back(next);
    }
}

inline float beside(const Place& at, const Place& from, const Place& to)       // metres from that line
{
    const float x = to.x - from.x, z = to.z - from.z, square = x * x + z * z;
    const float part = square > 0.0f ? (std::max)(0.0f, (std::min)(1.0f, ((at.x - from.x) * x + (at.z - from.z) * z) / square)) : 0.0f;
    Place foot;                                 // `near` is a word of Windows
    foot.x = from.x + part * x;
    foot.z = from.z + part * z;
    return apart(at, foot);
}

// A hand is not steady: only the corners that matter, `loose` metres and more off the straight way, and no more than `most` places.
inline std::vector<Place> plain(const std::vector<Place>& drawn, std::size_t most = kPlaces, float loose = 9.0f)
{
    std::vector<Place> all;
    for (const Place& one : drawn)
        if (all.empty() || apart(all.back(), one) >= 1.0f)
            all.push_back(one);
    while (all.size() > 2)
    {
        std::size_t least = 0;
        float worth = 1.0e9f;
        for (std::size_t i = 1; i + 1 < all.size(); ++i)
        {
            const float away = beside(all[i], all[i - 1], all[i + 1]);
            if (away < worth)
            {
                worth = away;
                least = i;
            }
        }
        if (worth > loose && all.size() <= most)
            break;
        all.erase(all.begin() + least);
    }
    return all;
}

// "w120/-40/300/-20": whole metres, x and z of each place.
inline std::string write(const std::vector<Place>& way)
{
    std::string text = "w";
    for (std::size_t i = 0; i < way.size(); ++i)
        text += (i ? "/" : "") + std::to_string(static_cast<int>(std::floor(way[i].x + 0.5f))) + "/" + std::to_string(static_cast<int>(std::floor(way[i].z + 0.5f)));
    return text;
}
inline bool read(const std::string& text, std::vector<Place>& way)
{
    way.clear();
    if (text.size() < 2 || text[0] != 'w')
        return false;
    std::vector<Place> all;
    const char* from = text.c_str() + 1;
    for (;;)
    {
        Place one;
        float* const parts[] = { &one.x, &one.z };
        for (int i = 0; i < 2; ++i)
        {
            char* end = 0;
            const long whole = std::strtol(from, &end, 10);
            if (end == from || whole <= -20000 || whole >= 20000 || (i == 0 ? *end != '/' : *end != '/' && *end))
                return false;
            *parts[i] = static_cast<float>(whole);
            from = *end ? end + 1 : end;
        }
        all.push_back(one);
        if (all.size() > kPlaces)
            return false;
        if (!*from)
            break;
    }
    if (all.size() < 2 || text[text.size() - 1] == '/')
        return false;
    way.swap(all);
    return true;
}

} // namespace route
} // namespace command
} // namespace hfe
} // namespace dice

#endif // GAME_COMMAND_ROUTE_H
