// [CHOSEN, not recovered] docs/weather.md
#include "WeatherEngine.h"

#include "../IGameLogic.h"
#include "../../Core/ClassManager.h"
#include "../../Core/Ids.h"
#include "../../IO/Console/Console.h"
#include "../../IO/File/FileManager.h"
#include "../../IO/Stream/IStream.h"
#include "../../Physics/Heightmap.h"
#include "../../Physics/HeightmapCluster.h"
#if !DEDICATED
#include "../../Scene/Object/WindManager.h"
#include "WeatherEffects.h"
#include "WeatherGround.h"
#include "WeatherSound.h"
#include "WeatherSplashes.h"
#include "WeatherTracks.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/PlayerManager.h"
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#else
#  include <climits>
#  include <unistd.h>
#endif

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace weather {

namespace {

const double kTellAgain = 10.0;         // seconds: for clocks that run apart

Weather  s_weather;
Land     s_land;
#if !DEDICATED
Splashes s_splashes;
#endif
Shared   s_shared = { &s_weather, 0.0f, 0.0f, { 1.0f, 1.0f, 1.0f, 0.0f }, 0, {}, { -1.0f, 0.0f, 0.0f }, false, &s_land, 0, 0 };
Settings s_settings;                    // in force
Settings s_own;                         // without what the scripts of a level said: that ends with the level
bool     s_server = false;              // this program decides
bool     s_demo = false;                // because it plays a demo that has not said a word about the weather
bool     s_loading = false;             // the scripts of a level run
bool     s_waits = false;               // a level has been loaded and has not begun yet
std::string s_level;                    // the name of its directory
Climate  s_climate;
struct { bool on = false; std::string kind; float seconds = 0.0f; } s_order;    // given while the level was loading

uint16_t s_told = 0;                    // State::orders of the last message
bool     s_toldOn = false;
double   s_sinceTold = 0.0, s_sinceLog = 0.0;

void say(const char* format, const std::string& what)
{
    std::fprintf(stderr, "Weather: ");
    std::fprintf(stderr, format, what.c_str());
    std::fprintf(stderr, "\n");
    std::fflush(stderr);
}

std::string besideTheProgram(const char* name)
{
#if defined(_WIN32)
    char file[MAX_PATH];
    const DWORD length = GetModuleFileNameA(0, file, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return name;
    std::string path(file, length);
#elif defined(__linux__)
    char file[PATH_MAX];
    const ssize_t length = readlink("/proc/self/exe", file, sizeof(file));
    if (length <= 0)
        return name;
    std::string path(file, static_cast<size_t>(length));
#else
    std::string path;
#endif
    const size_t slash = path.find_last_of("\\/");
    return (slash == std::string::npos ? std::string() : path.substr(0, slash + 1)) + name;
}

// --- what the files say ---

struct Files
{
    Kinds kinds;
    File  file;
};
bool  s_modIsThere = false;             // its archive is mounted
Files s_files;                          // with what the level says
bool  s_ofLevel = false;                // s_files is filled

bool textOf(const std::string& name, std::string& text)
{
    text.clear();
    if (!io::fileManager || !io::fileManager->fileExists(name))
        return false;
    io::IStream* const stream = io::fileManager->open(name, io::FILEMODE_READ, static_cast<io::FileAccess>(0), 0);
    if (!stream)
        return false;
    char bytes[4096];
    while (text.size() < 262144u)
    {
        const unsigned int read = stream->read(bytes, sizeof(bytes));
        if (!read || read > sizeof(bytes))
            break;
        text.append(bytes, read);
    }
    stream->release();
    return true;
}

void add(Files& files, const std::string& text, const std::string& name, const std::string& folder, const std::string& climate)
{
    std::vector<std::string> complaints;
    files.file.read(text, files.kinds, folder, &complaints, climate);
    const size_t most = 12;
    for (size_t i = 0; i < complaints.size() && i < most; ++i)
        say("%s", name + ", " + complaints[i]);
    if (complaints.size() > most)
        say("%s", name + ": " + std::to_string(complaints.size() - most) + " lines more like that");
}

// The engine's own and the mod's; a program has one mod as long as it runs.
const Files& ofTheMod()
{
    static Files files;
    static bool shipped = false, mod = false;
    if (!shipped)
    {
        shipped = true;
        const std::string path = besideTheProgram("openbf2_climates.txt");
        std::ifstream file(path.c_str(), std::ios::binary);
        std::stringstream text;
        text << file.rdbuf();
        if (!file || text.str().empty())
            say("%s is missing: without a climate the weather does not change by itself", path);
        add(files, text.str(), "openbf2_climates.txt", "", "");
    }
    if (!mod && s_modIsThere)
    {
        mod = true;
        std::string text;
        if (textOf("weather/weather.txt", text))
            add(files, text, "weather/weather.txt", "weather/", "");
    }
    return files;
}

const Files& files() { return s_ofLevel ? s_files : ofTheMod(); }

const char kLevelClimate[] = "level";

// The first lines of a level's file are its climate, without a name; openbf2_weather.txt beside its Init.con is nothing but that.
void readLevel(const std::string& path)
{
    s_files = ofTheMod();
    s_ofLevel = true;
    std::string text;
    if (textOf(path + "openbf2_weather.txt", text))
        add(s_files, text, "openbf2_weather.txt of the level", path, kLevelClimate);
    if (textOf(path + "weather/weather.txt", text))
        add(s_files, text, "weather/weather.txt of the level", path + "weather/", kLevelClimate);
    s_weather.setKinds(s_files.kinds);

    for (int i = 0; i < TextureCount; ++i)
    {
        const std::string* const name = s_files.file.texture(kTextures[i]);
        char (&to)[sizeof(s_shared.textures[0])] = s_shared.textures[i];
        to[0] = 0;
        if (name && name->size() < sizeof(to))
            std::memcpy(to, name->c_str(), name->size() + 1);
    }
    ++s_shared.level;
}

Climate climateHere()
{
    Climate climate;
    const File& file = files().file;
    if (!s_settings.climate.empty())
        file.climateNamed(s_settings.climate, climate);
    else if (!file.climateNamed(kLevelClimate, climate) || !climate.known())
    {
        climate = Climate();
        file.climateOf(s_level, climate);
    }
    return climate;
}

Mode modeHere()
{
    Mode mode = Original;
    modeOf(s_settings.mode, mode);
    return mode;
}

Kind kindHere()
{
    Kind kind = Clear;
    files().kinds.find(s_settings.kind, kind);
    return kind;
}

uint32_t seedHere()
{
    if (s_settings.seed)
        return static_cast<uint32_t>(s_settings.seed);
    const long long now = std::chrono::system_clock::now().time_since_epoch().count();
    return static_cast<uint32_t>(now / 10000) ^ static_cast<uint32_t>(now >> 40);
}

void begin(uint32_t seed)
{
    const Mode mode = modeHere();
    // The files are read only by those who want them.
    s_climate = mode == Dynamic ? climateHere() : Climate();
    s_weather.setChangeTime(s_settings.changeTime);
    s_weather.begin(mode, kindHere(), s_climate, seed);
    if (mode != Original)
    {
        const std::string climate = mode == Fixed ? "" : s_climate.known() ? ", climate " + s_climate.name
                                                       : ", no climate for this map: it keeps its own weather";
        say("%s", s_level + ": " + nameOf(mode) + ", " + kinds().nameOf(s_weather.state().kind) + climate + ", seed " + std::to_string(seed));
    }
}

#if !DEDICATED
// Who hosts a match with others plays in it too: what they type leaves the weather of a match that runs alone. Its rules, scripts, Python
// and remote administration run with full access and still set it, and so does a program that was started for tests.
bool typedAgainstOthers()
{
    return s_server && !s_demo && !s_loading && io::mainConsole && !(io::mainConsole->getAccess() & 2) && world::playerManager
           && world::playerManager->getNumberOfHumanPlayers() > 1 && !std::getenv("BF2_MENU_TESTS");
}
#endif

// Why the console may not: "" if it may.
std::string refusal()
{
#if !DEDICATED
    if (typedAgainstOthers())
        return "Other players are here: the weather of the match is set by its rules, a script or remote administration";
#endif
    if (s_server || !gameLogic || !gameLogic->isLevelLoaded() || gameLogic->isServer())
        return "";
    return "The weather is decided by the server";
}

// A script of a level that this program did not begin as a server: its lines are for the server, which runs them too.
bool notHere(std::string& answer)
{
    if (s_loading && !s_server)
    {
        answer.clear();
        return true;
    }
    answer = refusal();
    return !answer.empty();
}

template <class T, class U>
void keep(T Settings::* member, const U& value)
{
    s_settings.*member = value;
    if (!s_loading)
        s_own.*member = value;
}

void apply()
{
    if (!s_server || s_loading || s_waits)
        return;
    const Mode mode = modeHere();
    if (mode == Dynamic && !s_climate.known())
        s_climate = climateHere();
    s_weather.setChangeTime(s_settings.changeTime);
    s_weather.setClimate(s_climate);
    s_weather.setMode(mode, kindHere(), 0.0f);
}

void log(double seconds)
{
    if (s_settings.log <= 0.0f)
        return;
    s_sinceLog += seconds;
    if (s_sinceLog < s_settings.log)
        return;
    s_sinceLog = 0.0;
    const std::time_t now = std::time(0);
    char time[16] = "";
    std::strftime(time, sizeof(time), "%H:%M:%S", std::localtime(&now));
    char soldier[64] = "";
    if (s_shared.soldier[0] >= 0.0f)
        std::snprintf(soldier, sizeof(soldier), ", soldier %.3f %.3f %.2f", s_shared.soldier[0], s_shared.soldier[1], s_shared.soldier[2]);
    s_shared.soldier[0] = -1.0f;
    say("%s", std::string(time) + " " + (s_server ? "server " : "client ") + status() + soldier);
}

world::IHeightmapCluster* cluster()     // the ground; 0 as long as there is none
{
    IBase* const found = classManager ? classManager->getSingleton(std::string("HeightmapCluster")) : 0;
    return static_cast<world::IHeightmapCluster*>(static_cast<void*>(found));
}

float heightAt(void* from, float x, float z)
{
    return static_cast<float>(static_cast<world::IHeightmapCluster*>(from)->getHeightInWorldCoords(x, z));
}

#if !DEDICATED
// What drops hit: the ground or the water above it.
float openHeightAt(void* from, float x, float z)
{
    world::IHeightmapCluster* const ground = static_cast<world::IHeightmapCluster*>(from);
    return (std::max)(heightAt(from, x, z), ground->getWaterLevelInWorldCoords(x, z));
}
#endif

// The width of the map, then the hollows of its ground: for some seconds a third of a millisecond of each step.
void learnMap()
{
    world::IHeightmapCluster* const ground = s_land.ready() ? 0 : cluster();
    if (!ground)
        return;
    if (s_shared.half <= 0.0f)
        if (world::IHeightmap* const tile = ground->getHeightmapInSector(0, 0))
            s_shared.half = (std::max)(0.0f, 0.5f * static_cast<float>(tile->getHighBoundaryX() - tile->getLowBoundaryX()));
    if (s_shared.half <= 0.0f)
        return;
    if (!s_land.begun())
        s_land.begin(s_shared.half);
    const std::chrono::steady_clock::time_point until = std::chrono::steady_clock::now() + std::chrono::microseconds(330);
    do
        s_land.step(&heightAt, ground, 1);
    while (!s_land.ready() && std::chrono::steady_clock::now() < until);
}

#if !DEDICATED
// The wind that particles, leaves and grass share (windManager.*) is the map's own with ours on top of it, and the map's own again
// to the last bit when ours has died down. Nothing on a server reads it.
struct
{
    bool  ours = false;
    float speed = 0.0f;                 // of the map
    Vec3  direction = {};
} s_wind;

world::WindManager* windManager()
{
    IBase* const found = classManager ? classManager->getSingleton(std::string("WindManager")) : 0;
    return static_cast<world::WindManager*>(static_cast<void*>(found));
}

void blow()
{
    world::WindManager* const manager = windManager();
    if (!manager)
        return;
    float speed = 0.0f, from = 0.0f;
    if (s_weather.active())
        s_weather.windAt(s_weather.now(), speed, from);
    if (speed <= 0.0f)
    {
        if (s_wind.ours)
        {
            manager->setGlobalWindSpeed(s_wind.speed);
            manager->setGlobalWindDirection(s_wind.direction);
        }
        s_wind.ours = false;
        return;
    }
    if (!s_wind.ours)
    {
        s_wind.ours = true;
        s_wind.speed = manager->getGlobalWindSpeed();
        s_wind.direction = manager->getGlobalWindDirection();
    }
    const float angle = from * 3.14159265f / 180.0f;
    const Vec3 sum = { s_wind.direction.x * s_wind.speed - speed * std::sin(angle), s_wind.direction.y * s_wind.speed,
                       s_wind.direction.z * s_wind.speed - speed * std::cos(angle) };
    const float strength = std::sqrt(sum.x * sum.x + sum.y * sum.y + sum.z * sum.z);
    if (strength < 1.0e-3f)
        return;
    const Vec3 direction = { sum.x / strength, sum.y / strength, sum.z / strength };
    manager->setGlobalWindSpeed(strength);
    manager->setGlobalWindDirection(direction);
}

// The colour of its haze and its clouds: that of the weather that goes, then of the one that comes.
void tint()
{
    float* const to = s_shared.tint;
    to[3] = 0.0f;
    if (!s_weather.active())
        return;
    const State& state = s_weather.state();
    const Look* const looks[2] = { file().lookOf(kinds(), state.last), file().lookOf(kinds(), state.kind) };
    const float share = s_weather.changeAt(0.0f, 0.0f);
    const float weight[2] = { looks[0] && looks[0]->tinted ? 1.0f - share : 0.0f, looks[1] && looks[1]->tinted ? share : 0.0f };
    const float all = weight[0] + weight[1];
    if (!(all > 0.0f))
        return;
    for (int i = 0; i < 3; ++i)
        to[i] = ((looks[0] ? weight[0] * looks[0]->tint[i] : 0.0f) + (looks[1] ? weight[1] * looks[1]->tint[i] : 0.0f)) / all;
    to[3] = all;
}

void show(double seconds)
{
    if (s_weather.active())
        learnMap();
    s_shared.area = s_shared.half > 0.0f ? (std::min)(5000.0f, (std::max)(900.0f, 1.25f * s_shared.half)) : 0.0f;
    if (s_weather.active() && world::objectManager)
    {
        Mat4 camera = Mat4::getIdentity();
        world::objectManager->getCameraInfo(&camera, 0, 0);
        const Vec3 eye = { camera.m[12], camera.m[13], camera.m[14] };
        const float half = s_shared.half;
        const Levels here = half > 0.0f ? s_weather.levelsAt(eye.x / half, eye.z / half) : s_weather.levels();
        tracksStep(seconds, here.snow, eye);
        world::IHeightmapCluster* const ground = cluster();
        s_splashes.step(static_cast<float>(seconds), here.rain, eye, camera.m[8], camera.m[10], ground ? &openHeightAt : 0, ground);
    }
    tint();
    sounds::step(s_weather, s_shared.half, s_shared.area, static_cast<float>(seconds));
    effects::step(s_weather, s_shared.half, s_shared.area);
}

// Before the scripts of the next level set theirs.
void calm()
{
    if (world::WindManager* const manager = s_wind.ours ? windManager() : 0)
    {
        manager->setGlobalWindSpeed(s_wind.speed);
        manager->setGlobalWindDirection(s_wind.direction);
    }
    s_wind.ours = false;
}
#else
void blow() {}
void show(double)                       // nothing to look at, but bots that look through the mist and the clouds
{
    const Weather::Wall sand = s_weather.wall();
    if (s_weather.active() && (mistIn(s_weather.levels()).lost > 0.0f || sand.before > 0.0f || sand.after > 0.0f || s_weather.layerAt(0.0f, 0.0f).lost > 0.0f))
        learnMap();
}
void calm() {}
#endif

} // namespace

Settings::Settings() : mode("original"), kind("clear"), seed(0), changeTime(0.0f), light(LightForStrangers), restarts(false), log(0.0f)
{
}

const Weather& current() { return s_weather; }
const Kinds& kinds() { return files().kinds; }
const File& file() { return files().file; }
float halfOfMap() { return s_shared.half; }
const Land& land() { return s_land; }

Weather::Place placeOf(const Vec3& at)
{
    const float half = s_shared.half;
    const Weather::Place place = { half > 0.0f ? at.x / half : 0.0f, half > 0.0f ? at.z / half : 0.0f,
                                   s_land.ready() ? at.y - s_land.levelAt(at.x, at.z) : 1.7f, s_land.ready() ? at.y - s_land.highest() : 0.0f };
    return place;
}

namespace {

// Nobody finds a man where only the largest things still show: at three quarters of what one sees.
const float kFound = 0.75f;

} // namespace

float sightFrom(const Vec3& eye, float own)
{
    if (!s_weather.active())
        return own;
    const Weather::Place from = placeOf(eye);
    const float sight = kFound * sightAt(s_weather.levelsAt(from), from.up);
    return sight > 0.0f ? (std::min)(own, sight) : own;
}

bool sees(const Vec3& eye, const Vec3& place)
{
    if (!s_weather.active())
        return true;
    const Weather::Place from = placeOf(eye), to = placeOf(place);
    const float x = place.x - eye.x, y = place.y - eye.y, z = place.z - eye.z, metres = std::sqrt(x * x + y * y + z * z);
    const float sight = sightIn(s_weather.levelsAt(from));
    return (sight > 0.0f ? 3.0f * metres / sight : 0.0f) + s_weather.mistBetween(from, to, metres) < 3.0f * kFound;
}

void hide(bool on) { s_shared.hidden = on; }
const Settings& settings() { return s_settings; }

void levelBegins(const std::string& levelPath, const std::string& levelName, bool server, bool demo)
{
    calm();
    s_shared.area = s_shared.half = 0.0f;
    s_settings = s_own;                 // what the level before said has gone with it
    s_demo = demo && !server && !s_weather.active();
    s_server = server || s_demo;
    s_loading = true;
    s_waits = s_server;
    s_level = levelName;
    readLevel(levelPath);
    s_order.on = false;
    s_land.forget();
    // A client keeps what it has been told: the server may have spoken before the map did.
#if !DEDICATED
    sounds::levelBegins();
    groundBegins();
    tracksBegin();
    s_splashes.forget();
#endif
}

void levelEnds()
{
    calm();
#if !DEDICATED
    sounds::silence();
    effects::levelEnds();
#endif
}

void roundBegins()
{
    if (s_server && !s_waits && s_settings.restarts && s_weather.active())
        begin(s_weather.state().seed);
}

bool serverStep(double seconds, int strangers)
{
    if (!s_server)
        return false;
    s_loading = false;
    if (s_waits)
    {
        s_waits = false;
        begin(seedHere());
        if (s_order.on)
            call(s_order.kind, s_order.seconds);
        s_order.on = false;
    }
    s_weather.setLimited(s_weather.active() && (s_settings.light == LightAlways || (s_settings.light == LightForStrangers && strangers > 0)));
    s_weather.advance(seconds);
    blow();
    show(seconds);
    log(seconds);

    // Nothing at all while the map has its own weather, and once more when it has it again.
    const State& state = s_weather.state();
    if (!state.on && !s_toldOn)
        return false;
    s_sinceTold += seconds;
    return state.orders != s_told || state.on != s_toldOn || s_sinceTold >= kTellAgain;
}

std::vector<unsigned char> message(bool everybody)
{
    if (everybody)                      // one who has just come does not count: the others may still have an order to hear of
    {
        s_told = s_weather.state().orders;
        s_toldOn = s_weather.state().on;
        s_sinceTold = 0.0;
    }
    return pack(s_weather.state(), s_weather.kinds());
}

void clientStep(double seconds)
{
    if (s_demo)
        serverStep(seconds, 0);
    if (s_server)
        return;
    s_loading = false;
    s_weather.advance(seconds);
    blow();
    show(seconds);
    log(seconds);
}

void received(const unsigned char* data, unsigned int size)
{
    State state;
    if (s_server && !s_demo)
        return;
    if (!unpack(data, size, s_weather.kinds(), state))
    {
        static bool said = false;
        if (!said)
            say("the server's message is not understood%s", "");
        said = true;
        return;
    }
    if (s_demo)
    {
        s_demo = s_server = s_waits = false;
        s_weather.forget();
    }
    const bool changed = s_weather.state().orders != state.orders || s_weather.state().on != state.on;
    s_weather.follow(state);
    if (changed && s_settings.log > 0.0f)
        say("told by the server: %s", status());
}

void forget()
{
    calm();
    s_server = s_waits = s_demo = false;
    s_weather.forget();
#if !DEDICATED
    sounds::silence();
#endif
}

// --- the console ---

namespace {

std::string allKinds()
{
    std::string names;
    for (int i = 0; i < kinds().size(); ++i)
        names += std::string(" ") + kinds().nameOf(i);
    return names;
}

} // namespace

std::string setMode(const std::string& name)
{
    std::string answer;
    if (notHere(answer))
        return answer;
    Mode mode;
    if (!modeOf(name, mode))
        return "openbf2.weather.mode original, fixed or dynamic";
    keep(&Settings::mode, std::string(nameOf(mode)));
    apply();
    if (mode == Dynamic && s_server && !s_loading && !s_waits && !s_climate.known())
        return "No climate is known for " + s_level + ": it keeps its own weather. openbf2.weather.climate gives it one";
    return "";
}

std::string setKind(const std::string& name)
{
    std::string answer;
    if (notHere(answer))
        return answer;
    Kind kind;
    if (!kinds().find(name, kind))
        return "openbf2.weather.kind" + allKinds();
    keep(&Settings::kind, std::string(kinds().nameOf(kind)));
    if (modeHere() == Fixed)
        apply();
    return "";
}

std::string setClimate(const std::string& name)
{
    std::string answer;
    if (notHere(answer))
        return answer;
    const std::string wanted = name == "0" || name == "map" ? std::string() : name;
    Climate climate;
    if (!wanted.empty() && !file().climateNamed(wanted, climate))
        return "Neither openbf2_climates.txt nor weather/weather.txt has a climate " + wanted;
    keep(&Settings::climate, wanted);
    s_climate = Climate();
    if (modeHere() == Dynamic)
        apply();
    return "";
}

std::string setSeed(int seed)
{
    std::string answer;
    if (!notHere(answer))
        keep(&Settings::seed, seed);            // from the next map on
    return answer;
}

std::string setChangeTime(float seconds)
{
    std::string answer;
    if (notHere(answer))
        return answer;
    if (!(seconds >= 0.0f && seconds <= 3600.0f))
        return "openbf2.weather.changeTime 0 to 3600 seconds; 0: one to three minutes";
    keep(&Settings::changeTime, seconds);
    s_weather.setChangeTime(seconds);
    return "";
}

std::string setLight(int light)
{
    std::string answer;
    if (notHere(answer))
        return answer;
    if (light < LightNever || light > LightAlways)
        return "openbf2.weather.light 0 never, 1 while a client of the original game is here, 2 always";
    keep(&Settings::light, light);
    return "";
}

std::string setRestarts(bool restarts)
{
    std::string answer;
    if (!notHere(answer))
        keep(&Settings::restarts, restarts);
    return answer;
}

// Of this program alone, so a client may.
void setLog(float seconds)
{
    keep(&Settings::log, seconds >= 0.0f ? seconds : 0.0f);
    s_sinceLog = seconds;
}

std::string call(const std::string& name, float seconds)
{
    std::string answer;
    if (notHere(answer))
        return answer;
    Kind kind;
    if (!kinds().find(name, kind))
        return "openbf2.weather.call" + allKinds() + " [seconds]";
    if (s_loading || s_waits)
    {
        s_order.on = true;
        s_order.kind = name;
        s_order.seconds = seconds;
        return "";
    }
    if (!s_server)
        return "No match is running";
    s_weather.call(kind, seconds);
    say("%s", std::string(kinds().nameOf(kind)) + " was called, in " + std::to_string(s_weather.state().lasts / kTicksPerSecond) + " s");
    return "";
}

std::string stop(float seconds)
{
    std::string answer;
    if (notHere(answer))
        return answer;
    s_order.on = false;
    if (!s_server || s_loading || s_waits)
        return "";
    s_weather.release(seconds);
    say("%s", std::string("the order has ended: ") + nameOf(s_weather.mode()));
    return "";
}

std::string status()
{
    const State& state = s_weather.state();
    if (!state.on)
        return "off: the map's own weather";
    const Levels here = s_weather.levels();
    float speed = 0.0f, from = 0.0f;
    s_weather.windAt(s_weather.now(), speed, from);
    char text[320];
    std::snprintf(text, sizeof(text),
                  ", change %.0f%% t %.1f seed %u orders %u cloud %.3f rain %.3f snow %.3f storm %.3f wind %.2f from %.0f wet %.3f cover %.3f"
                  " fog %.3f sand %.3f sight %.0f%s",
                  100.0f * s_weather.change(), s_weather.now(), state.seed, state.orders, here.cloud, here.rain,
                  here.snow, here.storm, speed, from, s_weather.wet(), s_weather.cover(), here.fog, here.sand, sightAt(here, 1.7f),
                  state.limited ? " light" : "");
    std::string answer = kinds().nameOf(state.kind) + std::string(text);
    if (s_server)
    {
        answer += std::string(", mode ") + (s_weather.called() ? "called" : nameOf(s_weather.mode()));
        if (s_weather.untilNext() >= 0.0)
            answer += ", next in " + std::to_string(static_cast<int>(s_weather.untilNext())) + " s";
    }
    return answer;
}

bool decides() { return s_server && !s_loading && !s_waits; }
int ordered() { return s_weather.called() ? static_cast<int>(s_weather.state().kind) : -1; }

void modIsThere() { s_modIsThere = true; }

void registerHost()
{
#if !DEDICATED
    s_shared.tracks = &tracks();
    s_shared.splashes = &s_splashes;
#endif
    classManager->registerSimpleSingleton(std::string(kSingleton), &s_shared);
}

void unregisterHost() { classManager->unregisterSimpleSingleton(std::string(kSingleton)); }

} // namespace weather
} // namespace hfe
} // namespace dice
