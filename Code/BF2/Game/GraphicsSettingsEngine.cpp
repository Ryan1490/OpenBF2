// [CHOSEN, not recovered] See GraphicsSettingsEngine.h and docs/graphics-settings.md.

#include "../Core/BuildConfig.h"
#if !DEDICATED

#include "GraphicsSettingsEngine.h"
#include "Cameras/CameraEngine.h"
#include "Vision/VisionEngine.h"

#include "../Core/ClassManager.h"
#include "../Core/ConsoleObject.h"
#include "../Core/ConsoleObjectMacro.h"
#include "../Core/ConsoleObjects.h"
#include "../Core/SettingsRepostitory.h"
#include "../IO/File/FileManager.h"
#include "../IO/Stream/IStream.h"
#include "../RendMisc/IRenderer.h"
#include "../Scene/Object/ObjectManager.h"
#include "Common/OpenBF2Channel.h"
#include "Functions/FunctionEngine.h"
#include "IGame.h"
#include "IGameLogic.h"
#include "LocalProfileManager.h"
#include "Main/BF2ClientSeams.h"
#include "Main/BF2Window.h"
#include "Main/Game.h"
#include "Main/IVideoOptions.h"
#include "Objects/IObject.h"
#include "VideoSettings.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#if defined(_WIN32)
#include <windows.h>
#include <dxgi1_4.h>
#endif

namespace dice {
namespace hfe {
extern ClassManager* classManager;

namespace graphics {

namespace {

const char  kFileName[] = "OpenBF2Graphics.txt";
const char  kDefaultProfile[] = "Default";
const float kConfirmSeconds = 15.0f;
const float kWriteDelay = 1.0f;             // so that a value stepped through is written once

struct State
{
    State() : active(false), inScripts(false), loading(false), unwritten(0.0f), refused(false), keepWindow(false), confirmLeft(0.0f) {}

    bool                     active;
    bool                     inScripts, loading;
    Choices                  choices;
    std::string              profile;       // directory below the profiles' folder
    std::vector<std::string> defaults;      // the engine's value of each console property
    std::vector<std::string> atStart;       // that, or what openbf2.con of the mod says
    std::vector<std::string> base;          // that, or what its scripts say when a level begins
    std::vector<bool>        fromMod;
    Conditions               conditions;
    Machine                  machine;
    RateKeeper               rate;
    float                    unwritten;     // seconds until the file is written, 0 when it is
    bool                     refused;       // the file on disk could not be read: keep it aside when writing
    std::string              confirmBack;   // the resolution to go back to
    std::string              confirmMode;   // and the screen mode, when it changed
    bool                     keepWindow;    // started with +fullscreen 0: the file's full screen waits until it is chosen again
    float                    confirmLeft;
    std::string              renderer;      // as chosen, empty: the first of the list. Of the machine, not of a profile
    std::string              rendererBefore;    // when the game was started
};

State& state()
{
    static State value;
    return value;
}

void log(const std::string& line)
{
    std::fprintf(stderr, "GraphicsSettings: %s\n", line.c_str());
    std::fflush(stderr);
}

// ---- console properties --------------------------------------------------------------------------------

ConsoleObject* property(const char* target)
{
    const char* const dot = std::strchr(target, '.');
    return dot && mainConsoleObjects
        ? mainConsoleObjects->getConsoleObject(std::string(target, dot), std::string(dot + 1)) : 0;
}

std::string readProperty(const char* target)
{
    ConsoleObject* const object = property(target);
    return object ? object->execute(0, 0) : std::string();
}

void writeProperty(const char* target, const std::string& value)
{
    ConsoleObject* const object = property(target);
    if (!object || sameValue(object->execute(0, 0), value))
        return;
    std::string argument = value;
    object->execute(&argument, 1);
}

// What the mod says of the picture itself. On a server that does not know of us the grass stands where everybody there sees it.
void tellRenderer()
{
    writeProperty("openbf2.renderer.sharpIcons", functions::on(functions::HudSharpIcons) ? "1" : "0");
    const bool guest = gameLogic && !gameLogic->isServer();
    writeProperty("undergrowth.scatter", functions::on(functions::ImageGrass) && (!guest || openbf2_channel::clientServerProtocolVersion()) ? "1" : "0");
}

// ---- the video record ----------------------------------------------------------------------------------

// The renderer's quality rows, in the order of VideoSettingsData.
const char* const kQualityNames[] =
{
    "terrain", "geometry", "lighting", "lights", "shadows", "effects", "textures", "filtering"
};

int qualityIndex(const char* target)
{
    for (int i = 0; i < 8; ++i)
        if (std::strcmp(target, kQualityNames[i]) == 0)
            return i;
    return -1;
}

IVideoOptions* videoOptions()
{
    dx9rend::IRenderer* const renderer = g_bf2Render ? g_bf2Render->getRenderer() : 0;
    return renderer ? renderer->getVideoOptions() : 0;
}

VideoSettings* videoSettings()
{
    return static_cast<VideoSettings*>(static_cast<IVideoSettings*>(g_videoSettings));
}

std::string plain(float value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%g", value);
    return text;
}

std::string readVideo(const char* target)
{
    IVideoOptions* const options = videoOptions();
    if (!options)
        return std::string();
    const int quality = qualityIndex(target);
    if (quality == 4)                           // 1 to 3 are the same to the renderer
        return options->getQuality(quality) > 0 ? "3" : "0";
    if (quality >= 0)
        return std::to_string(options->getQuality(quality));
    if (std::strcmp(target, "viewDistance") == 0)
        return plain(options->getViewDistanceScale());
    return options->getDynamicOption(std::strcmp(target, "resolution") == 0 ? 1 : 0);
}

void writeVideoRecord(IVideoSettings* video, const char* target, const std::string& value)
{
    const int number = std::atoi(value.c_str());
    switch (qualityIndex(target))
    {
    case 0: video->setTerrainQuality(number); return;
    case 1: video->setGeometryQuality(number); return;
    case 2: video->setLightingQuality(number); return;
    case 3: video->setDynamicLightingQuality(number); return;
    case 4: video->setDynamicShadowsQuality(number); return;
    case 5: video->setEffectsQuality(number); return;
    case 6: video->setTextureQuality(number); return;
    case 7: video->setTextureFilteringQuality(number); return;
    default: break;
    }
    if (std::strcmp(target, "viewDistance") == 0)
        video->setViewDistanceScale(static_cast<float>(std::atof(value.c_str())));
    else if (std::strcmp(target, "resolution") == 0)
        video->setResolution(value);
    else if (std::strcmp(target, "antialiasing") == 0)
        video->setAntialiasing(value);
}

// ---- files ---------------------------------------------------------------------------------------------

std::string profilesPath()
{
    return g_localProfileManager ? static_cast<ILocalProfileManager*>(g_localProfileManager)->getProfilesPath()
                                 : std::string();
}

// All through the game's own file manager: the profiles' folder is written "@HOME@/Profiles/".
bool readWhole(const std::string& path, std::string& text)
{
    text.clear();
    io::IStream* const file = io::fileManager->fileExists(path)
        ? io::fileManager->open(path, io::FILEMODE_READ, static_cast<io::FileAccess>(0), 0) : 0;
    if (!file)
        return false;
    char piece[4096];
    unsigned int got;
    while (text.size() < 1024 * 1024 && (got = file->read(piece, sizeof(piece))) > 0 && got <= sizeof(piece))
        text.append(piece, got);
    file->release();
    return true;
}

// A game that ends while it writes leaves the old file, or the new one under its first name.
bool readFile(const std::string& path, std::string& text)
{
    return readWhole(path, text) || readWhole(path + ".new", text);
}

bool putInPlace(const std::string& from, const std::string& to)
{
    if (io::fileManager->fileExists(to))
        io::fileManager->deleteFile(to);
    return io::fileManager->moveFile(from, to);
}

bool writeFile(const std::string& path, const std::string& text)
{
    return io::fileManager->writeFile(path + ".new", text.data(), static_cast<unsigned int>(text.size()), true)
        && putInPlace(path + ".new", path);
}

// The profile in use, and Default, whose settings the next start shows before anybody logs in: as Video.con is kept.
std::vector<std::string> directories()
{
    std::vector<std::string> result;
    if (!state().profile.empty() && state().profile != kDefaultProfile)
        result.push_back(state().profile);
    result.push_back(kDefaultProfile);
    return result;
}

void writeChoices()
{
    State& s = state();
    s.unwritten = 0.0f;
    const std::string root = profilesPath();
    if (root.empty())
        return;
    const std::string text = s.choices.write();
    const std::vector<std::string> places = directories();
    for (std::size_t i = 0; i < places.size(); ++i)
    {
        const std::string path = root + places[i] + "/" + kFileName;
        if (s.refused && i == 0 && io::fileManager->fileExists(path))
            putInPlace(path, path + ".old");
        if (!writeFile(path, text))
            log("cannot write " + places[i] + "/" + kFileName + "; the settings last until the game is closed");
    }
    s.refused = false;
}

void writeVideoFile()
{
    IVideoSettings* const video = videoSettings();
    const std::string root = profilesPath();
    if (!video || root.empty())
        return;
    const std::string script = video->getSettingsScript();
    const std::vector<std::string> places = directories();
    for (std::size_t i = 0; i < places.size(); ++i)
        io::fileManager->writeFile(root + places[i] + "/" + video->getFileName(), script.c_str(),
                                   static_cast<unsigned int>(script.size()), true);
}

void changed()
{
    state().unwritten = kWriteDelay;
}

// ---- values --------------------------------------------------------------------------------------------

std::string wantedValue(int index, const Conditions& conditions)
{
    const State& s = state();
    return resolved(setting(index), index, s.choices, s.base[index], s.fromMod[index], conditions);
}

void applyProperties()
{
    for (int i = 0; i < settingCount(); ++i)
        if (setting(i).place == ConsoleProperty && !state().base[i].empty())
            writeProperty(setting(i).target, wantedValue(i, state().conditions));
}

// The offered value for `value`: itself, or the heaviest one below it when the renderer does not list it.
std::string possible(int index, const std::string& value)
{
    if (*setting(index).values)
        return value;
    const std::vector<std::string> list = offered(index);
    std::string best;
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        if (sameValue(list[i], value))
            return list[i];
        if (std::atoi(list[i].c_str()) <= std::atoi(value.c_str()))
            best = list[i];
    }
    return best;
}

void chooseVideo(int index, const std::string& wanted)
{
    State& s = state();
    const std::string value = possible(index, wanted);
    if (value.empty())
        return;
    s.choices.arrived(index);
    if (sameValue(readVideo(setting(index).target), value))
        return;
    if (setting(index).when != AtOnce)
    {
        s.choices.wait(index, value);
        return;
    }
    videoOptions()->setViewDistanceScale(static_cast<float>(std::atof(value.c_str())));
    videoSettings()->adoptOptions();
    writeVideoFile();
}

// The values that waited: all of them in the main menu, where the display mode may change, or those a level
// needs before it loads.
void useWaiting(bool atMenu)
{
    State& s = state();
    IVideoOptions* const options = videoOptions();
    VideoSettings* const video = videoSettings();
    const std::map<int, std::string> waiting = s.choices.waiting();
    if (waiting.empty() || !options || !video)
        return;
    const std::string resolution = readVideo("resolution");
    bool used = false;
    for (std::map<int, std::string>::const_iterator it = waiting.begin(); it != waiting.end(); ++it)
    {
        const Setting& one = setting(it->first);
        if (!atMenu && one.when == AtMenu)
            continue;
        if (atMenu)
            writeVideoRecord(video, one.target, it->second);
        else if (qualityIndex(one.target) >= 0)
            options->setQuality(qualityIndex(one.target), std::atoi(it->second.c_str()));
        s.choices.arrived(it->first);
        used = true;
    }
    if (!used)
        return;
    if (atMenu)
        video->apply();
    else
        video->adoptOptions();                  // the renderer applies its rows itself when the level loads
    if (atMenu && !sameValue(readVideo("resolution"), resolution) && s.confirmLeft <= 0.0f)
    {
        s.confirmBack = resolution;             // the file is written when the player says it can be seen
        s.confirmMode.clear();
        s.confirmLeft = kConfirmSeconds;
    }
    else
        writeVideoFile();
    changed();
}

// ---- the screen ----------------------------------------------------------------------------------------

#if defined(_WIN32)
const char* const kScreenModes[] = { "window", "borderless", "fullscreen" };       // BF2Render::ScreenMode

std::string screenMode()
{
    return g_bf2Render && g_bf2Render->getWindow() ? kScreenModes[g_bf2Render->getScreenMode()] : "";
}

// A window as large as the screen has its title bar outside of it, and looks like none. It gets a smaller picture, and the one of before comes
// back with the other modes.
void sizeForMode(const std::string& wanted)
{
    IVideoOptions* const options = g_bf2Render && g_bf2Render->getRenderer() ? g_bf2Render->getRenderer()->getVideoOptions() : 0;
    static const int kBefore = settingNamed("screen.sizeBefore");
    if (!options || wanted == screenMode())
        return;
    const std::string now = options->getDynamicOption(1), before = state().choices.value(kBefore);
    if (wanted != "window")
    {
        if (screenMode() == "window" && !before.empty())
        {
            options->setDynamicOption(1, before);
            state().choices.forget(kBefore);
        }
        return;
    }
    int wide = 0, high = 0, roomWide = 0, roomHigh = 0;
    g_bf2Render->getWindow()->roomInWindow(roomWide, roomHigh);
    if (std::sscanf(now.c_str(), "%dx%d", &wide, &high) == 2 && wide <= roomWide && high <= roomHigh)
        return;
    const std::string fits = sizeForWindow(options->getDynamicOptionList(1), roomWide, roomHigh, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
    if (fits.empty())
        return;
    state().choices.setValue(kBefore, now);
    options->setDynamicOption(1, fits);
}

void setScreenMode(const std::string& wanted)
{
    sizeForMode(wanted);
    for (int i = 0; i < 3; ++i)
        if (wanted == kScreenModes[i])
            g_bf2Render->setScreenMode(static_cast<BF2Render::ScreenMode>(i));
    videoSettings()->adoptOptions();
}
#else
std::string screenMode() { return ""; }             // the native hosts keep the retail switch
void setScreenMode(const std::string&) {}
#endif

std::string wantedScreenMode()
{
    const State& s = state();
    const std::string chosen = s.choices.value(settingNamed("screen.mode"));
    return chosen.empty() || (s.keepWindow && chosen == "fullscreen") ? screenMode() : chosen;
}

void useScreenMode()
{
    State& s = state();
    const std::string before = screenMode(), wanted = wantedScreenMode();
    if (wanted == before)
        return;
    setScreenMode(wanted);
    if (screenMode() != before && s.confirmLeft <= 0.0f)
    {
        s.confirmMode = before;
        s.confirmBack.clear();
        s.confirmLeft = kConfirmSeconds;
    }
}

// The formats the page's list of resolutions is held to.
bool inFormat(const std::string& resolution)
{
    std::string wanted = value(settingNamed("screen.format"));
    unsigned int width = 0, height = 0, rate = 0;
    if (wanted == "all")
        return true;
    if (wanted == "native")
        wanted = g_bf2Render->getRenderer()->getDesktopMode(width, height, rate) ? screenFormat(width, height) : "";
    int w = 0, h = 0;
    return wanted.empty() || std::sscanf(resolution.c_str(), "%dx%d", &w, &h) != 2 || screenFormat(w, h) == wanted;
}

// ---- the machine ---------------------------------------------------------------------------------------

#if defined(_WIN32)
IDXGIAdapter1* graphicsCard()
{
    static IDXGIAdapter1* card = 0;
    static bool asked = false;
    if (asked)
        return card;
    asked = true;
    // Loaded by hand: the client imports nothing that Direct3D 9 does not need.
    typedef HRESULT (WINAPI *Create)(REFIID, void**);
    const HMODULE library = LoadLibraryA("dxgi.dll");
    const Create create = library ? reinterpret_cast<Create>(GetProcAddress(library, "CreateDXGIFactory1")) : 0;
    IDXGIFactory1* factory = 0;
    if (!create || FAILED(create(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory))))
        return 0;
    if (FAILED(factory->EnumAdapters1(0, &card)))   // the first screen's, which Direct3D 9 takes too
        card = 0;
    factory->Release();
    return card;
}
#endif

Machine askMachine()
{
    Machine machine;
#if defined(_WIN32)
    SYSTEM_INFO system;
    GetSystemInfo(&system);
    DWORD_PTR ours = 0, all = 0;                    // a game held to some of the threads has only those
    machine.threads = system.dwNumberOfProcessors;
    if (GetProcessAffinityMask(GetCurrentProcess(), &ours, &all) && ours)
    {
        machine.threads = 0;
        for (; ours; ours &= ours - 1)
            ++machine.threads;
    }
    DXGI_ADAPTER_DESC1 card;
    IDXGIAdapter1* const adapter = graphicsCard();
    if (adapter && SUCCEEDED(adapter->GetDesc1(&card)))
    {
        machine.videoMegabytes = static_cast<unsigned int>(card.DedicatedVideoMemory >> 20);
        for (const wchar_t* c = card.Description; *c; ++c)
            machine.card += *c < 128 ? static_cast<char>(*c) : '?';
        machine.sharedMemory = machine.videoMegabytes < 600 || machine.card.find("Radeon(TM) Graphics") != std::string::npos
                            || machine.card.find("Radeon(TM) Vega") != std::string::npos;
    }
#endif
    return machine;
}

unsigned int countTrees()
{
    // The level's own list of them, one line each; Geom/SunShadows.cpp reads the same file.
    const std::string path = settings->stringGet("GSLevelDirectory", "") + settings->stringGet("GSLoadLevel", "")
                           + "/Overgrowth/OvergrowthCollision.con";
    std::string text;
    if (!readWhole(path, text))
        return 0;
    unsigned int lines = 0;
    for (std::size_t at = 0; at < text.size(); ++at)
    {
        const std::size_t end = text.find('\n', at);
        const std::size_t bracket = text.find('[', at);
        if (bracket == std::string::npos)
            break;
        if (end == std::string::npos || bracket < end)
            ++lines;
        if (end == std::string::npos)
            break;
        at = end;
    }
    return lines;
}

unsigned int countObjects()
{
    unsigned int count = 0;
    const std::map<unsigned int, world::IObject*>& objects = world::objectManager->getAllRegisteredObjects();
    for (std::map<unsigned int, world::IObject*>::const_iterator it = objects.begin(); it != objects.end(); ++it)
        if (it->second && !it->second->getParent())
            ++count;
    return count;
}

} // anonymous namespace

// ---- what the engine reports ---------------------------------------------------------------------------

bool active()
{
    return state().active;
}

bool levelLoading()
{
    return state().loading;
}

bool ownsScreen() { return screenMode() == "fullscreen"; }

// What the last player left, before anybody logs in.
static bool readAtStart(Choices& choices)
{
    const char* const off = std::getenv("OPENBF2_GRAPHICS_SETTINGS");
    std::string text, complaint;
    return !(off && std::strcmp(off, "0") == 0) && readFile(profilesPath() + kDefaultProfile + "/" + kFileName, text)
        && choices.read(text, complaint);
}

static int rendererSetting()
{
    static const int index = settingNamed("screen.renderer");
    return index;
}

static std::string rendererWanted()
{
    const std::string& chosen = state().renderer;
    return chosen.empty() ? words(setting(rendererSetting()).values).front() : chosen;
}

std::string rendererAtStart()
{
    State& s = state();
    if (s.rendererBefore.empty())
    {
        Choices choices;
        if (readAtStart(choices))
            s.renderer = choices.value(rendererSetting());
        s.rendererBefore = rendererWanted();
    }
    return s.rendererBefore;
}

std::string rendererInUse() { return engineValue("openbf2.renderer.inUse"); }

bool& rendererByOptions()
{
    static bool s_by = false;
    return s_by;
}

RendererState rendererNow() { return rendererState(rendererWanted(), rendererAtStart(), rendererInUse()); }

std::string engineValue(const char* target) { return readProperty(target); }

bool engineRun(const char* target)
{
    ConsoleObject* const object = property(target);
    if (object)
        object->execute(0, 0);
    return object != 0;
}

std::string screenModeAtStart()
{
    Choices choices;
    if (!readAtStart(choices))
        return std::string();
    const std::string chosen = choices.value(settingNamed("screen.mode"));
    state().keepWindow = chosen == "fullscreen" && !settings->boolGet("GSFullScreen", false);
    return state().keepWindow ? std::string() : chosen;
}

void started()
{
    State& s = state();
    const char* const off = std::getenv("OPENBF2_GRAPHICS_SETTINGS");
    if (s.active || (off && std::strcmp(off, "0") == 0) || !videoOptions() || !videoSettings())
        return;
    for (int i = 0; i < settingCount(); ++i)
        s.defaults.push_back(setting(i).place == ConsoleProperty ? readProperty(setting(i).target) : std::string());
    s.base = s.atStart = s.defaults;
    s.fromMod.assign(s.defaults.size(), false);
    s.machine = askMachine();
    s.conditions.machine = machinePreset(s.machine);
    s.conditions.presets = functions::on(functions::ImagePresets);
    s.active = true;
    rendererAtStart();
    log("\"" + s.machine.card + "\", " + std::to_string(s.machine.videoMegabytes) + " MB, "
        + std::to_string(s.machine.threads) + " threads: Automatic stands for " + presetName(s.conditions.machine));
    profileLoaded(kDefaultProfile);
}

void profileLoaded(const std::string& directory)
{
    State& s = state();
    if (!s.active)
        return;
    if (s.unwritten > 0.0f)
        writeChoices();
    s.profile = directory;
    s.refused = false;
    s.choices = Choices();
    std::string text, complaint;
    if (readFile(profilesPath() + directory + "/" + kFileName, text))
    {
        s.refused = !s.choices.read(text, complaint);
        if (!complaint.empty())
            log(directory + "/" + kFileName + ": " + complaint + (s.refused ? "; the defaults are used" : ""));
    }
    if (s.renderer.empty())                     // a profile with an older choice does not bring it back
        s.choices.forget(rendererSetting());
    else
        s.choices.setValue(rendererSetting(), s.renderer);
    applyProperties();
}

bool profileText(const std::string& file, std::string& text)
{
    const std::string root = profilesPath();
    return !root.empty() && !state().profile.empty() && readFile(root + state().profile + "/" + file, text);
}

void keepProfileText(const std::string& file, const std::string& text)
{
    const std::string root = profilesPath();
    if (!root.empty() && !state().profile.empty() && !writeFile(root + state().profile + "/" + file, text))
        log("cannot write " + state().profile + "/" + file);
}

bool profileChosen()
{
    ILocalProfileManager* const profiles = static_cast<ILocalProfileManager*>(
        classManager->getSingleton(std::string("LocalProfileManager")));
    const LocalProfile* const profile = profiles ? profiles->getCurrentProfile() : 0;
    return profile && !sameValue(profile->name, kDefaultProfile);
}

void writeNow()
{
    if (state().active && state().unwritten > 0.0f)
        writeChoices();
}

void stopping()
{
    if (state().confirmLeft > 0.0f)
        confirm(false);                         // never seen: the next start has the old one
    writeNow();
    state().active = false;
}

// The renderer takes its levels of quality over at ECCore 2. Given to it any later, by the scripts which that event runs, they
// would change a level that is loaded already: its undergrowth would be built again, without the textures of its ground.
void levelBegins()
{
    if (state().active)
        useWaiting(false);
}

void modScriptsBegin()
{
    State& s = state();
    if (!s.active)
        return;
    s.inScripts = s.loading = true;
    for (int i = 0; i < settingCount(); ++i)
        if (setting(i).place == ConsoleProperty && !s.defaults[i].empty())
            writeProperty(setting(i).target, s.atStart[i]);
}

void modIsRead()
{
    State& s = state();
    for (int i = 0; s.active && i < settingCount(); ++i)
    {
        if (setting(i).place != ConsoleProperty || s.defaults[i].empty())
            continue;
        s.base[i] = s.atStart[i] = readProperty(setting(i).target);
        s.fromMod[i] = !sameValue(s.base[i], s.defaults[i]);
    }
    s.conditions.presets = functions::on(functions::ImagePresets);
    tellRenderer();
    if (s.active)
        applyProperties();
}

void modScriptsEnd()
{
    State& s = state();
    if (!s.active || !s.inScripts)
        return;
    s.inScripts = false;
    for (int i = 0; i < settingCount(); ++i)
    {
        if (setting(i).place != ConsoleProperty || s.defaults[i].empty())
            continue;
        s.base[i] = readProperty(setting(i).target);
        s.fromMod[i] = !sameValue(s.base[i], s.defaults[i]);
    }
    s.conditions.presets = functions::on(functions::ImagePresets);
    s.conditions.levelSteps = s.conditions.rateSteps = 0;
    s.rate.reset();
    applyProperties();
}

void levelLoaded()
{
    tellRenderer();
    State& s = state();
    if (!s.active)
        return;
    s.loading = false;
    Level level;
    level.objects = countObjects();
    level.trees = countTrees();
    level.viewDistance = static_cast<float>(settings->intGet("GSViewDistance", 500));
    s.conditions.levelSteps = levelSteps(level);
    log(std::to_string(level.objects) + " objects, " + std::to_string(level.trees) + " trees, seen up to "
        + plain(level.viewDistance) + " m: " + std::to_string(s.conditions.levelSteps) + " step(s) lighter, preset "
        + presetName(preset()));
    applyProperties();
}

void frame(float seconds, bool playing, bool atMenu)
{
    State& s = state();
    if (!s.active)
        return;
    if (atMenu)
    {
        useWaiting(true);
        useScreenMode();
    }
    if (s.confirmLeft > 0.0f && (s.confirmLeft -= seconds) <= 0.0f)
        confirm(false);
    const int wantedRate = std::atoi(value(settingNamed("screen.wantedRate")).c_str());
    if (playing && !s.loading && s.rate.frame(seconds, wantedRate))
    {
        s.conditions.rateSteps = s.rate.steps();
        applyProperties();
    }
    if (s.unwritten > 0.0f && (s.unwritten -= seconds) <= 0.0f)
        writeChoices();
}

// ---- what the page asks --------------------------------------------------------------------------------

std::string value(int index)
{
    if (index < 0)                              // settingNamed has not found it: a page or a mod may ask for one that there is not
        return std::string();
    const State& s = state();
    const Setting& one = setting(index);
    if (one.place == ConsoleProperty)
        return readProperty(one.target);
    if (one.place == VideoRecord)
    {
        const std::map<int, std::string>::const_iterator waiting = s.choices.waiting().find(index);
        return waiting != s.choices.waiting().end() ? waiting->second : readVideo(one.target);
    }
    if (std::strcmp(one.name, "screen.mode") == 0)
        return wantedScreenMode();
    if (index == rendererSetting())
        return rendererWanted();
    const std::string own = s.choices.value(index);
    return own.empty() ? startValue(index) : own;
}

bool waits(int index)
{
    if (std::strcmp(setting(index).name, "screen.mode") == 0)
        return wantedScreenMode() != screenMode();
    if (index == rendererSetting())
        return rendererNow() == RendererAtNextStart;
    return state().choices.waiting().count(index) != 0;
}

bool available(int index)
{
    const Setting& one = setting(index);
    if (std::strcmp(one.name, "screen.mode") == 0)
        return !screenMode().empty();
    if (index == rendererSetting())
        return !rendererInUse().empty();
    if (std::strcmp(one.name, "video.resolution") == 0 || std::strcmp(one.name, "screen.format") == 0)
        return wantedScreenMode() != "borderless";  // which has the size of the screen
    if (std::strncmp(one.name, "vision.key.", 11) == 0)          // docs/visions.md: only where the mod has any
        return one.name[11] == 'n' ? !vision::book().empty() || functions::has(functions::VisionBodies) : vision::book().has(one.name[11] - '0');
    if (std::strcmp(one.name, "hud.key.turn") == 0)
        return functions::has(functions::HudTurnToContact);
    if (std::strcmp(one.name, "view.shake") == 0)               // docs/camera-shake.md, docs/stun.md
        return functions::has(functions::FeelShake) || functions::has(functions::FeelStun) || functions::has(functions::FeelHits);
    if (std::strcmp(one.name, "view.blur") == 0 || std::strcmp(one.name, "view.ringing") == 0)
        return functions::has(functions::FeelStun) || functions::has(functions::FeelSuppression);
    if (std::strcmp(one.name, "view.death") == 0)               // docs/death-camera.md
        return functions::has(functions::FeelDeath);
    if (std::strcmp(one.name, "screens.live") == 0)             // docs/screens.md
        return cameras::any();
    if (one.place != ConsoleProperty)
        return true;
    if (state().defaults[index].empty())
        return false;
    // Without the engine's shaders the maps are not read and none of their settings does anything.
    return std::strncmp(one.name, "shadows.", 8) != 0 || readProperty("openbf2.sunShadows.supported") != "0";
}

bool lightenedNow(int index)
{
    if (!setting(index).grows)
        return false;
    Conditions alone = state().conditions;
    alone.levelSteps = alone.rateSteps = 0;
    return !sameValue(wantedValue(index, alone), wantedValue(index, state().conditions));
}

std::vector<std::string> offered(int index)
{
    const Setting& one = setting(index);
    if (*one.values)
        return words(one.values);
    IVideoOptions* const options = videoOptions();
    if (!options || one.place != VideoRecord)
        return std::vector<std::string>();
    const bool resolutions = std::strcmp(one.target, "resolution") == 0;
    const std::vector<std::string>& list = options->getDynamicOptionList(resolutions ? 1 : 0);
    std::vector<std::string> result;
    const std::string now = resolutions ? value(index) : std::string();
    for (std::size_t i = 0; i < list.size(); ++i)
        if (!resolutions || sameValue(list[i], now) || inFormat(list[i]))
            result.push_back(list[i]);
    return result;
}

void choose(int index, const std::string& wanted)
{
    State& s = state();
    const Setting& one = setting(index);
    if (!s.active || !validValue(one, wanted) || !available(index))
        return;
    if (!presetValue(one, High).empty() && s.choices.preset() != Custom)
    {
        // From here on the preset no longer speaks for the others: they keep what they show.
        Conditions conditions = s.conditions;
        conditions.rateSteps = 0;
        for (int i = 0; i < settingCount(); ++i)
            if (setting(i).place == ConsoleProperty && !presetValue(setting(i), High).empty() && !s.base[i].empty())
                s.choices.setValue(i, wantedValue(i, conditions));
        s.choices.setPreset(Custom);
    }
    if (std::strcmp(one.name, "screen.mode") == 0)
        s.keepWindow = false;
    if (index == rendererSetting())
        s.renderer = wanted;
    if (one.place == VideoRecord)
        chooseVideo(index, wanted);
    else
        s.choices.setValue(index, wanted);
    applyProperties();
    changed();
}

void choosePreset(Preset wanted)
{
    State& s = state();
    if (!s.active || wanted < Automatic || wanted > Ultra)
        return;
    s.choices.forgetPresetValues();
    s.choices.setPreset(wanted);
    const Preset column = wanted == Automatic ? s.conditions.machine : wanted;
    for (int i = 0; i < settingCount(); ++i)
        if (setting(i).place == VideoRecord && !presetValue(setting(i), column).empty())
            chooseVideo(i, presetValue(setting(i), column));
    applyProperties();
    changed();
}

void forgetAll()
{
    State& s = state();
    if (!s.active)
        return;
    const Choices before = s.choices;
    s.choices = Choices();
    for (int i = 0; i < settingCount(); ++i)
        if (!ofPicture(setting(i)) && !before.value(i).empty())
            s.choices.setValue(i, before.value(i));
    applyProperties();
    changed();
}

void forget(const std::vector<int>& which)
{
    State& s = state();
    if (!s.active)
        return;
    for (std::size_t i = 0; i < which.size(); ++i)
    {
        s.choices.forget(which[i]);
        if (which[i] == rendererSetting())
            s.renderer.clear();
    }
    applyProperties();
    changed();
}

Preset preset()
{
    const State& s = state();
    const Preset chosen = s.choices.preset();
    if (chosen == NoPreset)                     // nothing chosen: Video.con is as the player left it
        return s.conditions.presets ? Automatic : Origin;
    if (chosen == Custom)
        return Custom;
    const Preset column = chosen == Automatic ? s.conditions.machine : chosen;
    for (int i = 0; i < settingCount(); ++i)
    {
        const std::string expected = presetValue(setting(i), column);
        if (!expected.empty() && setting(i).place == VideoRecord && !sameValue(value(i), possible(i, expected)))
            return Custom;                      // changed on the game's own options page
    }
    return chosen;
}

Preset automaticPreset()
{
    return state().conditions.machine;
}

bool confirming(float& secondsLeft)
{
    secondsLeft = state().confirmLeft;
    return secondsLeft > 0.0f;
}

void confirm(bool keep)
{
    State& s = state();
    if (s.confirmLeft <= 0.0f)
        return;
    s.confirmLeft = 0.0f;
    if (!keep && videoSettings() && !game && !s.confirmMode.empty())
    {
        s.choices.setValue(settingNamed("screen.mode"), s.confirmMode);
        setScreenMode(s.confirmMode);
        changed();
    }
    else if (!keep && videoSettings() && !game)
    {
        videoSettings()->setResolution(s.confirmBack);
        videoSettings()->apply();
    }
    writeVideoFile();
}

std::string cardName() { return state().machine.card; }

Status status()
{
    Status result = { 0.0f, 0, 0 };
    if (g_bf2Render && g_bf2Render->getRenderer())
        result.framesPerSecond = static_cast<float>(g_bf2Render->getRenderer()->getFrameRate());
#if defined(_WIN32)
    static IDXGIAdapter3* card = 0;
    static bool asked = false;
    if (!asked && graphicsCard())
        graphicsCard()->QueryInterface(__uuidof(IDXGIAdapter3), reinterpret_cast<void**>(&card));   // Windows 10
    asked = true;
    DXGI_QUERY_VIDEO_MEMORY_INFO memory;
    if (card && SUCCEEDED(card->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &memory)))
        result.videoMegabytesUsed = static_cast<unsigned int>(memory.CurrentUsage >> 20);
#endif
    result.videoMegabytes = state().machine.videoMegabytes;
    return result;
}

// ---- console -------------------------------------------------------------------------------------------

namespace {

const char kConsoleTag[] = "openbf2.graphics.console";

std::string consolePreset()
{
    return active() ? presetName(preset()) : "None";
}

// For the player and for tests, never for a mod: what a level's scripts ask is not the player's choice.
void setConsolePreset(const std::string& name)
{
    if (!state().loading)
        choosePreset(presetNamed(name));
}

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// openbf2.graphics.preset Automatic|Origin|Low|Medium|High|Ultra: chooses a preset for this player, as the page does.
BF2_CONSOLE_PROPERTY_FN_NAMED("graphics.preset", std::string, active(), consolePreset(), setConsolePreset, kConsoleTag)

namespace {

// openbf2.options.start <option> <value>: what it is for a player who has not touched it.
// openbf2.options.presets <option> <Origin> <Low> <Medium> <High> <Ultra>: what the presets make of it in this mod; - alone: they leave it as it is.
// openbf2.graphics.choose <option> <value>: for tests, what the page does when the player chooses; never for a mod.
class OfMod : public ConsoleObjectBaseImpl
{
public:
    enum Kind { Start, Presets, Choose };

    explicit OfMod(Kind kind) : m_kind(kind)
    {
        const bool presets = kind == Presets;
        m_objectName = "openbf2";
        m_functionName = kind == Choose ? "graphics.choose" : presets ? "options.presets" : "options.start";
        m_access = 1;
        m_category = 0;
        m_type = 0;
        m_minNoArgs = 2;
        m_maxNoArgs = presets ? 6 : 2;
        m_returnType = "std::string";
        m_hasReturnValue = true;
        m_isDynamic = false;
        m_argCount = 0;
        for (int i = 0; i < 10; ++i)
        {
            m_args[i] = 0;
            m_argTypes[i] = "std::string";
            m_argNeedsConversion[i] = 0;
        }
    }
    bool isObjectActive() const override { return true; }
    void executeObjectMethod() override
    {
        std::vector<std::string> words;
        for (int i = 0; i < m_argCount && i < 6; ++i)
            words.push_back(*m_args[i]);
        m_told = words.size() < 2 ? std::string("an option and what it is to be are needed")
               : m_kind == Choose ? chosen(words[0], words[1])
               : !functions::readsMod() ? std::string("this is for openbf2.con of a mod")
               : m_kind == Presets ? presetsOfMod(words[0], std::vector<std::string>(words.begin() + 1, words.end())) : startOfMod(words[0], words[1]);
        if (!m_told.empty())
            functions::complain(m_functionName, m_told);
    }
    std::string getReturnValueAsString() const override { return m_told; }
    BF2_CC_COMMON_HOOKS

private:
    static std::string chosen(const std::string& name, const std::string& wanted)
    {
        const int index = settingNamed(name);
        if (index < 0 || !validValue(setting(index), wanted))
            return index < 0 ? "there is no option " + name : name + " cannot be " + wanted;
        if (state().loading)
            return "this is for the player, not for a map";
        choose(index, wanted);
        return std::string();
    }

    Kind        m_kind;
    std::string m_told;
};

} // anonymous namespace

ConsoleObjectList& consoleObjects()
{
    static OfMod s_start(OfMod::Start), s_presets(OfMod::Presets), s_choose(OfMod::Choose);
    static bool s_made = false;
    ConsoleObjectList& list = consoleBindingList(kConsoleTag);
    if (!s_made)
    {
        list.push_back(&s_start);
        list.push_back(&s_presets);
        list.push_back(&s_choose);
    }
    s_made = true;
    return list;
}

} // namespace graphics
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
