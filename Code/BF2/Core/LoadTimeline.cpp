// [CHOSEN, not recovered] See LoadTimeline.h.

#include "BuildConfig.h"
#if !DEDICATED

#include "LoadForecast.h"
#include "LoadTimeline.h"
#include "EventManager.h"
#include "LoadStat.h"       // NextLoadPart
#include "System.h"         // g_system's wall clock

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <map>
#include <thread>
#include <utility>
#include <vector>

namespace dice {
namespace hfe {
namespace loadtimeline {

namespace {

struct Entry
{
    std::string                                  level;
    double                                       started, phaseStarted;
    std::vector<std::pair<std::string, double> > phases;
    std::vector<std::string>                     notes;
    int                                          repaints, skipped;
    double                                       repaintSeconds;
    double                                       slowest;                   // the longest repaint
    double                                       lastRepaint, longest;      // the longest time without a repaint,
    std::string                                  longestIn;                 // and its phase
    int                                          waits;                     // of more than a twentieth of a second
    std::vector<std::pair<double, std::string> > still;                     // those of more than a tenth: phase, files around
    std::string                                  itemThen;                  // the file that was open at the last repaint
};

Entry s_entry;
bool  s_open = false;

LoadForecast s_forecast;
bool         s_expected = false;            // a screen is open and its load has not begun
bool         s_firstTime = false;
std::string  s_item;                        // the path of the last file
int          s_itemCount = 0;
std::map<std::string, int> s_usualCounts;   // by phase, from the last load
std::map<std::string, int> s_counts;
std::string  s_work, s_workIn;              // what is done once, and the phase it came in
double       s_workBegan = 0.0, s_workPart = 0.0;
std::thread::id s_thread;                   // the one that loads; sounds may stream on another

double now() { return g_system->getWallClockTime(); }

// A file by its name alone.
std::string nameOf(const std::string& path)
{
    const std::size_t slash = path.find_last_of("/\\"), begin = slash == std::string::npos ? 0 : slash + 1;
    const std::size_t dot = path.find('.', begin);
    return path.substr(begin, dot == std::string::npos ? dot : dot - begin);
}

void closePhase()
{
    const double t = now();
    s_entry.phases.back().second += t - s_entry.phaseStarted;
    s_entry.phaseStarted = t;
}

// Ends the running phase and starts the named one.
void phase(const std::string& name)
{
    if (s_entry.phases.back().first == name)
        return;
    closePhase();
    s_entry.phases.push_back(std::make_pair(name, 0.0));
    s_forecast.enter(name, s_entry.phaseStarted);
    s_itemCount = s_counts[name];
    s_item.clear();
}

// The phases of the last finished load of the level in LoadTime.log; else those of the last level loaded, else what is
// usual on a computer of 2026.
std::vector<LoadForecast::Phase> planFor(const std::string& level)
{
    static const LoadForecast::Phase kUsual[] = {
        { "Start", 0.1 }, { "Objects", 1.8 }, { "Terrain", 0.3 }, { "Templates", 0.4 }, { "Sounds", 0.5 }, { "AnimationSystems", 0.2 },
        { "Animations", 0.4 }, { "Collision", 0.1 }, { "Geometries", 1.0 }, { "Textures", 0.6 }, { "-", 0.7 }, { "Effects", 1.7 } };
    std::vector<LoadForecast::Phase> plan(kUsual, kUsual + sizeof(kUsual) / sizeof(kUsual[0]));
    std::FILE* const file = std::fopen("LoadTime.log", "rb");
    if (!file)
        return plan;
    std::fseek(file, 0, SEEK_END);
    const long size = std::ftell(file), read = size < 131072 ? size : 131072;
    std::string text(static_cast<std::size_t>(read), ' ');
    std::fseek(file, size - read, SEEK_SET);
    if (read)
        text.resize(std::fread(&text[0], 1, text.size(), file));
    std::fclose(file);
    // "2026-01-31 20:15:00 Levels/x/: 6.14 s", then "  Start 0.13 | Collision Meshes 0.00 | ...".
    std::size_t found = text.rfind(" " + level + ": ");
    while (found != std::string::npos && text.compare(found + level.size() + 3, 11, "interrupted") == 0)
        found = found ? text.rfind(" " + level + ": ", found - 1) : std::string::npos;
    s_firstTime = found == std::string::npos;
    s_usualCounts.clear();
    if (!s_firstTime)
    {
        // "  Files: Objects 812 | Sounds 356 | ..." of the same entry, which ends where the next line with a date begins.
        const std::size_t files = text.find("\n  Files: ", found), next = text.find("\n2", found);
        if (files != std::string::npos && (next == std::string::npos || files < next))
        {
            const std::string line = text.substr(files + 10, text.find('\n', files + 1) - files - 10) + " |";
            for (std::size_t at = 0, bar; at < line.size() && (bar = line.find(" |", at)) != std::string::npos; at = bar + 3)
            {
                const std::string one = line.substr(at, bar - at);
                const std::size_t space = one.rfind(' ');
                if (space != std::string::npos)
                    s_usualCounts[one.substr(0, space)] = std::atoi(one.c_str() + space);
            }
        }
    }
    if (found == std::string::npos)
        found = text.rfind(" s\n  Start ");
    const std::size_t line = found == std::string::npos ? found : text.find("\n  ", found);
    if (line == std::string::npos)
        return plan;
    std::string phases = text.substr(line + 3, text.find('\n', line + 1) - line - 3) + " |";
    std::vector<LoadForecast::Phase> last;
    double total = 0.0;
    for (std::size_t at = 0, bar; (bar = phases.find(" |", at)) != std::string::npos; at = bar + 3)
    {
        const std::string one = phases.substr(at, bar - at);
        const std::size_t space = one.rfind(' ');
        if (space == std::string::npos)
            break;
        const LoadForecast::Phase phase = { one.substr(0, space), std::atof(one.c_str() + space) };
        if (phase.name == "Navmesh")                // it is on disk since then
            continue;
        if (!last.empty() && last.back().name == phase.name)    // the two halves around it
            last.back().seconds += phase.seconds;
        else
            last.push_back(phase);
        total += phase.seconds;
        if (bar + 3 > phases.size())
            break;
    }
    return total > 0.2 ? last : plan;
}

// The two events that name a part of the load: the next load part, whose name may be null, and the
// loading screen's debug text, such as "Loading Sounds..".
class Listener : public IEventListener
{
public:
    virtual void handleEvent(EventCategory category, unsigned int id, EventNode*, void* data)
    {
        if (!s_open || !data)
            return;
        if (category == ECCore && id == 4)
        {
            const char* const name = static_cast<const NextLoadPart*>(data)->name;
            phase(name ? name : "-");
        }
        else if (category == ECHud && id == 7)
        {
            std::string text = static_cast<const char*>(data);
            if (text.compare(0, 8, "Loading ") == 0)
                text.erase(0, 8);
            text.erase(text.find_last_not_of('.') + 1);
            phase(text);
        }
    }
};

Listener s_listener;
bool     s_listening = false;

void write(bool finished)
{
    s_open = false;
    std::FILE* const file = std::fopen("LoadTime.log", "a");
    if (!file)
        return;
    char when[32] = "";
    const std::time_t clock = std::time(0);
    if (const std::tm* const local = std::localtime(&clock))
        std::strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", local);
    std::fprintf(file, "%s %s: ", when, s_entry.level.c_str());
    if (finished)
        std::fprintf(file, "%.2f s\n ", s_entry.phaseStarted - s_entry.started);
    else
        std::fprintf(file, "interrupted\n ");
    for (std::size_t i = 0; i < s_entry.phases.size(); ++i)
        std::fprintf(file, "%s %s %.2f", i ? " |" : "", s_entry.phases[i].first.c_str(), s_entry.phases[i].second);
    std::fprintf(file, "\n  Loading screen: %d repaints in %.2f s, the longest %.3f s, %d left out; %d times more than 0.05 s without one, %.2f s at most (%s)\n",
                 s_entry.repaints, s_entry.repaintSeconds, s_entry.slowest, s_entry.skipped, s_entry.waits, s_entry.longest,
                 s_entry.longestIn.c_str());
    std::sort(s_entry.still.rbegin(), s_entry.still.rend());
    for (std::size_t i = 0; i < s_entry.still.size() && i < 8; ++i)
        std::fprintf(file, "%s %.2f s %s%s", i ? " |" : "  Still:", s_entry.still[i].first, s_entry.still[i].second.c_str(),
                     i + 1 == s_entry.still.size() || i == 7 ? "\n" : "");
    std::fprintf(file, "  Files:");
    const char* between = " ";
    for (std::map<std::string, int>::const_iterator one = s_counts.begin(); one != s_counts.end(); ++one)
        if (one->second)
        {
            std::fprintf(file, "%s%s %d", between, one->first.c_str(), one->second);
            between = " | ";
        }
    std::fprintf(file, "\n");
    for (std::size_t i = 0; i < s_entry.notes.size(); ++i)
        std::fprintf(file, "  %s\n", s_entry.notes[i].c_str());
    std::fclose(file);
}

} // namespace

void begin(const std::string& level)
{
    if (!g_system)
        return;
    if (s_open)
        write(false);
    if (!s_listening && eventManager)
    {
        eventManager->registerEventHandler(ECCore, &s_listener, 0);
        eventManager->registerEventHandler(ECHud, &s_listener, 0);
        s_listening = true;
    }
    s_entry = Entry();
    s_thread = std::this_thread::get_id();
    s_counts.clear();
    s_item.clear();
    s_itemCount = 0;
    s_firstTime = true;                         // planFor() knows better when there is a log
    s_entry.level = level;
    const std::vector<LoadForecast::Phase> plan = planFor(level);
    s_entry.started = s_entry.phaseStarted = s_entry.lastRepaint = now();
    s_entry.phases.push_back(std::make_pair(std::string("Start"), 0.0));
    s_open = true;
    s_forecast.begin(plan, s_entry.started, s_firstTime ? 0.1 : 0.03);
    s_forecast.enter("Start", s_entry.started);
    s_expected = false;
}

void repainted(double seconds)
{
    if (!s_open)
        return;
    ++s_entry.repaints;
    const double t = now(), without = t - seconds - s_entry.lastRepaint;
    s_entry.lastRepaint = t;
    if (without > 0.05)
        ++s_entry.waits;
    if (without > s_entry.longest)
    {
        s_entry.longest = without;
        s_entry.longestIn = s_entry.phases.back().first;
    }
    if (without > 0.1)
    {
        char from[32];
        std::snprintf(from, sizeof(from), "at %.2f, ", t - seconds - without - s_entry.started);
        s_entry.still.push_back(std::make_pair(without, from + s_entry.phases.back().first + " (" + nameOf(s_entry.itemThen) + " to " + nameOf(s_item) + ")"));
    }
    s_entry.itemThen = s_item;
    s_entry.repaintSeconds += seconds;
    s_entry.slowest = (std::max)(s_entry.slowest, seconds);
}

void repaintSkipped()
{
    if (s_open)
        ++s_entry.skipped;
}

void screenOpened() { s_expected = !s_open; }

double shown() { return s_expected || !g_system ? 0.0 : s_forecast.advance(now()); }
double secondsLeft() { return s_expected || !g_system ? 0.0 : s_forecast.secondsLeft(now()); }
std::string phase() { return s_open ? s_entry.phases.back().first : std::string(); }

void opened(const std::string& path)
{
    if (!s_open || std::this_thread::get_id() != s_thread)
        return;
    s_itemCount = ++s_counts[s_entry.phases.back().first];
    s_item = path;
}

std::string item(int& count, int& usual)
{
    count = s_itemCount;
    const std::map<std::string, int>::const_iterator found = s_usualCounts.find(phase());
    usual = found == s_usualCounts.end() ? 0 : found->second;
    return s_open ? nameOf(s_item) : std::string();
}

bool firstTime() { return s_open && s_firstTime; }

void working(const std::string& name, int done, int count)
{
    if (!g_system || (count <= 0 && s_work.empty()))
        return;
    const double t = now();
    if (count <= 0)
    {
        s_work.clear();
        if (s_open)
        {
            s_forecast.back(t);
            phase(s_workIn);
        }
        return;
    }
    if (s_work.empty())
    {
        s_work = name;
        s_workBegan = t;
        s_workIn = phase();
        if (s_open)
            phase(name);
    }
    s_workPart = (std::min)(1.0, (std::max)(0.0, static_cast<double>(done) / count));
    if (s_open)                                     // some ten seconds for a level of 2 km, until there is a pace to go by
        s_forecast.aside(s_workPart > 0.03 ? (t - s_workBegan) * (1.0 - s_workPart) / s_workPart : 10.0, t);
}

std::string work(double& part)
{
    part = s_workPart;
    return s_work;
}

void note(const std::string& text)
{
    if (s_open)
        s_entry.notes.push_back(text);
}

void end()
{
    if (!s_open)
        return;
    closePhase();
    write(true);
    s_forecast.finish();
}

void shutdown()
{
    if (s_open)
        write(false);
    if (s_listening && eventManager)
    {
        eventManager->unregisterEventHandler(ECCore, &s_listener);
        eventManager->unregisterEventHandler(ECHud, &s_listener);
    }
    s_listening = false;
}

} // namespace loadtimeline
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
