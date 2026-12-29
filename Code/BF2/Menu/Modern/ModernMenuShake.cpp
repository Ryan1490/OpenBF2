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
#include <cstring>
#include <functional>
#include <set>

namespace dice {
namespace hfe {
namespace modern {
namespace shaking {
namespace {

using modernmenu::Kind;
using modernmenu::SettingRow;

const char kWhat[] = "shaking.what", kFar[] = "shaking.distance", kTry[] = "shaking.try", kWrite[] = "shaking.write";

struct State
{
    std::string chosen;                     // keyOf one of feel::sources()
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

// The sign before a name in the lists of this file, by its kind.
const char kSigns[] = "!+*?~";
std::string keyOf(const feel::Shaken& one) { return kSigns[one.kind] + one.name; }
// The switch has the name of the component: one object can have several, and the list has it once for each.
const char* activeName(const feel::Shaken& one)
{
    static const char* const kNames[] = { "shaking.isBurst", "shaking.isPass", "shaking.isStun", "shaking.isHit", "shaking.isFright" };
    return kNames[one.kind];
}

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

// What the page has of one of them: its sliders, its switch, and the lines for the files of the mod.
struct Sheet
{
    std::vector<Rail> rails;
    bool*             active = 0;
    std::string       component, script;
};

template<class Values> Sheet sheetOf(Values* values, const char* component, std::vector<Rail> (*rails)(Values&))
{
    Sheet sheet;
    if (!values)
        return sheet;
    sheet.rails = rails(*values);
    sheet.active = &values->active;
    sheet.component = component;
    sheet.script = values->script();
    return sheet;
}

std::vector<Rail> railsOf(feel::Blow& a)
{
    return { { "shaking.power", 0, 300, 5, &a.power }, { "shaking.whole", 0, 100, 1, &a.whole }, { "shaking.gone", 5, 500, 5, &a.gone }, { "shaking.time", 0.05f, 1.5f, 0.05f, &a.time },
             { "shaking.roll", 0, 2, 0.1f, &a.axes[0] }, { "shaking.side", 0, 2, 0.1f, &a.axes[1] }, { "shaking.rise", 0, 2, 0.1f, &a.axes[2] },
             { "shaking.wreck", 0, 2, 0.05f, &a.wreck } };
}
std::vector<Rail> railsOf(feel::Rumble& a)
{
    return { { "shaking.power", 0, 100, 1, &a.power }, { "shaking.whole", 0, 100, 1, &a.whole }, { "shaking.gone", 5, 500, 5, &a.gone }, { "shaking.slow", 0, 100, 1, &a.slow },
             { "shaking.fast", 1, 300, 1, &a.fast }, { "shaking.frequency", 1, 30, 1, &a.frequency } };
}
std::vector<Rail> railsOf(feel::Stun& a)
{
    return { { "shaking.whole", 0, 100, 1, &a.whole }, { "shaking.gone", 1, 200, 1, &a.gone }, { "shaking.stun", 0, 8, 0.25f, &a.time }, { "shaking.trail", 0, 1.5f, 0.05f, &a.trail },
             { "shaking.blur", 0, 100, 5, &a.blur }, { "shaking.sway", 0, 8, 0.25f, &a.sway }, { "shaking.muffle", 0, 100, 5, &a.muffle }, { "shaking.speed", 20, 100, 5, &a.soundSpeed } };
}
std::vector<Rail> railsOf(feel::Flinch& a)
{
    return { { "shaking.view", 0, 15, 0.5f, &a.view }, { "shaking.weapon", 0, 30, 1, &a.weapon }, { "shaking.comes", 0.02f, 0.4f, 0.02f, &a.comes }, { "shaking.goes", 0.05f, 1.5f, 0.05f, &a.goes },
             { "shaking.damage", 1, 100, 1, &a.fullDamage } };
}
std::vector<Rail> railsOf(feel::Presses& a)
{
    return { { "shaking.miss", 0, 60, 0.5f, &a.nearMiss }, { "shaking.missRadius", 0.5f, 10, 0.5f, &a.nearMissRadius }, { "shaking.impact", 0, 60, 0.5f, &a.impact },
             { "shaking.burst", 0, 100, 5, &a.explosion }, { "shaking.hold", 0, 10, 0.5f, &a.explosionHold }, { "shaking.most", 5, 100, 5, &a.maxLevel } };
}

Sheet sheetOf(const feel::Shaken& one)
{
    switch (one.kind)
    {
    case feel::Passes: return sheetOf<feel::Rumble>(feel::rumbleNamed(one.name), "VehicleShakeComp", railsOf);
    case feel::Stuns: return sheetOf<feel::Stun>(feel::stunNamed(one.name), "ExplosionStunComp", railsOf);
    case feel::Hits: return sheetOf<feel::Flinch>(feel::flinchNamed(one.name), "HitReactionComp", railsOf);
    case feel::Frightens: return sheetOf<feel::Presses>(feel::pressesNamed(one.name), "ProjectileSuppressionComp", railsOf);
    default: return sheetOf<feel::Blow>(feel::blowNamed(one.name), "CameraShakeComp", railsOf);
    }
}

std::vector<Rail> rails(const feel::Shaken& one) { return sheetOf(one).rails; }
bool* activeOf(const feel::Shaken& one) { return sheetOf(one).active; }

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
    const std::vector<Rail> all = rails(one);
    const auto value = [&all](const char* name) -> float* {
        for (const Rail& rail : all)
            if (rail.name == name)
                return rail.value;
        return 0;
    };
    static const char* const kPairs[][2] = { { "shaking.whole", "shaking.gone" }, { "shaking.slow", "shaking.fast" } };
    for (const auto& pair : kPairs)
    {
        float* const first = value(pair[0]);
        float* const second = value(pair[1]);
        if (first && second && *first > *second)
            (moved == pair[1] ? *first : *second) = moved == pair[1] ? *second : *first;
    }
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
        const char* const sign = std::strchr(kSigns, key[0]);
        const feel::Shaken one = { key.substr(1), static_cast<feel::Kind>(sign - kSigns) };
        const Sheet        sheet = sheetOf(one);
        if (!sheet.script.empty())
            std::fprintf(file, "\nrem %s\nObjectTemplate.createComponent %s\n%s", one.name.c_str(), sheet.component.c_str(), sheet.script.c_str());
    }
    std::fclose(file);
    tell("shaking.written", std::to_string(s.changed.size()));
}

bool isShown() { return feel::workshop() && gameLogic && gameLogic->isServer(); }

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
        rows.push_back(row(activeName(*one), Kind::Switch, *active ? "1" : "0"));
    for (const Rail& rail : rails(*one))
        rows.push_back(rowOf(rail));
    if (one->kind == feel::Bursts || one->kind == feel::Passes || one->kind == feel::Stuns)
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
    if (name == activeName(*one))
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
