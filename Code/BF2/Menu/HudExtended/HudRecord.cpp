// [CHOSEN, not recovered] See HudRecord.h. The file is text: one line for each variable, then for each moment "@seconds", "number value" for what has changed, and
// "!Event" for what has happened.
#include "HudRecord.h"

#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

namespace {

const char kFirst[] = "OpenBF2 HUD record 1";

std::string closed(const std::string& text)                             // in one line
{
    std::string out;
    for (const char one : text)
        if (one == '\\')
            out += "\\\\";
        else if (one == '\n')
            out += "\\n";
        else if (one != '\r')
            out += one;
    return out;
}

std::string opened(const std::string& text)
{
    std::string out;
    for (size_t i = 0; i < text.size(); ++i)
        if (text[i] == '\\' && i + 1 < text.size())
            out += text[++i] == 'n' ? '\n' : text[i];
        else
            out += text[i];
    return out;
}

} // anonymous namespace

void Record::add(double time, const std::vector<std::string>& values, const std::vector<std::string>& events)
{
    Moment now;
    now.time = time;
    now.events = events;
    for (size_t i = 0; i < tracks.size() && i < values.size(); ++i)
        if (moments.empty() || i >= m_last.size() || m_last[i] != values[i])
        {
            Change change;
            change.track = static_cast<int>(i);
            change.value = values[i];
            now.changes.push_back(change);
        }
    m_last = values;
    if (moments.empty() || !now.changes.empty() || !now.events.empty())
        moments.push_back(now);
}

void Record::play(double time, int& at, std::vector<std::string>& values, std::vector<std::string>& events) const
{
    values.resize(tracks.size());
    if (at >= 0 && at < static_cast<int>(moments.size()) && moments[static_cast<size_t>(at)].time > time)
        at = -1;                                                        // back: from the beginning again, without what has happened there
    const bool again = at < 0;
    while (at + 1 < static_cast<int>(moments.size()) && moments[static_cast<size_t>(at + 1)].time <= time)
    {
        const Moment& next = moments[static_cast<size_t>(++at)];
        for (const Change& change : next.changes)
            values[static_cast<size_t>(change.track)] = change.value;
        if (!again || next.time >= time - 0.1)
            events.insert(events.end(), next.events.begin(), next.events.end());
    }
}

std::string Record::text() const
{
    std::string out = std::string(kFirst) + "\n";
    for (const Track& track : tracks)
        out += std::string(1, track.type) + " " + track.name + "\n";
    char number[64];
    for (const Moment& moment : moments)
    {
        std::snprintf(number, sizeof(number), "@%.3f\n", moment.time);
        out += number;
        for (const Change& change : moment.changes)
            out += std::to_string(change.track) + " " + closed(change.value) + "\n";
        for (const std::string& event : moment.events)
            out += "!" + event + "\n";
    }
    return out;
}

bool Record::read(const std::string& text, std::string& error)
{
    tracks.clear();
    moments.clear();
    m_last.clear();
    std::istringstream all(text);
    std::string        line;
    const auto         next = [&] {
        if (!std::getline(all, line))
            return false;
        while (!line.empty() && line.back() == '\r')
            line.pop_back();
        return true;
    };
    if (!next() || line != kFirst)
        return error = "it is no record of a HUD", false;
    for (int number = 2; next(); ++number)
    {
        const std::string there = "line " + std::to_string(number) + ": ";
        if (line.empty())
            continue;
        if (line[0] == '@')
        {
            Moment moment;
            char*  end = nullptr;
            moment.time = std::strtod(line.c_str() + 1, &end);
            if (*end || !(moment.time >= (moments.empty() ? 0.0 : moments.back().time)))
                return error = there + "the time goes on", false;
            moments.push_back(moment);
        }
        else if (line[0] == '!' && !moments.empty())
            moments.back().events.push_back(line.substr(1));
        else if (moments.empty())
        {
            if (line.size() < 3 || line[1] != ' ' || std::string("bifsw").find(line[0]) == std::string::npos)
                return error = there + "a variable is its type and its name", false;
            Track track;
            track.type = line[0];
            track.name = line.substr(2);
            tracks.push_back(track);
        }
        else
        {
            char*      end = nullptr;
            const long track = std::strtol(line.c_str(), &end, 10);
            if (end == line.c_str() || track < 0 || track >= static_cast<long>(tracks.size()) || (*end && *end != ' '))
                return error = there + "there is no variable of that number", false;
            Change change;
            change.track = static_cast<int>(track);
            change.value = opened(*end ? end + 1 : end);
            moments.back().changes.push_back(change);
        }
    }
    if (tracks.empty() || moments.empty())
        return error = "there is nothing in it", false;
    return true;
}

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice
