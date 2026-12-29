// [CHOSEN, not recovered] docs/command-assets.md, "The scan". The line of a satellite: where it is after so many seconds, and whom it has just gone over. The server finds people
// by it and a client draws it by it, so that a mark comes where the line is. No engine in it: Code/Tests/scan_line.cpp.
#ifndef GAME_COMMAND_SCANLINE_H
#define GAME_COMMAND_SCANLINE_H

#include <algorithm>
#include <cmath>
#include <string>

namespace dice {
namespace hfe {
namespace command {
namespace scan {

enum Way { Pass, Back, Strip };             // once over the level, as in the original; there and back; once over a strip of it

const double kBackTakes = 2.0;              // times the seconds of one pass
const double kStripTakes = 0.5;             // it has less to look at

inline bool wayOf(const std::string& word, Way& way)
{
    way = word == "back" ? Back : word == "strip" ? Strip : Pass;
    return word == "pass" || word == "back" || word == "strip";
}
inline bool sideOf(const std::string& word, bool& south)
{
    south = word == "south";
    return word == "east" || word == "south";
}

struct Line
{
    bool   on = false;
    bool   south = false;                   // it goes from the north to the south, else from the west to the east as in the original
    bool   back = false;                    // and comes back
    double from = 0.0, to = 0.0;            // metres on its way: where it begins, and where it ends or turns round
    double low = -1.0e9, high = 1.0e9;      // metres across it: what it goes over
    double takes = 11.0;                    // seconds, the way back included
};

// `whole`: how wide the level is, its middle at 0. `usual`: seconds of one pass. `pace`: in percent of that. x, z, half: the middle of a strip and half its width.
inline Line lineOf(Way way, bool south, double whole, double usual, double pace, double x, double z, double half)
{
    Line line;
    line.on = whole > 0.0 && usual > 0.0 && pace > 0.0;
    line.south = south;
    line.back = way == Back;
    line.from = south ? 0.5 * whole : -0.5 * whole;
    line.to = -line.from;
    line.takes = line.on ? usual * 100.0 / pace * (way == Back ? kBackTakes : way == Strip ? kStripTakes : 1.0) : 0.0;
    if (way == Strip)
    {
        line.low = (south ? x : z) - half;
        line.high = (south ? x : z) + half;
    }
    return line;
}

// Where it is on its way after so many seconds. False: it has not set out, or it is over.
inline bool isAt(const Line& line, double seconds, double& at, bool& returns)
{
    returns = false;
    if (!line.on || !(line.takes > 0.0) || !(seconds >= 0.0) || seconds > line.takes)
        return false;
    double part = seconds / line.takes;
    if (line.back)
    {
        returns = part > 0.5;
        part = returns ? 2.0 - 2.0 * part : 2.0 * part;
    }
    at = line.from + (line.to - line.from) * part;
    return true;
}

// It has gone over that place since `before`, seconds as well; below 0: it had not set out then.
inline bool passes(const Line& line, double east, double north, double before, double seconds)
{
    const double way = line.south ? north : east, across = line.south ? east : north;
    if (!line.on || !(line.takes > 0.0) || !(across >= line.low) || !(across <= line.high) || line.to == line.from)
        return false;
    const double part = (way - line.from) / (line.to - line.from);
    if (!(part >= 0.0) || part > 1.0)
        return false;
    const auto within = [&](double when) { return seconds >= when && (before < when || before < 0.0); };
    return line.back ? within(0.5 * part * line.takes) || within((1.0 - 0.5 * part) * line.takes) : within(part * line.takes);
}

} // namespace scan
} // namespace command
} // namespace hfe
} // namespace dice

#endif // GAME_COMMAND_SCANLINE_H
