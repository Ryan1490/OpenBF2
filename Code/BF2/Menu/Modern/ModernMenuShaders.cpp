// [CHOSEN, not recovered] See ModernMenuShaders.h. The engine's side is openbf2.shaderCache.*; without it nothing is shown.

#include "../../Core/BuildConfig.h"
#if !DEDICATED && defined(_WIN32)

#include "ModernMenuShaders.h"

#include "../../Game/GraphicsSettingsEngine.h"

#include <windows.h>

#include <cstdlib>

namespace dice {
namespace hfe {
namespace modern {
namespace shaders {
namespace {

using modernmenu::SettingRow;
using modernmenu::ShaderWork;

const char* const kRebuild = "shaders.rebuild";
const ULONGLONG   kSureFor = 8000;          // milliseconds in which the second click counts

struct State
{
    ShaderWork  work;
    std::string engine;                     // openbf2.shaderCache.state, empty without it
    ULONGLONG   nextLook = 0, shown = 0;
    ULONGLONG   askedUntil = 0;
    std::string notice;
    ULONGLONG   noticeUntil = 0;
};

State& state()
{
    static State value;
    return value;
}

void tell(const char* what, ULONGLONG milliseconds)
{
    state().notice = what;
    state().noticeUntil = GetTickCount64() + milliseconds;
}

void look()
{
    State& s = state();
    const ULONGLONG now = GetTickCount64();
    if (now < s.nextLook)
        return;
    s.nextLook = now + 250;
    const std::string before = s.engine;
    s.engine = graphics::engineValue("openbf2.shaderCache.state");
    s.work = ShaderWork();
    s.work.stage = s.engine == "listing" ? ShaderWork::Listing : s.engine == "running" ? ShaderWork::Running
                 : s.engine == "paused" ? ShaderWork::Paused : ShaderWork::None;
    if (s.work.stage != ShaderWork::None)
    {
        s.work.done = std::atoi(graphics::engineValue("openbf2.shaderCache.done").c_str());
        s.work.total = std::atoi(graphics::engineValue("openbf2.shaderCache.total").c_str());
    }
    if (before.empty() || before == s.engine)
        return;
    if (s.engine == "failed")
        tell("shaders.failed", 30000);
    else if (s.engine == "done")
        tell("shaders.done", 15000);
}

} // namespace

ShaderWork work()
{
    look();
    return state().work;
}

void add(std::vector<SettingRow>& rows, bool inMatch)
{
    look();
    State& s = state();
    if (s.engine.empty())
        return;
    s.shown = GetTickCount64();
    SettingRow row;
    row.name = kRebuild;
    row.group = "renderer";
    row.kind = modernmenu::Kind::Button;
    row.when = modernmenu::Unsaid;
    row.value = s.work.stage != ShaderWork::None ? "busy" : s.shown < s.askedUntil ? "sure" : "make";
    row.off = inMatch;
    if (inMatch)
        row.why = "shaders.atMenu";
    rows.push_back(row);
}

bool step(const std::string& name, bool inMatch)
{
    if (name != kRebuild)
        return false;
    look();
    State& s = state();
    if (inMatch || s.work.stage != ShaderWork::None)
        return true;
    if (GetTickCount64() >= s.askedUntil)       // minutes of work are thrown away: the first click only asks
    {
        s.askedUntil = GetTickCount64() + kSureFor;
        tell("shaders.sure", kSureFor);
        return true;
    }
    s.askedUntil = s.nextLook = 0;
    if (graphics::engineRun("openbf2.shaderCache.rebuild"))
        tell("shaders.starting", 8000);
    return true;
}

std::string notice(std::string& about)
{
    const State& s = state();
    const ULONGLONG now = GetTickCount64();
    if (now - s.shown > 2000)
        return std::string();
    if (now < s.noticeUntil)
        return s.notice;
    if (s.work.stage == ShaderWork::None)
        return std::string();
    about = s.work.count();
    return s.work.stage == ShaderWork::Listing ? "shaders.listing" : s.work.stage == ShaderWork::Paused ? "shaders.paused" : "shaders.going";
}

} // namespace shaders
} // namespace modern
} // namespace hfe
} // namespace dice

#endif
