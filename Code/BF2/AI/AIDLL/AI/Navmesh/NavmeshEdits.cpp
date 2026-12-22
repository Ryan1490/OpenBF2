// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshEdits.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace ai {

namespace {

const char* const kPrefix = "aiSettings.";
const char* const kHeading = "rem Changes made by hand to the bots' navigation mesh. Where two meet, the later line counts.";
const float kFarthest = 20000.0f;               // metres from the middle of a level
const std::size_t kMostChanges = 20000;
const float kSteepest = 1.0f, kNarrowest = 0.6f;        // of a floor that is laid: rise over run, metres
const float kMan = 3.0f;                        // a dab reaches this much further up and down than it is wide

struct Name
{
    const char* name;
    unsigned char bodies;
};

const Name kNames[] = {{"all", kAllBodies}, {"vehicles", kAllVehicles}, {"soldier", 1 << BodySoldier}, {"jeep", 1 << BodyJeep},
                       {"armour", 1 << BodyArmour}, {"tank", 1 << BodyTank}, {"boat", 1 << BodyBoat}};

std::string lower(std::string text)
{
    for (std::size_t i = 0; i < text.size(); ++i)
        text[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
    return text;
}

// To the hundredth, as text() writes them.
bool number(const std::string& text, float& out)
{
    char* end = 0;
    const double value = std::strtod(text.c_str(), &end);
    while (*end && std::isspace(static_cast<unsigned char>(*end)))
        ++end;
    if (text.empty() || *end || !(std::fabs(value) < 1e9))         // not a number either
        return false;
    out = static_cast<float>(std::floor(value * 100.0 + 0.5) / 100.0);
    return true;
}

bool place(const std::string& text, Vec3& out)
{
    const std::size_t first = text.find('/'), second = first == std::string::npos ? first : text.find('/', first + 1);
    return second != std::string::npos && number(text.substr(0, first), out.x)
        && number(text.substr(first + 1, second - first - 1), out.y) && number(text.substr(second + 1), out.z)
        && std::fabs(out.x) < kFarthest && std::fabs(out.y) < kFarthest && std::fabs(out.z) < kFarthest;
}

float between(const Vec3& a, const Vec3& b)
{
    return std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y) + (b.z - a.z) * (b.z - a.z));
}

std::string shown(const Vec3& at)
{
    char text[96];
    std::sprintf(text, "%.2f/%.2f/%.2f", at.x, at.y, at.z);
    return text;
}

std::string shown(float value)
{
    char text[32];
    std::sprintf(text, "%.2f", value);
    return text;
}

std::string suffix(unsigned char bodies, unsigned char usual)
{
    return bodies == usual ? std::string() : " " + navmeshBodiesName(bodies);
}

// The words of a line; what stands between quotes is one.
void split(const std::string& line, std::vector<std::string>& out)
{
    out.clear();
    for (std::size_t i = 0; i < line.size();)
    {
        if (std::isspace(static_cast<unsigned char>(line[i])))
        {
            ++i;
            continue;
        }
        const bool quoted = line[i] == '"';
        const std::size_t from = quoted ? i + 1 : i;
        std::size_t to = from;
        while (to < line.size() && (quoted ? line[to] != '"' : !std::isspace(static_cast<unsigned char>(line[to]))))
            ++to;
        out.push_back(line.substr(from, to - from));
        i = to + (quoted && to < line.size());
    }
}

// The command of a line without its object, empty when it is not one of ours.
std::string commandOf(const std::string& word)
{
    const std::string whole = lower(word), prefix = lower(kPrefix);
    const std::string name = whole.compare(0, prefix.size(), prefix) == 0 ? whole.substr(prefix.size()) : std::string();
    return NavmeshEdits::knows(name) ? name : std::string();
}

// `counts`: not within beginRem and endRem.
template <class F>
void eachLine(const std::string& text, const F& take)
{
    int remarks = 0;
    for (std::size_t from = 0, rank = 1; from < text.size(); ++rank)
    {
        std::size_t to = text.find('\n', from);
        to = to == std::string::npos ? text.size() : to;
        std::size_t end = to;
        while (end > from && (text[end - 1] == '\r' || text[end - 1] == '\n'))
            --end;
        const std::string line = text.substr(from, end - from);
        std::vector<std::string> first;
        split(line, first);
        const std::string word = first.empty() ? std::string() : lower(first[0]);
        remarks = word == "beginrem" ? remarks + 1 : word == "endrem" ? std::max(0, remarks - 1) : remarks;
        take(line, static_cast<int>(rank), !remarks);
        from = to + 1;
    }
}

bool isSame(const Vec3& a, const Vec3& b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

bool isSame(const NavmeshDab& a, const NavmeshDab& b)
{
    return a.kind == b.kind && isSame(a.at, b.at) && a.radius == b.radius && a.times == b.times && a.bodies == b.bodies;
}

bool isSame(const NavmeshPlank& a, const NavmeshPlank& b)
{
    return isSame(a.from, b.from) && isSame(a.to, b.to) && a.width == b.width && a.bodies == b.bodies;
}

bool isSame(const NavmeshIgnored& a, const NavmeshIgnored& b) { return a.name == b.name && a.bodies == b.bodies; }

// What stands in one list alone: all between where they begin and where they end alike.
template <class T, class F>
void unlike(const std::vector<T>& a, const std::vector<T>& b, const F& take)
{
    std::size_t first = 0, last = 0;
    while (first < a.size() && first < b.size() && isSame(a[first], b[first]))
        ++first;
    while (last < a.size() - first && last < b.size() - first && isSame(a[a.size() - 1 - last], b[b.size() - 1 - last]))
        ++last;
    for (std::size_t i = first; i + last < a.size(); ++i)
        take(a[i]);
    for (std::size_t i = first; i + last < b.size(); ++i)
        take(b[i]);
}

NavmeshBox boxOf(const NavmeshDab& one)
{
    const float high = one.radius + kMan;
    const NavmeshBox box = {{one.at.x - one.radius, one.at.y - high, one.at.z - one.radius},
                            {one.at.x + one.radius, one.at.y + high, one.at.z + one.radius}};
    return box;
}

NavmeshBox boxOf(const NavmeshPlank& one)
{
    Vec3 corners[4];
    one.corners(corners);
    NavmeshBox box = {corners[0], corners[0]};
    for (int i = 1; i < 4; ++i)
        navmeshWiden(box, corners[i]);
    return box;
}

} // namespace

void navmeshWiden(NavmeshBox& box, const Vec3& by)
{
    box.low.x = std::min(box.low.x, by.x);
    box.low.y = std::min(box.low.y, by.y);
    box.low.z = std::min(box.low.z, by.z);
    box.high.x = std::max(box.high.x, by.x);
    box.high.y = std::max(box.high.y, by.y);
    box.high.z = std::max(box.high.z, by.z);
}

unsigned char navmeshBodies(const std::string& name)
{
    const std::string asked = lower(name);
    for (std::size_t i = 0; i < sizeof(kNames) / sizeof(kNames[0]); ++i)
        if (asked == kNames[i].name)
            return kNames[i].bodies;
    // Several of them: jeep+armour.
    unsigned char bodies = 0;
    for (std::size_t from = 0; asked.find('+') != std::string::npos && from <= asked.size();)
    {
        const std::size_t to = std::min(asked.find('+', from), asked.size());
        const unsigned char one = navmeshBodies(asked.substr(from, to - from));
        if (!one)
            return 0;
        bodies = static_cast<unsigned char>(bodies | one);
        from = to + 1;
    }
    return bodies;
}

std::string navmeshBodiesName(unsigned char bodies)
{
    for (std::size_t i = 0; i < sizeof(kNames) / sizeof(kNames[0]); ++i)
        if (bodies == kNames[i].bodies)
            return kNames[i].name;
    std::string name;
    for (std::size_t i = 2; i < sizeof(kNames) / sizeof(kNames[0]); ++i)
        if (bodies & kNames[i].bodies)
            name += (name.empty() ? "" : "+") + std::string(kNames[i].name);
    return name;
}

bool NavmeshDab::covers(float x, float y, float z) const
{
    const float offX = x - at.x, offZ = z - at.z;
    return offX * offX + offZ * offZ <= radius * radius && std::fabs(y - at.y) <= radius + kMan;
}

void NavmeshPlank::corners(Vec3 (&out)[4]) const
{
    const float x = to.x - from.x, z = to.z - from.z, length = std::max(std::sqrt(x * x + z * z), 0.001f);
    const float sideX = -z / length * width * 0.5f, sideZ = x / length * width * 0.5f;
    const Vec3 corners[4] = {{from.x - sideX, from.y, from.z - sideZ}, {from.x + sideX, from.y, from.z + sideZ},
                             {to.x + sideX, to.y, to.z + sideZ}, {to.x - sideX, to.y, to.z - sideZ}};
    std::copy(corners, corners + 4, out);
}

void NavmeshEdits::clear()
{
    *this = NavmeshEdits();
}

bool NavmeshEdits::ignores(const std::string& name, unsigned char bodies) const
{
    for (std::size_t i = 0; i < ignored.size(); ++i)
        if ((ignored[i].bodies & bodies) && ignored[i].name == name)
            return true;
    return false;
}

void NavmeshEdits::changes(const NavmeshEdits& before, std::vector<NavmeshBox>& boxes, std::vector<std::string>& names) const
{
    unlike(before.dabs, dabs, [&](const NavmeshDab& one) { boxes.push_back(boxOf(one)); });
    unlike(before.planks, planks, [&](const NavmeshPlank& one) { boxes.push_back(boxOf(one)); });
    unlike(before.ignored, ignored, [&](const NavmeshIgnored& one) { names.push_back(one.name); });
}

bool NavmeshEdits::knows(const std::string& command)
{
    const std::string name = lower(command);
    return name == "closenavmesh" || name == "opennavmesh" || name == "avoidnavmesh" || name == "laynavmesh"
        || name == "joinnavmesh" || name == "ignorenavmesh";
}

bool NavmeshEdits::add(const std::string& command, const std::vector<std::string>& values, std::string& wrong)
{
    const std::string name = lower(command);
    const std::size_t count = values.size();
    const bool close = name == "closenavmesh", open = name == "opennavmesh", avoid = name == "avoidnavmesh";
    const std::string bodiesAt = close || open ? (count > 2 ? values[2] : "all")
                               : avoid || name == "laynavmesh" ? (count > 3 ? values[3] : "all")
                               : name == "joinnavmesh" ? (count > 4 ? values[4] : "soldier") : count > 1 ? values[1] : "all";
    const unsigned char bodies = navmeshBodies(bodiesAt);
    if (!knows(command))
    {
        wrong = "no such command";
        return false;
    }
    if (count > (close || open ? 3u : name == "ignorenavmesh" ? 2u : name == "joinnavmesh" ? 5u : 4u))
    {
        wrong = "more words than it takes";
        return false;
    }
    if (!bodies)
    {
        wrong = "soldier, jeep, armour, tank, boat, vehicles or all, not " + bodiesAt;
        return false;
    }
    if (size() >= kMostChanges)
    {
        wrong = "20000 changes at most";
        return false;
    }
    if (close || open || avoid)
    {
        NavmeshDab one = {close ? NavmeshDab::Close : open ? NavmeshDab::Open : NavmeshDab::Avoid, Vec3(), 0.0f, 1.0f, bodies};
        if (count < 2 || !place(values[0], one.at) || !number(values[1], one.radius) || !(one.radius >= 0.05f && one.radius <= 500.0f))
        {
            wrong = "a place x/y/z and a radius from 0.05 to 500 metres are needed";
            return false;
        }
        if (avoid)
        {
            float times = 4.0f;
            if (count > 2 && (!number(values[2], times) || !(times == 2.0f || times == 4.0f || times == 8.0f)))
            {
                wrong = "a metre there counts for 2, 4 or 8";
                return false;
            }
            one.times = times;
        }
        dabs.push_back(one);
        return true;
    }
    if (name == "laynavmesh")
    {
        NavmeshPlank one = {Vec3(), Vec3(), 2.0f, bodies};
        if (count < 2 || !place(values[0], one.from) || !place(values[1], one.to) || (count > 2 && !number(values[2], one.width))
            || !(one.width >= kNarrowest && one.width <= 100.0f))
        {
            wrong = "two places x/y/z and a width from 0.6 to 100 metres are needed";
            return false;
        }
        const float x = one.to.x - one.from.x, z = one.to.z - one.from.z, length = std::sqrt(x * x + z * z);
        if (!(length >= 0.2f && length <= 1000.0f) || std::fabs(one.to.y - one.from.y) > kSteepest * length)
        {
            wrong = "from 0.2 to 1000 metres long, and not steeper than 45 degrees";
            return false;
        }
        if (bodies == 1 << BodyBoat)
        {
            wrong = "a boat needs no floor";
            return false;
        }
        planks.push_back(one);
        return true;
    }
    if (name == "joinnavmesh")
    {
        NavmeshAddedWay one = {Vec3(), Vec3(), CrossJump, false, bodies};
        const std::string crossing = count > 2 ? lower(values[2]) : "jump";
        if (count < 2 || !place(values[0], one.from) || !place(values[1], one.to) || !(between(one.from, one.to) <= 1000.0f))
        {
            wrong = "two places x/y/z are needed, 1000 metres apart at most";
            return false;
        }
        if (crossing != "walk" && crossing != "jump" && crossing != "fall")
        {
            wrong = "walk, jump or fall, not " + crossing;
            return false;
        }
        if (count > 3 && values[3] != "0" && values[3] != "1")
        {
            wrong = "1 for a way that leads back as well, 0 for one that does not, and not " + values[3];
            return false;
        }
        one.crossing = static_cast<unsigned char>(crossing == "walk" ? CrossWalk : crossing == "fall" ? CrossFall : CrossJump);
        one.bothWays = count > 3 && values[3] == "1";
        ways.push_back(one);
        return true;
    }
    if (!count || values[0].empty())
    {
        wrong = "the name of an object template is needed";
        return false;
    }
    const NavmeshIgnored one = {lower(values[0]), bodies};
    ignored.push_back(one);
    return true;
}

std::string NavmeshEdits::text() const
{
    std::string out;
    for (std::size_t i = 0; i < ignored.size(); ++i)
        out += std::string(kPrefix) + "ignoreNavmesh " + ignored[i].name + suffix(ignored[i].bodies, kAllBodies) + "\r\n";
    for (std::size_t i = 0; i < planks.size(); ++i)
        out += std::string(kPrefix) + "layNavmesh " + shown(planks[i].from) + " " + shown(planks[i].to) + " " + shown(planks[i].width)
            + suffix(planks[i].bodies, kAllBodies) + "\r\n";
    for (std::size_t i = 0; i < dabs.size(); ++i)
    {
        const NavmeshDab& one = dabs[i];
        out += std::string(kPrefix) + (one.kind == NavmeshDab::Close ? "closeNavmesh " : one.kind == NavmeshDab::Open ? "openNavmesh "
            : "avoidNavmesh ") + shown(one.at) + " " + shown(one.radius);
        if (one.kind == NavmeshDab::Avoid)
            out += one.times < 3.0f ? " 2" : one.times < 6.0f ? " 4" : " 8";
        out += suffix(one.bodies, kAllBodies) + "\r\n";
    }
    for (std::size_t i = 0; i < ways.size(); ++i)
        out += std::string(kPrefix) + "joinNavmesh " + shown(ways[i].from) + " " + shown(ways[i].to)
            + (ways[i].crossing == CrossWalk ? " walk" : ways[i].crossing == CrossFall ? " fall" : " jump")
            + (ways[i].bothWays ? " 1" : " 0") + suffix(ways[i].bodies, 1 << BodySoldier) + "\r\n";
    return out;
}

void NavmeshEdits::read(const std::string& text, std::vector<std::string>& wrong)
{
    std::vector<std::string> words;
    eachLine(text, [&](const std::string& line, int rank, bool counts)
    {
        split(line, words);
        const std::string command = words.empty() ? std::string() : commandOf(words[0]);
        if (command.empty() || !counts)
            return;
        words.erase(words.begin());
        std::string why;
        if (!add(command, words, why))
        {
            char number[32];
            std::sprintf(number, "line %d: ", rank);
            wrong.push_back(number + why);
        }
    });
}

std::string NavmeshEdits::rewrite(const std::string& text) const
{
    std::string out, why;
    std::vector<std::string> words;
    NavmeshEdits had;
    eachLine(text, [&](const std::string& line, int, bool counts)
    {
        split(line, words);
        const std::string command = words.empty() ? std::string() : commandOf(words[0]);
        if (line != kHeading && (!counts || command.empty()))
            out += line + "\r\n";
        else if (line != kHeading && !had.add(command, std::vector<std::string>(words.begin() + 1, words.end()), why))
            out += "rem " + line + "\r\n";
    });
    while (out.size() >= 4 && out.compare(out.size() - 4, 4, "\r\n\r\n") == 0)
        out.erase(out.size() - 2);
    if (empty())
        return out;
    if (!out.empty())
        out += "\r\n";
    return out + kHeading + "\r\n" + this->text();
}

} // namespace ai
} // namespace hfe
} // namespace dice
