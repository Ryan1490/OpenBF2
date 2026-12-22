// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshProgress.h"

#include <cctype>
#include <cstdio>
#include <cstring>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace navmesh {

namespace {

const char* const kStates[] = {"waiting", "making", "written", "kept", "skipped", "failed"};
const int kStateCount = 6;
const char* const kGoing = "going";
const char* const kOver = "over";
const char* const kStopped = "stopped";

std::string lower(std::string text)
{
    for (std::size_t i = 0; i < text.size(); ++i)
        text[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
    return text;
}

std::string clean(std::string text)
{
    for (std::size_t i = 0; i < text.size(); ++i)
        if (text[i] == '\n' || text[i] == '\r' || text[i] == '\t')
            text[i] = ' ';
    return text;
}

void put(std::string& out, const char* what, const std::string& text)
{
    if (!text.empty())
        out += std::string(what) + "\t" + clean(text) + "\n";
}

std::vector<std::string> split(const std::string& text, char at)
{
    std::vector<std::string> parts(1);
    for (std::size_t i = 0; i < text.size(); ++i)
        if (text[i] == at)
            parts.push_back(std::string());
        else if (text[i] != '\r')
            parts.back() += text[i];
    return parts;
}

LevelProgress left(const std::string& name, const std::string& why, LevelProgress::State state = LevelProgress::Skipped)
{
    LevelProgress one;
    one.name = name;
    one.state = state;
    one.note = why;
    return one;
}

} // namespace

bool selectsMeshes(const std::string& aiFile)
{
    bool selects = false;                                           // the last of them counts, as it does for the game
    const std::vector<std::string> lines = split(lower(aiFile), '\n');
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        char name[64] = "", value[64] = "";
        if (std::sscanf(lines[i].c_str(), "%63s %63s", name, value) == 2 && !std::strcmp(name, "aisettings.navigationsystem"))
            selects = !std::strcmp(value, "advanced");
    }
    return selects;
}

const char* nameOf(LevelProgress::State state) { return kStates[state]; }

int Progress::count(LevelProgress::State state) const
{
    int found = 0;
    for (std::size_t i = 0; i < levels.size(); ++i)
        found += levels[i].state == state;
    return found;
}

int Progress::current() const
{
    for (std::size_t i = 0; i < levels.size(); ++i)
        if (levels[i].state == LevelProgress::Making)
            return static_cast<int>(i);
    return -1;
}

void Progress::giveUp()
{
    for (std::size_t i = 0; i < levels.size(); ++i)
        if (levels[i].state == LevelProgress::Making || levels[i].state == LevelProgress::Waiting)
            levels[i] = left(levels[i].name, "stopped before it was made");
    over = stopped = true;
}

std::string Progress::text() const
{
    std::string out;
    for (std::size_t i = 0; i < levels.size(); ++i)
    {
        const LevelProgress& one = levels[i];
        char numbers[96];
        std::sprintf(numbers, "\t%s\t%d\t%.1f\t%u\n", kStates[one.state], one.percent, one.seconds, one.bytes);
        out += "level\t" + clean(one.name) + numbers;
        for (std::size_t j = 0; j < one.flags.size(); ++j)
            put(out, "flag", one.flags[j]);
        for (std::size_t j = 0; j < one.vehicles.size(); ++j)
            put(out, "vehicle", one.vehicles[j]);
        put(out, "note", one.note);
    }
    return out + (stopped ? kStopped : over ? kOver : kGoing) + "\n";
}

bool Progress::read(const std::string& text)
{
    Progress next;
    if (text.empty() || text[text.size() - 1] != '\n')
        return false;
    bool ends = false;
    const std::vector<std::string> lines = split(text, '\n');
    for (std::size_t i = 0; i + 1 < lines.size(); ++i)
    {
        const std::vector<std::string> words = split(lines[i], '\t');
        if (ends)
            return false;
        if (words.size() == 1 && (words[0] == kGoing || words[0] == kOver || words[0] == kStopped))
        {
            next.stopped = words[0] == kStopped;
            next.over = next.stopped || words[0] == kOver;
            ends = true;
        }
        else if (words.size() == 6 && words[0] == "level")
        {
            LevelProgress one;
            int state = 0;
            while (state < kStateCount && words[2] != kStates[state])
                ++state;
            if (state == kStateCount)
                return false;
            one.name = words[1];
            one.state = static_cast<LevelProgress::State>(state);
            one.percent = std::atoi(words[3].c_str());
            one.seconds = std::atof(words[4].c_str());
            one.bytes = static_cast<unsigned int>(std::strtoul(words[5].c_str(), 0, 10));
            next.levels.push_back(one);
        }
        else if (words.size() == 2 && !next.levels.empty())
        {
            LevelProgress& one = next.levels.back();
            if (words[0] == "flag")
                one.flags.push_back(words[1]);
            else if (words[0] == "vehicle")
                one.vehicles.push_back(words[1]);
            else if (words[0] == "note")
                one.note = words[1];
        }
        else
            return false;
    }
    if (!ends)
        return false;
    *this = next;
    return true;
}

std::string describe(const LevelProgress& level)
{
    char text[128];
    std::string out = level.name + ": ";
    if (level.state == LevelProgress::Written)
    {
        std::sprintf(text, "written, %.1f MB in %.0f s; flags nobody gets to: %u, vehicles: %u", level.bytes / 1048576.0, level.seconds,
                     static_cast<unsigned int>(level.flags.size()), static_cast<unsigned int>(level.vehicles.size()));
        out += text;
    }
    else if (level.state == LevelProgress::Making)
    {
        std::sprintf(text, "%d %%", level.percent);
        out += text;
    }
    else
        out += level.state == LevelProgress::Failed ? "FAILED" : kStates[level.state];
    return level.note.empty() ? out : out + (level.state == LevelProgress::Written ? "; " : ", ") + level.note;
}

void choose(const std::string& asked, const std::vector<LevelFound>& found, std::vector<LevelOrder>& orders,
            std::vector<LevelProgress>& rest)
{
    std::vector<std::string> names = split(asked, ',');
    for (std::size_t i = names.size(); i-- > 0;)
    {
        const std::size_t first = names[i].find_first_not_of(" \""), last = names[i].find_last_not_of(" \"");
        names[i] = first == std::string::npos ? std::string() : lower(names[i].substr(first, last - first + 1));
        if (names[i].empty())
            names.erase(names.begin() + i);
    }
    bool all = names.empty();
    std::vector<char> known(names.size(), 0);
    for (std::size_t i = 0; i < names.size(); ++i)
        if (names[i] == "all")
            all = known[i] = 1;
    for (std::size_t i = 0; i < found.size(); ++i)
    {
        const LevelFound& level = found[i];
        bool named = false;
        for (std::size_t j = 0; j < names.size(); ++j)
            if (names[j] == lower(level.name))
                named = known[j] = 1;
        if (!named && !all)
            continue;
        if (!level.isMods)
        {
            if (named)
                rest.push_back(left(level.name, "it belongs to another mod: prepare that one", LevelProgress::Failed));
        }
        else if (!level.size)
            rest.push_back(left(level.name, "it has no co-operative game, and bots play no other"));
        else if (!level.hasAi)
            rest.push_back(left(level.name, "it has no AI/AI.ai, or its server.zip cannot be read: no bots play there"));
        else if (level.hasMesh && !named)
            rest.push_back(left(level.name, "it has a mesh of its own; name it to make another", LevelProgress::Kept));
        else
        {
            const LevelOrder order = {i, named};
            orders.push_back(order);
        }
    }
    for (std::size_t i = 0; i < names.size(); ++i)
        if (!known[i])
            rest.push_back(left(names[i], "the mod has no level of that name", LevelProgress::Failed));
}

} // namespace navmesh
} // namespace hfe
} // namespace dice
