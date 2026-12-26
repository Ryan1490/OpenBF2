// [CHOSEN, not recovered] See ModernMenuShake.h.

#include "../../Core/BuildConfig.h"
#if !DEDICATED && defined(_WIN32)

#include "ModernMenuShake.h"

#include "../../Game/Feel/ShakeComponents.h"
#include "../../Game/Feel/ShakeEngine.h"
#include "../../Game/IGameLogic.h"

#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <set>

namespace dice {
namespace hfe {
namespace modern {
namespace shaking {
namespace {

using modernmenu::Kind;
using modernmenu::SettingRow;

const char kWhat[] = "shaking.what", kActive[] = "shaking.active", kFar[] = "shaking.distance", kTry[] = "shaking.try", kWrite[] = "shaking.write";

struct State
{
    std::string chosen;                     // a name out of feel::sources(), with "+" before one that goes by
    float       distance = 20.0f;
    std::set<std::string> changed;          // the names of those that were changed here
    std::string notice, about;
    ULONGLONG   until = 0;
} s;

struct Rail
{
    std::string name;
    float       least, most, step;
    float*      value;
};

std::string keyOf(const feel::Shaken& one) { return (one.passes ? "+" : "") + one.name; }

const feel::Shaken* chosen()
{
    const std::vector<feel::Shaken>& all = feel::sources();
    for (const feel::Shaken& one : all)
        if (keyOf(one) == s.chosen)
            return &one;
    if (all.empty())
        return 0;
    s.chosen = keyOf(all.back());
    return &all.back();
}

std::vector<Rail> rails(const feel::Shaken& one)
{
    std::vector<Rail> all;
    if (one.passes)
    {
        if (feel::Rumble* const rumble = feel::rumbleNamed(one.name))
            all = { { "shaking.power", 0, 100, 1, &rumble->power }, { "shaking.whole", 0, 100, 1, &rumble->whole }, { "shaking.gone", 5, 500, 5, &rumble->gone },
                    { "shaking.slow", 0, 100, 1, &rumble->slow }, { "shaking.fast", 1, 300, 1, &rumble->fast }, { "shaking.frequency", 1, 30, 1, &rumble->frequency } };
    }
    else if (feel::Blow* const blow = feel::blowNamed(one.name))
        all = { { "shaking.power", 0, 300, 5, &blow->power }, { "shaking.whole", 0, 100, 1, &blow->whole }, { "shaking.gone", 5, 500, 5, &blow->gone },
                { "shaking.time", 0.05f, 1.5f, 0.05f, &blow->time }, { "shaking.roll", 0, 2, 0.1f, &blow->axes[0] }, { "shaking.side", 0, 2, 0.1f, &blow->axes[1] },
                { "shaking.rise", 0, 2, 0.1f, &blow->axes[2] } };
    return all;
}

bool* activeOf(const feel::Shaken& one)
{
    if (one.passes)
    {
        feel::Rumble* const rumble = feel::rumbleNamed(one.name);
        return rumble ? &rumble->active : 0;
    }
    feel::Blow* const blow = feel::blowNamed(one.name);
    return blow ? &blow->active : 0;
}

SettingRow row(const std::string& name, Kind kind, const std::string& value)
{
    SettingRow one;
    one.name = name;
    one.group = "shaking";
    one.kind = kind;
    one.value = value;
    one.when = modernmenu::Unsaid;
    return one;
}

SettingRow rowOf(const Rail& rail)
{
    char text[24];
    std::snprintf(text, sizeof(text), rail.step < 1.0f ? "%.2f" : "%.0f", *rail.value);
    SettingRow one = row(rail.name, Kind::Slider, text);
    one.fraction = (std::min)(1.0f, (std::max)(0.0f, (*rail.value - rail.least) / (rail.most - rail.least)));
    return one;
}

void tell(const std::string& what, const std::string& about)
{
    s.notice = what;
    s.about = about;
    s.until = GetTickCount64() + 12000;
}

// The second radius and the second speed never fall below the first: it would be refused in a file.
void keepOrder(const feel::Shaken& one, const std::string& moved)
{
    const auto pair = [&moved](float& first, float& second, const char* second_) {
        if (first > second)
            (moved == second_ ? first : second) = moved == second_ ? second : first;
    };
    if (feel::Rumble* const rumble = one.passes ? feel::rumbleNamed(one.name) : 0)
    {
        pair(rumble->whole, rumble->gone, "shaking.gone");
        pair(rumble->slow, rumble->fast, "shaking.fast");
    }
    else if (feel::Blow* const blow = one.passes ? 0 : feel::blowNamed(one.name))
        pair(blow->whole, blow->gone, "shaking.gone");
}

Rail distanceRail() { return { kFar, 0, 200, 5, &s.distance }; }

void set(const feel::Shaken& one, const Rail& rail, float value)
{
    value = rail.least + std::floor((value - rail.least) / rail.step + 0.5f) * rail.step;
    value = (std::min)(rail.most, (std::max)(rail.least, value));
    if (std::fabs(value - *rail.value) < 0.0001f)
        return;
    *rail.value = value;
    if (rail.name == kFar)
        return;
    s.changed.insert(keyOf(one));
    keepOrder(one, rail.name);
}

// Documents\\Battlefield 2\\OpenBF2_shakes.con: what was changed here, as lines for the files of the mod. Nothing of the mod itself is written.
void write()
{
    wchar_t documents[MAX_PATH] = L"";
    if (s.changed.empty())
        return tell("shaking.nothing", std::string());
    std::FILE* const file = SUCCEEDED(SHGetFolderPathW(0, CSIDL_PERSONAL, 0, 0, documents)) ? _wfopen((std::wstring(documents) + L"\\Battlefield 2\\OpenBF2_shakes.con").c_str(), L"w") : 0;
    if (!file)
        return tell("shaking.failed", std::string());
    std::fputs("rem What was set in the options of OpenBF2. Take the lines into the files of the mod, each beside the others of its template.\n", file);
    for (const std::string& key : s.changed)
    {
        const bool        passes = key[0] == '+';
        const std::string name = passes ? key.substr(1) : key;
        const feel::Rumble* const rumble = passes ? feel::rumbleNamed(name) : 0;
        const feel::Blow* const   blow = passes ? 0 : feel::blowNamed(name);
        if (rumble || blow)
            std::fprintf(file, "\nrem %s\nObjectTemplate.createComponent %s\n%s", name.c_str(), passes ? "VehicleShakeComp" : "CameraShakeComp", (rumble ? rumble->script() : blow->script()).c_str());
    }
    std::fclose(file);
    tell("shaking.written", std::to_string(s.changed.size()));
}

bool isShown() { return feel::workshop() && feel::counts() && gameLogic && gameLogic->isServer(); }

} // namespace

void add(std::vector<SettingRow>& rows)
{
    if (!isShown())
        return;
    const std::vector<feel::Shaken>& all = feel::sources();
    const feel::Shaken* const        one = chosen();
    if (!one)
    {
        SettingRow none = row(kWhat, Kind::Choice, std::string());
        none.off = true;
        none.why = "shaking.none";
        rows.push_back(none);
        return;
    }
    SettingRow what = row(kWhat, Kind::Choice, one->name);
    what.place = static_cast<int>(one - all.data());
    what.places = static_cast<int>(all.size());
    rows.push_back(what);
    if (const bool* const active = activeOf(*one))
        rows.push_back(row(kActive, Kind::Switch, *active ? "1" : "0"));
    for (const Rail& rail : rails(*one))
        rows.push_back(rowOf(rail));
    rows.push_back(rowOf(distanceRail()));
    rows.push_back(row(kTry, Kind::Button, "play"));
    rows.push_back(row(kWrite, Kind::Button, "write"));
}

bool step(const std::string& name, int direction, bool& shows)
{
    shows = false;
    if (name.compare(0, 8, "shaking.") != 0)
        return false;
    const feel::Shaken* const one = isShown() ? chosen() : 0;
    if (!one)
        return true;
    if (name == kWhat)
    {
        const std::vector<feel::Shaken>& all = feel::sources();
        const int count = static_cast<int>(all.size()), next = static_cast<int>(one - all.data()) + (direction ? direction : 1);
        s.chosen = keyOf(all[next < 0 ? 0 : next < count ? next : direction ? count - 1 : 0]);
        return true;
    }
    if (name == kWrite)
        return write(), true;
    if (name == kActive)
    {
        if (bool* const active = activeOf(*one))
        {
            *active = direction ? direction > 0 : !*active;
            s.changed.insert(keyOf(*one));
        }
        return true;
    }
    if (name != kTry)
    {
        std::vector<Rail> all = rails(*one);
        all.push_back(distanceRail());
        for (const Rail& rail : all)
            if (rail.name == name)
                set(*one, rail, *rail.value + rail.step * (direction ? direction : 1));
    }
    feel::attempt(*one, s.distance);
    shows = true;
    return true;
}

bool slide(const std::string& name, float fraction, bool done, bool& shows)
{
    shows = false;
    if (name.compare(0, 8, "shaking.") != 0)
        return false;
    const feel::Shaken* const one = isShown() ? chosen() : 0;
    if (!one)
        return true;
    std::vector<Rail> all = rails(*one);
    all.push_back(distanceRail());
    for (const Rail& rail : all)
        if (rail.name == name)
            set(*one, rail, rail.least + fraction * (rail.most - rail.least));
    if (done)
        feel::attempt(*one, s.distance);
    shows = true;
    return true;
}

std::string notice(std::string& about)
{
    if (s.notice.empty() || GetTickCount64() > s.until)
        return std::string();
    about = s.about;
    return s.notice;
}

} // namespace shaking
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // !DEDICATED && _WIN32
