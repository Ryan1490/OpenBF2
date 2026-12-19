// [CHOSEN, not recovered] See LoadTimeline.h.

#include "BuildConfig.h"
#if !DEDICATED

#include "LoadTimeline.h"
#include "EventManager.h"
#include "LoadStat.h"       // NextLoadPart
#include "System.h"         // g_system's wall clock

#include <cstdio>
#include <ctime>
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
};

Entry s_entry;
bool  s_open = false;

double now() { return g_system->getWallClockTime(); }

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
    std::fprintf(file, "\n  Loading screen: %d repaints in %.2f s, %d left out\n", s_entry.repaints,
                 s_entry.repaintSeconds, s_entry.skipped);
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
    s_entry.level = level;
    s_entry.started = s_entry.phaseStarted = now();
    s_entry.phases.push_back(std::make_pair(std::string("Start"), 0.0));
    s_open = true;
}

void repainted(double seconds)
{
    if (!s_open)
        return;
    ++s_entry.repaints;
    s_entry.repaintSeconds += seconds;
}

void repaintSkipped()
{
    if (s_open)
        ++s_entry.skipped;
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
