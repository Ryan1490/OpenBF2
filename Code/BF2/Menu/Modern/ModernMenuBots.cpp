// [CHOSEN, not recovered] See ModernMenuBots.h. The dedicated server makes the meshes; this starts it, stops it and says how far it is.

#include "../../Core/BuildConfig.h"
#if !DEDICATED && defined(_WIN32)

#include "ModernMenuBots.h"

#include "../../Game/NavmeshPreparation.h"

#include <windows.h>

namespace dice {
namespace hfe {
namespace modern {
namespace bots {
namespace {

using modernmenu::Kind;
using modernmenu::SettingRow;

const char* const kAll = "navmesh.all";
const char* const kLevel = "navmesh.level";
const char* const kOne = "navmesh.one";

struct State
{
    std::vector<navmesh::LevelFound> levels;
    std::size_t chosen = 0;
    bool        runs = false, stops = false;
    bool        isOurs = false;             // and at levels of this mod, not of another one
    ULONGLONG   shown = 0, nextLook = 0;
    std::string notice, about;
    ULONGLONG   noticeUntil = 0;            // 0: as long as it is at work
};

State& state()
{
    static State value;
    return value;
}

void tell(const std::string& what, const std::string& about = std::string(), ULONGLONG milliseconds = 0)
{
    State& s = state();
    s.notice = what;
    s.about = about;
    s.noticeUntil = milliseconds ? GetTickCount64() + milliseconds : 0;
}

void tellHowFar(const navmesh::Progress& progress)
{
    const int current = progress.current();
    if (state().stops)
        return tell("navmesh.stopping");
    if (progress.over || current < 0)
        return tell("navmesh.starting");
    int rank = 0, count = 0;
    for (std::size_t i = 0; i < progress.levels.size(); ++i)
    {
        const navmesh::LevelProgress::State its = progress.levels[i].state;
        if (its == navmesh::LevelProgress::Kept || its == navmesh::LevelProgress::Skipped)
            continue;
        ++count;
        if (static_cast<int>(i) <= current)
            ++rank;
    }
    const navmesh::LevelProgress& one = progress.levels[current];
    tell("navmesh.going", std::to_string(rank) + "/" + std::to_string(count) + ", " + one.name + ", " + std::to_string(one.percent) + " %");
}

void tellTheEnd(const navmesh::Progress& progress)
{
    const ULONGLONG kLong = 30000;
    std::string failed;
    for (const navmesh::LevelProgress& one : progress.levels)
        if (one.state == navmesh::LevelProgress::Failed)
            failed += (failed.empty() ? "" : ", ") + one.name;
    const int written = progress.count(navmesh::LevelProgress::Written);
    if (!failed.empty())
        tell("navmesh.failed", failed, kLong);
    else if (state().stops || (progress.stopped && !progress.levels.empty()))
        tell("navmesh.stopped", std::to_string(written), kLong);
    else if (progress.levels.empty())
        tell("navmesh.nothing", std::string(), kLong);
    else if (written)
        tell("navmesh.done", std::to_string(written), kLong);
    else
        tell(progress.count(navmesh::LevelProgress::Kept) ? "navmesh.none" : "navmesh.unfit", std::string(), kLong);
}

void readLevels()
{
    State& s = state();
    const std::string before = s.chosen < s.levels.size() ? s.levels[s.chosen].name : std::string();
    s.levels = navmesh::isUsed() ? navmesh::levels() : std::vector<navmesh::LevelFound>();
    s.chosen = 0;
    for (std::size_t i = 0; i < s.levels.size(); ++i)
        if (s.levels[i].name == before)
            s.chosen = i;
}

void look()
{
    State& s = state();
    const ULONGLONG now = GetTickCount64();
    if (now - s.shown > 2000)               // the page has just been opened
        readLevels();
    s.shown = now;
    if (now < s.nextLook)
        return;
    s.nextLook = now + 500;
    const bool runs = navmesh::isRunning();
    navmesh::Progress progress;
    if (runs)
    {
        s.isOurs = (navmesh::look(progress) && !progress.over) || s.isOurs;
        if (s.isOurs || s.stops)
            tellHowFar(progress);
    }
    else if (s.runs)
    {
        navmesh::look(progress);
        if (s.isOurs)
            tellTheEnd(progress);
        else
            s.notice.clear();
        s.stops = s.isOurs = false;
        readLevels();
    }
    s.runs = runs;
}

SettingRow button(const char* name, const char* value)
{
    SettingRow row;
    row.name = name;
    row.group = "bots";
    row.value = value;
    row.kind = Kind::Button;
    row.when = modernmenu::Unsaid;
    return row;
}

} // namespace

bool isShown()
{
    look();
    return !state().levels.empty();
}

void add(std::vector<SettingRow>& rows)
{
    if (!isShown())
        return;
    const State& s = state();
    const char* const going = s.stops ? "wait" : s.runs ? "stop" : 0;
    rows.push_back(button(kAll, going ? going : "make"));
    SettingRow level;
    level.name = kLevel;
    level.group = "bots";
    level.value = s.levels[s.chosen].name;
    level.place = static_cast<int>(s.chosen);
    level.places = static_cast<int>(s.levels.size());
    level.when = modernmenu::Unsaid;
    rows.push_back(level);
    rows.push_back(button(kOne, going ? going : s.levels[s.chosen].hasMesh ? "again" : "make"));
}

bool step(const std::string& name, int direction)
{
    State& s = state();
    if (name == kLevel)
    {
        const int count = static_cast<int>(s.levels.size()), next = static_cast<int>(s.chosen) + (direction ? direction : 1);
        if (next >= 0 && next < count)
            s.chosen = next;
        else if (!direction)                // a click on the name itself goes round
            s.chosen = 0;
        return true;
    }
    if (name != kAll && name != kOne)
        return false;
    s.nextLook = 0;
    if (navmesh::isRunning())
    {
        navmesh::stop();
        s.runs = s.stops = true;
        return true;
    }
    std::string why;
    if (!navmesh::canStart(why))
        tell("navmesh.noServer", std::string(), 15000);
    else if (name == kOne && s.chosen >= s.levels.size())
        return true;
    else if (navmesh::start(name == kAll ? std::string("all") : s.levels[s.chosen].name, why))
    {
        s.runs = s.isOurs = true;
        s.stops = false;
        tell("navmesh.starting");
    }
    else
        tell("navmesh.nothing", std::string(), 15000);
    return true;
}

std::string notice(std::string& about)
{
    const State& s = state();
    const ULONGLONG now = GetTickCount64();
    if (now - s.shown > 2000 || (s.noticeUntil ? now > s.noticeUntil : !s.runs))
        return std::string();
    about = s.about;
    return s.notice;
}

} // namespace bots
} // namespace modern
} // namespace hfe
} // namespace dice

#endif
