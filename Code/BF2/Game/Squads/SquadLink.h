// [CHOSEN, not recovered] docs/squads.md. What the server tells a player about the lead of his squad, and what he may ask for. Text, one
// fact a line, the first line "v 1"; a line that nobody knows is skipped, so either side may be newer than the other. Without the
// engine: Code/Tests/squad_rules.cpp. A client writes only to a server that has spoken first.
#ifndef GAME_SQUADS_SQUADLINK_H
#define GAME_SQUADS_SQUADLINK_H

#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace squads {

const unsigned int kStateBlock = 0x53514453u;           // "SQDS", server to client
const unsigned int kWishBlock = 0x5351444Fu;            // "SQDO", client to server
const std::size_t kWishBytes = 64;                      // more is no wish

struct Mark                                             // what a mate points at
{
    int   id = 0, player = -1, kind = 0;                // 0: look there, 1: danger
    float x = 0.0f, y = 0.0f, z = 0.0f, age = 0.0f;     // seconds, when it was told
};

struct Lead                                             // of the squad that he is in
{
    bool speaks = false;                                // false: the server does not know any of this
    bool names = false;                                 // a leader may name the next one
    int  change = 0;                                    // seconds until another one may be named
    int  spawn = 0;                                     // seconds until the squad may come in at its leader
    bool idle = false;                                  // the leader does nothing: a member may take the lead
    int  lies = 0;                                      // seconds that one lies there and can be helped up; 0: not told
    int  marks = 0;                                     // seconds that a mark stays; 0: this server has none
    std::vector<Mark> seen;                             // those of his squad
};

struct Wish
{
    enum What { Name, Take, Point };
    What  what = Name;
    int   player = -1;                                  // Name
    int   kind = 0;                                     // Point
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

inline Wish wishToName(int player)
{
    Wish wish;
    wish.player = player;
    return wish;
}
inline Wish wishToTake()
{
    Wish wish;
    wish.what = Wish::Take;
    return wish;
}

inline Wish wishToPoint(int kind, float x, float y, float z)
{
    Wish wish;
    wish.what = Wish::Point;
    wish.kind = kind;
    wish.x = x;
    wish.y = y;
    wish.z = z;
    return wish;
}

inline bool number(const std::string& text, int low, int high, int& value)
{
    char* end = 0;
    const long read = std::strtol(text.c_str(), &end, 10);
    if (end == text.c_str() || *end || read < low || read > high)
        return false;
    value = static_cast<int>(read);
    return true;
}

inline std::string write(const Lead& lead)
{
    std::ostringstream out;
    out << "v 1\nchange " << lead.change << "\nspawn " << lead.spawn << "\nidle " << (lead.idle ? 1 : 0) << "\nlies " << lead.lies << "\nnames " << (lead.names ? 1 : 0) << '\n';
    if (lead.marks > 0)
        out << "marks " << lead.marks << '\n';
    out.setf(std::ios::fixed);
    out.precision(1);
    for (const Mark& mark : lead.seen)
        out << "mark " << mark.id << ' ' << mark.player << ' ' << mark.kind << ' ' << mark.x << ' ' << mark.y << ' ' << mark.z << ' ' << mark.age << '\n';
    return out.str();
}
inline std::string write(const Wish& wish)
{
    std::ostringstream out;
    out << "v 1\n";
    out.setf(std::ios::fixed);
    out.precision(1);
    if (wish.what == Wish::Take)
        out << "take\n";
    else if (wish.what == Wish::Point)
        out << "point " << wish.kind << ' ' << wish.x << ' ' << wish.y << ' ' << wish.z << '\n';
    else
        out << "lead " << wish.player << '\n';
    return out.str();
}

// Text that is no such block leaves `lead` as it was and answers false.
inline bool read(const std::string& text, Lead& lead)
{
    std::istringstream in(text);
    std::string line, what, value;
    if (!std::getline(in, line) || line.compare(0, 2, "v ") != 0)
        return false;
    Lead next;
    next.speaks = true;
    int idle = 0;
    while (std::getline(in, line))
    {
        std::istringstream words(line);
        what.clear();
        value.clear();
        words >> what;
        if (what == "mark")
        {
            Mark mark;
            if (words >> mark.id >> mark.player >> mark.kind >> mark.x >> mark.y >> mark.z >> mark.age && next.seen.size() < 24)
                next.seen.push_back(mark);
            continue;
        }
        words >> value;
        if (what == "marks")
            number(value, 0, 600, next.marks);
        else if (what == "change")
            number(value, 0, 3600, next.change);
        else if (what == "spawn")
            number(value, 0, 3600, next.spawn);
        else if (what == "lies")
            number(value, 0, 3600, next.lies);
        else if (what == "idle" && number(value, 0, 1, idle))
            next.idle = idle != 0;
        else if (what == "names" && number(value, 0, 1, idle))
            next.names = idle != 0;
    }
    lead = next;
    return true;
}

// The first wish of a text; false when there is none.
inline bool read(const std::string& text, Wish& wish)
{
    if (text.size() > kWishBytes)
        return false;
    std::istringstream in(text);
    std::string line, what, value, more;
    if (!std::getline(in, line) || line.compare(0, 2, "v ") != 0)
        return false;
    while (std::getline(in, line))
    {
        std::istringstream words(line);
        what.clear();
        value.clear();
        more.clear();
        words >> what;
        if (what == "point")
        {
            Wish point;
            point.what = Wish::Point;
            if (!(words >> point.kind >> point.x >> point.y >> point.z))
                continue;
            wish = point;
            return true;
        }
        words >> value >> more;
        int player = -1;
        if (what == "take" && value.empty())
        {
            wish = wishToTake();
            return true;
        }
        if (what == "lead" && more.empty() && number(value, 0, 255, player))
        {
            wish = wishToName(player);
            return true;
        }
    }
    return false;
}

} // namespace squads
} // namespace hfe
} // namespace dice

#endif // GAME_SQUADS_SQUADLINK_H
