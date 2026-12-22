// [CHOSEN, not recovered] docs/weather.md
#include "WeatherEngine.h"

#include "../IGameLogic.h"
#include "../../Core/ClassManager.h"
#include "../../Core/Ids.h"
#include "../../IO/File/FileManager.h"
#include "../../IO/Stream/IStream.h"
#if !DEDICATED
#include "../../Scene/Object/WindManager.h"
#include "WeatherSound.h"
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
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
Shared   s_shared = { &s_weather, 0.0f, { -1.0f, 0.0f, 0.0f }, false };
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

const Climates& shipped()
{
    static Climates climates;
    static bool read = false;
    if (!read)
    {
        read = true;
        const std::string path = besideTheProgram("openbf2_climates.txt");
        std::ifstream file(path.c_str(), std::ios::binary);
        std::stringstream text;
        text << file.rdbuf();
        if (!file || text.str().empty())
            say("%s is missing: without a climate the weather does not change by itself", path);
        std::vector<std::string> complaints;
        climates.read(text.str(), &complaints);
        for (const std::string& one : complaints)
            say("openbf2_climates.txt, %s", one);
    }
    return climates;
}

// openbf2_weather.txt of the level, in its archive or beside it: the lines of one climate, without a name.
bool climateOfLevel(const std::string& path, Climate& climate)
{
    const std::string name = path + "openbf2_weather.txt";
    if (!io::fileManager || !io::fileManager->fileExists(name))
        return false;
    io::IStream* const stream = io::fileManager->open(name, io::FILEMODE_READ, static_cast<io::FileAccess>(0), 0);
    if (!stream)
        return false;
    std::string text = "climate level\n";
    char bytes[1024];
    while (text.size() < 65536u)
    {
        const unsigned int read = stream->read(bytes, sizeof(bytes));
        if (!read || read > sizeof(bytes))
            break;
        text.append(bytes, read);
    }
    stream->release();
    Climates climates;
    std::vector<std::string> complaints;
    climates.read(text, &complaints);
    for (const std::string& one : complaints)
        say("openbf2_weather.txt of the level, %s", one);
    return climates.named("level", climate);
}

std::string s_levelPath;

Climate climateHere()
{
    Climate climate;
    if (!s_settings.climate.empty())
        shipped().named(s_settings.climate, climate);
    else if (!climateOfLevel(s_levelPath, climate))
        shipped().of(s_level, climate);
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
    kindOf(s_settings.kind, kind);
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
        say("%s", s_level + ": " + nameOf(mode) + ", " + nameOf(s_weather.state().kind) + climate + ", seed " + std::to_string(seed));
    }
}

// Why the console may not: "" if it may.
std::string refusal()
{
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

void sound()
{
    if (s_shared.area <= 0.0f && s_weather.active())
        s_shared.area = areaOfLevel();
    thunder::step(s_weather, s_shared.area);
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
void sound() {}
void calm() {}
#endif

} // namespace

Settings::Settings() : mode("original"), kind("clear"), seed(0), changeTime(0.0f), light(LightForStrangers), restarts(false), log(0.0f)
{
}

const Weather& current() { return s_weather; }
void hide(bool on) { s_shared.hidden = on; }
const Settings& settings() { return s_settings; }

void levelBegins(const std::string& levelPath, const std::string& levelName, bool server, bool demo)
{
    calm();
    s_shared.area = 0.0f;
#if !DEDICATED
    thunder::levelBegins();
#endif
    s_settings = s_own;                 // what the level before said has gone with it
    s_demo = demo && !server && !s_weather.active();
    s_server = server || s_demo;
    s_loading = true;
    s_waits = s_server;
    s_level = levelName;
    s_levelPath = levelPath;
    s_order.on = false;
    // A client keeps what it has been told: the server may have spoken before the map did.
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
    sound();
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
    return pack(s_weather.state());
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
    sound();
    log(seconds);
}

void received(const unsigned char* data, unsigned int size)
{
    State state;
    if (s_server && !s_demo)
        return;
    if (!unpack(data, size, state))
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
}

// --- the console ---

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
    if (!kindOf(name, kind))
    {
        answer = "openbf2.weather.kind";
        for (int i = 0; i < KindCount; ++i)
            answer += std::string(" ") + nameOf(static_cast<Kind>(i));
        return answer;
    }
    keep(&Settings::kind, std::string(nameOf(kind)));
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
    if (!wanted.empty() && !shipped().named(wanted, climate))
        return "openbf2_climates.txt has no climate " + wanted;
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
    if (!kindOf(name, kind))
    {
        answer = "openbf2.weather.call";
        for (int i = 0; i < KindCount; ++i)
            answer += std::string(" ") + nameOf(static_cast<Kind>(i));
        return answer + " [seconds]";
    }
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
    say("%s", std::string(nameOf(kind)) + " was called, in " + std::to_string(s_weather.state().lasts / kTicksPerSecond) + " s");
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
                  "%s, change %.0f%% t %.1f seed %u orders %u cloud %.3f rain %.3f snow %.3f storm %.3f wind %.2f from %.0f wet %.3f cover %.3f%s",
                  nameOf(state.kind), 100.0f * s_weather.change(), s_weather.now(), state.seed, state.orders, here.cloud, here.rain,
                  here.snow, here.storm, speed, from, s_weather.wet(), s_weather.cover(), state.limited ? " light" : "");
    std::string answer = text;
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

void registerHost()
{
    classManager->registerSimpleSingleton(std::string(kSingleton), &s_shared);
}

void unregisterHost() { classManager->unregisterSimpleSingleton(std::string(kSingleton)); }

} // namespace weather
} // namespace hfe
} // namespace dice
