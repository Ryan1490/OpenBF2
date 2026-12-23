// [CHOSEN, not recovered] See ShaderPreparation.h.
//
// At the menu, unless all of them were there before: the list, a few names in each frame that are looked for in the cache, then a batch
// of worker threads for those that are missing. Each frame puts what they finished into the cache. A level that begins to load goes before: the threads finish what
// they have begun and the rest is made when the player is at the menu again. BF2_SHADER_PREPARATION=0 leaves all of it to the levels, and so
// does a mod with GSShadersAtMenu 0 in its Settings/Usersettings.con, the one script of a mod that is read before the menu, or the console with
// openbf2.shaderCache.atMenu 0.
#ifdef BF2_IMAGE_RENDDX9
#include "../../../RendDX9Abi/ThunkAbi.h"
#include "../../../RendDX9Abi/HfeAbi.h"
#include "../../../RendDX9Abi/Frontier.h"
#include "../../../RendDX9Abi/PluginEntry.h"
#include "../../../RendDX9Abi/EngineFile.h"
#include "../../Core/IBase.h"
#include "../RendDX9Base.h"
#include "ShaderPreparation.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#if defined(BF2_GFX_DX11)
#include "../../Platform/Gfx11/Switch.h"
#endif

namespace dice {
namespace hfe {
namespace geom {
void meshShaderNames(std::vector<std::string>& names);              // StaticMeshTemplate.cpp
}
namespace dx9rend {

// EffectManager.cpp
std::string effectManagerCacheFolder();
bool        effectManagerAllCached();
void        effectManagerSetAllCached();
bool        effectManagerCached(const std::string& name);
bool        effectManagerStartPreparing(const std::vector<std::string>& names, unsigned int threads);
bool        effectManagerPrepared(const std::string& name);
bool        effectManagerPreparing();
bool        effectManagerKeepPrepared(const std::string& name);
void        effectManagerStopPreparing(bool wait);
std::string effectManagerPreparingReport();
void        effectManagerForgetCache(const std::string& folder);

namespace Ra {

extern void* g_effectManager;                                       // EffectManager.cpp
std::string shaderEffectName(const std::string& shader);            // RaShader.cpp

namespace {

typedef std::chrono::steady_clock Clock;

const unsigned int kFramesBefore = 120;         // the menu is up and answers before the list is made, which takes a moment
const double       kLook = 0.002, kKeep = 0.003;        // seconds of a frame for each of the two kinds of work

struct Work
{
    enum State { Idle, Listing, Looking, Running, Paused, Done, Failed };
    State                    state = Idle;
    std::string              folder;            // of the cache the list was made for; other settings have another
    std::vector<std::string> names, missing;
    std::size_t              looked = 0;        // of `names`
    std::size_t              made = 0;          // of `missing`
    unsigned int             frames = 0;
    unsigned int             failures = 0;
    bool                     asked = false;     // the player wants to see it: the state is told from the first frame on
    bool                     again = false;     // a match came between: "paused" until the threads run once more
    Clock::time_point        started;
};

Work g_work;
int  g_atMenu = -1;             // openbf2.shaderCache.atMenu; below 0: as the mod says
bool g_loading = false;
bool g_level = false;           // one is there, or loads. The singletons of a level cannot tell: they are there at the menu too
bool g_handing = false;         // the threads end what they had begun while the level loads its objects

bool wanted()
{
    static const bool on = []
    {
        const char* const v = std::getenv("BF2_SHADER_PREPARATION");
        return !v || v[0] != '0';
    }();
    return on;
}

unsigned int workers()
{
    // Half of the processor, at the lowest priority: the menu, the sound and a server beside the game go before.
    const unsigned int processors = std::thread::hardware_concurrency();
    const unsigned int most = sizeof(void*) < 8 ? 2u : 12u;
    return (std::min)((std::max)(processors / 2u, 1u), most);
}

void begin(Work::State state)
{
    const std::string folder = effectManagerCacheFolder();
    const bool asked = g_work.asked, again = g_work.again || state == Work::Paused;
    g_work = Work();
    g_work.state = state;
    g_work.folder = folder;
    g_work.asked = asked;
    g_work.again = again;
}

// Nothing is looked for again with these settings.
void rest(Work::State state)
{
    g_work.state = state;
    g_work.asked = g_work.again = false;
    g_work.frames = kFramesBefore + 1;
}

void beginUnlessThere()
{
    begin(Work::Listing);
    if (!effectManagerAllCached())
        return;
    ::renddx9abi::logf("ShaderPreparation: %s has had all of them since the shaders of the mod last changed", g_work.folder.c_str());
    rest(Work::Idle);
}

void list()
{
    std::vector<std::string> shaders;
    geom::meshShaderNames(shaders);
    g_work.names.clear();
    for (std::size_t i = 0; i < shaders.size(); ++i)
        g_work.names.push_back(shaderEffectName(shaders[i]));
    g_work.state = Work::Looking;
}

void look()
{
    const Clock::time_point start = Clock::now();
    while (g_work.looked < g_work.names.size() && std::chrono::duration<double>(Clock::now() - start).count() < kLook)
    {
        const std::string& name = g_work.names[g_work.looked++];
        if (!effectManagerCached(name))
            g_work.missing.push_back(name);
    }
    if (g_work.looked < g_work.names.size())
        return;
    if (g_work.missing.empty())
    {
        ::renddx9abi::logf("ShaderPreparation: all %u effects are in %s", static_cast<unsigned int>(g_work.names.size()), g_work.folder.c_str());
        effectManagerSetAllCached();
        return rest(g_work.asked ? Work::Done : Work::Idle);
    }
    g_work.started = Clock::now();
    const unsigned int threads = workers();
    if (effectManagerStartPreparing(g_work.missing, threads))
    {
        g_work.state = Work::Running;
        ::renddx9abi::logf("ShaderPreparation: %u of %u effects are not in %s, %u threads make them",
                           static_cast<unsigned int>(g_work.missing.size()), static_cast<unsigned int>(g_work.names.size()),
                           g_work.folder.c_str(), threads);
        return;
    }
    // A single one, or a process that compiles on one thread only: the level does it.
    ::renddx9abi::logf("ShaderPreparation: %u of %u effects are not in %s and are left to the level",
                       static_cast<unsigned int>(g_work.missing.size()), static_cast<unsigned int>(g_work.names.size()), g_work.folder.c_str());
    rest(g_work.asked && g_work.missing.size() > 1 ? Work::Failed : Work::Idle);
}

void keep()
{
    const Clock::time_point start = Clock::now();
    while (g_work.made < g_work.missing.size() && effectManagerPrepared(g_work.missing[g_work.made])
           && std::chrono::duration<double>(Clock::now() - start).count() < kKeep)
        if (!effectManagerKeepPrepared(g_work.missing[g_work.made++]))
            ++g_work.failures;                              // the level compiles it, with a message in its log
    if (g_work.made < g_work.missing.size())
    {
        // No thread is left, or none could start a compiler: what they have not made is a failure.
        if (effectManagerPreparing() || effectManagerPrepared(g_work.missing[g_work.made]))
            return;
        g_work.failures += static_cast<unsigned int>(g_work.missing.size() - g_work.made);
    }
    ::renddx9abi::logf("ShaderPreparation: %s; %u failed, %.1f s", effectManagerPreparingReport().c_str(), g_work.failures,
                       std::chrono::duration<double>(Clock::now() - g_work.started).count());
    effectManagerStopPreparing(true);
    if (g_work.failures * 2 > g_work.missing.size())
        return rest(Work::Failed);
    effectManagerSetAllCached();                            // the few that do not compile never will
    rest(Work::Done);
}

// What is finished is kept, what is not begun waits for the next time.
void pause()
{
    if (g_work.state != Work::Running && g_work.state != Work::Looking && g_work.state != Work::Listing)
        return;
    if (g_work.state == Work::Running)
    {
        effectManagerStopPreparing(false);
        for (; g_work.made < g_work.missing.size(); ++g_work.made)
            if (effectManagerPrepared(g_work.missing[g_work.made]))
                effectManagerKeepPrepared(g_work.missing[g_work.made]);
        effectManagerStopPreparing(true);
    }
    begin(Work::Paused);
}

} // namespace

void shaderPreparationFrame()
{
    Work& w = g_work;
    if (!wanted() || !g_effectManager)
        return;
    if (g_loading)
        return;
    // What the player has asked for is made all the same, and stays told.
    if (!shaderPreparationAtMenu() && !w.asked && w.state != Work::Done && w.state != Work::Failed)
    {
        pause();
        w.state = Work::Idle;
        w.frames = 0;
        return;
    }
    if (g_level)
        return pause();
    switch (w.state)
    {
    case Work::Idle:
        if (w.frames > kFramesBefore)
        {
            // Another quality of the textures, of the light or of the edges is another set of effects.
            if (++w.frames % 64 == 0 && effectManagerCacheFolder() != w.folder)
                beginUnlessThere();
            return;
        }
        if (++w.frames == kFramesBefore)
            beginUnlessThere();
        return;
    case Work::Paused:
        if (++w.frames > kFramesBefore)
            begin(Work::Listing);
        return;
    case Work::Listing:
        return list();
    case Work::Looking:
        return look();
    case Work::Running:
        return keep();
    case Work::Done:
    case Work::Failed:
        if (++w.frames % 64 == 0 && effectManagerCacheFolder() != w.folder)
            beginUnlessThere();
        return;
    }
}

// The compilation of one effect takes seconds: nothing waits for the threads before the level needs them.
void shaderPreparationLevel(bool loading)
{
    g_loading = loading;
    g_level = true;
    if (!loading)
        return shaderPreparationHandOver();
    g_handing = g_effectManager && g_work.state == Work::Running;
    if (g_handing)
        effectManagerStopPreparing(false);
}

void shaderPreparationLevelGone() { g_loading = g_level = false; }

void shaderPreparationHandOver()
{
    if (!g_handing)
        return;
    g_handing = false;
    pause();
}

void shaderPreparationEnd()
{
    if (g_effectManager && g_work.state == Work::Running)
        effectManagerStopPreparing(true);
    g_handing = false;
    g_work = Work();
}

void shaderPreparationRebuild()
{
    if (!g_effectManager || g_level)
        return;
    if (g_work.state == Work::Running)
        effectManagerStopPreparing(true);
    effectManagerForgetCache(effectManagerCacheFolder());
#if defined(BF2_GFX_DX11)
    bf2gfx11::forgetShaders();
#endif
    ::renddx9abi::logf("ShaderPreparation: the compiled shaders of this mod are made again");
    g_work.asked = true;
    begin(Work::Listing);
}

bool shaderPreparationAtMenu()
{
    if (g_atMenu < 0)
        g_atMenu = readBoolSetting("GSShadersAtMenu", true) ? 1 : 0;
    return g_atMenu != 0;
}

void shaderPreparationSetAtMenu(bool value) { g_atMenu = value; }

const char* shaderPreparationState()
{
    switch (g_work.state)
    {
    case Work::Listing:
    case Work::Looking: return g_work.asked ? "listing" : g_work.again ? "paused" : "idle";
    case Work::Running: return "running";
    case Work::Paused:  return "paused";
    case Work::Done:    return "done";
    case Work::Failed:  return "failed";
    default:            return "idle";
    }
}

int shaderPreparationDone()
{
    return g_work.state == Work::Running || g_work.state == Work::Done
        ? static_cast<int>(g_work.names.size() - g_work.missing.size() + g_work.made) : 0;
}

int shaderPreparationTotal()
{
    return g_work.state == Work::Running || g_work.state == Work::Done ? static_cast<int>(g_work.names.size()) : 0;
}

} // namespace Ra
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
