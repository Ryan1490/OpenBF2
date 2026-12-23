// [CHOSEN, not recovered] docs/weather.md
#include "WeatherEngine.h"

#include "../IGameLogic.h"
#include "../ModInfo.h"
#include "../../Core/ClassManager.h"
#include "../../Core/Ids.h"
#include "../../Core/SettingsRepostitory.h"
#include "../../IO/Console/Console.h"
#include "../../IO/File/FileManager.h"
#include "../../IO/Stream/IStream.h"
#include "../../Physics/Heightmap.h"
#include "../../Physics/HeightmapCluster.h"
#include "WeatherGround.h"
#if !DEDICATED
#include "../../Scene/Object/WindManager.h"
#include "WeatherEffects.h"
#include "WeatherSound.h"
#include "WeatherSplashes.h"
#include "WeatherTracks.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../Objects/IPlayer.h"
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
Shared   s_shared = { &s_weather, 0.0f, 0.0f, 0, {}, 0.0f, 1.0f, { -1.0f, 0.0f, 0.0f }, {}, false, &s_land, 0, 0 };
Settings s_settings;                    // in force
Settings s_own;                         // without what the scripts of a level said: that ends with the level
bool     s_server = false;              // this program decides
bool     s_demo = false;                // because it plays a demo that has not said a word about the weather
bool     s_loading = false;             // the scripts of a level run
bool     s_ofMap = false;               // and they are the map's own, not the rules of the match
bool     s_ruled = false;               // these have chosen the weather
bool     s_alone = false;               // the editor: nobody plays
bool     s_waits = false;               // a level has been loaded and has not begun yet
std::string s_level;                    // the name of its directory
std::string s_path;                     // the way to it from that of the mod, with a slash at the end
bool s_night = false;                   // it is a night map: these have shaders of their own, which know of no weather (docs/engine-shaders.md)
Climate  s_climate;
struct { bool on = false, ends = false; std::string kind; float seconds = 0.0f; } s_order;     // by a script or a file while it was read
std::chrono::steady_clock::time_point s_heardAt;        // the last message of the server
bool     s_wentOn = true;               // a step has been made since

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

const char kMapFile[] = "openbf2_weather.con";      // what a map sets itself: commands, as one types them
const char kModFile[] = "weather/weather.txt";

struct Files
{
    Kinds kinds;
    File  file;
};
bool  s_modIsThere = false;             // its archive is mounted
Files s_files;                          // with what the level says
bool  s_ofLevel = false;                // s_files is filled
Kinds s_shipped;                        // those of s_files, before anybody has changed one
struct Change { std::string part, kind, value; };
std::vector<Change> s_everywhere;       // made while there was no level: on all of them
std::string* s_heard = 0;               // who runs a file wants to know what is wrong with its line

struct Open                             // a file that somebody may have open beside the game
{
    std::string text;
    bool fresh = false;

    bool changed(const std::string& name);              // once, as soon as it has been the same twice since
};
Open   s_openMap, s_openMod;            // in the folders of the level and of the mod
double s_sinceOpen = 0.0;

// None of these files comes near to it. What is longer counts up to there, in whole lines, and one is told.
const size_t kMostText = 262144;
void shorten(std::string& text, const std::string& name)
{
    if (text.size() <= kMostText)
        return;
    text.erase(text.find_last_of('\n', kMostText) + 1);
    say("%s is too long: only its first 256 KB count", name);
}

bool textOf(const std::string& name, std::string& text)
{
    text.clear();
    if (!io::fileManager || !io::fileManager->fileExists(name))
        return false;
    io::IStream* const stream = io::fileManager->open(name, io::FILEMODE_READ, static_cast<io::FileAccess>(0), 0);
    if (!stream)
        return false;
    char bytes[4096];
    while (text.size() <= kMostText)
    {
        const unsigned int read = stream->read(bytes, sizeof(bytes));
        if (!read || read > sizeof(bytes))
            break;
        text.append(bytes, read);
    }
    stream->release();
    return true;
}

void add(Files& files, std::string text, const std::string& name, const std::string& folder, const std::string& climate)
{
    shorten(text, name);
    std::vector<std::string> complaints;
    files.file.read(text, files.kinds, folder, &complaints, climate);
    const size_t most = 12;
    for (size_t i = 0; i < complaints.size() && i < most; ++i)
        say("%s", name + ", " + complaints[i]);
    if (complaints.size() > most)
        say("%s", name + ": " + std::to_string(complaints.size() - most) + " lines more like that");
}

// The engine's own and the mod's; a program has one mod as long as it runs.
struct { Files files; bool shipped = false, mod = false; } s_ofMod;
const Files& ofTheMod()
{
    Files& files = s_ofMod.files;
    if (!s_ofMod.shipped)
    {
        s_ofMod.shipped = true;
        const std::string path = besideTheProgram("openbf2_climates.txt");
        std::ifstream file(path.c_str(), std::ios::binary);
        std::stringstream text;
        text << file.rdbuf();
        if (!file || text.str().empty())
            say("%s is missing: without a climate the weather does not change by itself", path);
        add(files, text.str(), "openbf2_climates.txt", "", "");
    }
    if (!s_ofMod.mod && s_modIsThere)
    {
        s_ofMod.mod = true;
        std::string text;
        if (textOf(kModFile, text))
            add(files, text, kModFile, "weather/", "");
    }
    return files;
}

const Files& files() { return s_ofLevel ? s_files : ofTheMod(); }

const char kLevelClimate[] = "level";

std::string allKinds()
{
    std::string names;
    for (int i = 0; i < files().kinds.size(); ++i)
        names += std::string(" ") + files().kinds.nameOf(i);
    return names;
}

// A part of one kind of s_files, or of all of them. False: `trouble` says why not.
bool change(const Change& what, std::string& trouble)
{
    Kinds& all = s_files.kinds;
    Kind first = 0, last = all.size() - 1;
    if (lower(what.kind) != "all")
    {
        if (!all.find(what.kind, first))
        {
            trouble = "there is no weather '" + what.kind + "'; all, or one of" + allKinds();
            return false;
        }
        last = first;
    }
    for (Kind i = first; i <= last; ++i)
    {
        Levels levels = all.levelsOf(i);
        Kind kind = i;
        std::vector<std::string> parts(1, what.part);
        const bool back = lower(what.value) == "default";
        if (back && lower(what.part) == "color")
            parts = { "hazeColor", "cloudColor", "sandColor" };
        for (const std::string& part : parts)
            if (!setPart(levels, part, back ? partOf(s_shipped.levelsOf(i), part) : what.value, trouble))
                return false;
        all.set(all.nameOf(i), levels, kind);
    }
    return true;
}

// The first lines of a level's file are its climate, without a name.
void readLevel()
{
    s_files = ofTheMod();
    s_ofLevel = true;
    std::string text;
    if (textOf(s_path + "weather/weather.txt", text))
        add(s_files, text, "weather/weather.txt of the level", s_path + "weather/", kLevelClimate);
    s_shipped = s_files.kinds;
    for (const Change& one : s_everywhere)
        change(one, text);
    s_weather.setKinds(s_files.kinds);

    for (int i = 0; i < TextureCount; ++i)
    {
        const Picture* const given = s_files.file.texture(kTextures[i]);
        char (&to)[sizeof(s_shared.textures[0])] = s_shared.textures[i];
        to[0] = 0;
        if (given && given->file.size() < sizeof(to))
            std::memcpy(to, given->file.c_str(), given->file.size() + 1);
    }
    const Picture* const snow = s_files.file.texture(kTextures[SnowTexture]);
    s_shared.snowMetres = snow ? snow->metres : 0.0f;
    s_shared.snowStrength = snow ? snow->strength : 1.0f;
    ++s_shared.level;
}

// What a weather that changes goes by. One that stays has the wind of it, where the map itself says something about that.
Climate climateHere(Mode mode)
{
    Climate climate, own;
    const Climate unsaid;
    const File& file = files().file;
    const bool said = file.climateNamed(kLevelClimate, own);
    if (mode == Dynamic)
    {
        if (!s_settings.climate.empty())
            file.climateNamed(s_settings.climate, climate);
        else if (said && own.known())
            climate = own;
        else
            file.climateOf(s_level, climate);
        if (said && (own.holdLow != unsaid.holdLow || own.holdHigh != unsaid.holdHigh))
        {
            climate.holdLow = own.holdLow;
            climate.holdHigh = own.holdHigh;
        }
    }
    if (said && own.wind != unsaid.wind)
        climate.wind = own.wind;
    if (said && own.from >= 0.0f)
        climate.from = own.from;
    if (s_settings.from >= 0.0f)
        climate.from = s_settings.from;
    return climate;
}

Mode modeHere()
{
    Mode mode = Original;
    if (!s_night)
        modeOf(s_settings.mode, mode);
    return mode;
}
const char kNight[] = "a night map keeps its own weather";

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
    // No more than the command takes: whoever has seen a weather can have it again by its number, which the log and "status" tell.
    const long long now = std::chrono::system_clock::now().time_since_epoch().count();
    return std::max(1u, (static_cast<uint32_t>(now / 10000) ^ static_cast<uint32_t>(now >> 40)) & 0x7FFFFFFFu);
}

void begin(uint32_t seed)
{
    const Mode mode = modeHere();
    s_climate = climateHere(mode);
    s_weather.setKinds(kinds());
    s_weather.setChangeTime(s_settings.changeTime);
    s_weather.begin(mode, kindHere(), s_climate, seed);
    if (mode != Original)
    {
        const std::string climate = mode == Fixed ? "" : s_climate.known() ? ", climate " + s_climate.name
                                                       : ", no climate for this map: it keeps its own weather";
        say("%s", s_level + ": " + nameOf(mode) + ", " + kinds().nameOf(s_weather.state().kind) + climate + ", seed " + std::to_string(seed));
    }
    else if (s_night && s_settings.mode != Settings().mode)
        say("%s", s_level + ": " + kNight);
}

#if !DEDICATED
// Who hosts a match with others plays in it too: what they type leaves the weather of a match that runs alone. Its rules, scripts, Python
// and remote administration run with full access and still set it, and so does a program that was started for tests.
bool playsWithOthers()
{
    return s_server && !s_demo && world::playerManager && world::playerManager->getNumberOfHumanPlayers() > 1 && !std::getenv("BF2_MENU_TESTS");
}
bool typedAgainstOthers() { return playsWithOthers() && !s_loading && io::mainConsole && !(io::mainConsole->getAccess() & 2); }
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

// A script of a level that this program did not begin as a server: its lines are for the server, which runs them too. And one of a map that
// nobody asks.
bool notHere(std::string& answer)
{
    if (s_loading && (!s_server || (s_ofMap && !s_settings.maps)))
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
    s_ruled = s_ruled || (s_loading && !s_ofMap);
}

void apply()
{
    if (!s_server || s_loading || s_waits)
        return;
    const Mode mode = modeHere();
    s_climate = climateHere(mode);
    s_weather.setChangeTime(s_settings.changeTime);
    s_weather.setClimate(s_climate);
    s_weather.setMode(mode, kindHere(), s_alone ? 0.0f : kUsual);      // who makes a map looks at what he has just chosen
}

// Something of the kinds or of the climate has been changed: what is there goes by it, soon enough for who tries what suits a map.
const float kSoon = 2.0f;               // seconds
void renew()
{
    s_weather.setKinds(kinds());
    if (!s_server || s_loading || s_waits)
        return;
    const Mode mode = modeHere();
    s_climate = climateHere(mode);
    s_weather.setClimate(s_climate);
    s_weather.again(mode, kindHere(), s_weather.state().kind, kSoon);
}

// --- what a map sets itself ---

std::string folderOfMod() { return (hfe::settings ? hfe::settings->stringGet("GSModDirectory", "") : std::string()) + "/"; }
std::string folderOfLevel() { return folderOfMod() + s_path; }

bool readOpen(const std::string& name, std::string& text)
{
    text.clear();
    std::ifstream file(name.c_str(), std::ios::binary);
    if (!file)
        return false;
    char bytes[4096];
    while (text.size() <= kMostText && file)
    {
        file.read(bytes, sizeof(bytes));
        text.append(bytes, static_cast<size_t>(file.gcount()));
    }
    return true;
}

bool Open::changed(const std::string& name)
{
    std::string now;
    readOpen(name, now);
    const bool same = now == text, result = same && fresh;
    text.swap(now);
    fresh = !same;
    return result;
}

void run(std::string text, const std::string& name)
{
    shorten(text, name);
    std::istringstream lines(text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? text.substr(3) : text);
    std::string line;
    for (int number = 1; io::mainConsole && std::getline(lines, line); ++number)
    {
        const char* const blank = " \t\r";
        line.erase(0, line.find_first_not_of(blank));
        line.erase(line.find_last_not_of(blank) + 1);
        const std::string word = lower(line.substr(0, line.find_first_of(blank)));
        if (line.empty() || word == "rem")
            continue;
        std::string trouble, answer;
        if (word.compare(0, 16, "openbf2.weather.") != 0)
            trouble = "only commands of openbf2.weather count here";
        else if (line.size() > 1000)            // OldConsole::executeLine would take no notice of it
            trouble = "the line is too long";
        else
        {
            s_heard = &trouble;
            io::mainConsole->executeLine(line + "\n", answer, false, false, false, false, true);
            s_heard = 0;
            if (trouble.empty())
                trouble = answer.substr(0, answer.find_last_not_of("\r\n") + 1);
        }
        if (trouble.empty())
            continue;
        say("%s", name + ", line " + std::to_string(number) + ": " + trouble);
        io::mainConsole->output(name + ", line " + std::to_string(number) + ": " + trouble + "\n");
    }
}

// That of the archives, then the one in the folder of the level, which takes no archive to change.
void runMap()
{
    std::string text;
    readOpen(folderOfLevel() + kMapFile, s_openMap.text);
    s_openMap.fresh = false;
    if (textOf(s_path + kMapFile, text) && text != s_openMap.text)
        run(text, std::string(kMapFile) + " of the level");
    run(s_openMap.text, folderOfLevel() + kMapFile);
}

// An order, from whoever may give one.
void obey(Kind kind, float seconds)
{
    s_weather.call(kind, seconds);
    say("%s", std::string(kinds().nameOf(kind)) + " was called, in " + std::to_string(s_weather.state().lasts / kTicksPerSecond) + " s");
}

void endOrder(float seconds)
{
    s_weather.release(seconds);
    say("%s", std::string("the order has ended: ") + nameOf(s_weather.mode()));
}

// Those that were given while a script or a file was read.
void obeyAll()
{
    Kind kind;
    if (s_order.on && kinds().find(s_order.kind, kind))
        obey(kind, s_order.seconds);
    else if (s_order.ends && s_weather.called())
        endOrder(s_order.seconds);
    s_order.on = s_order.ends = false;
}

// Who makes a map or a mod has its file open beside the game: it is read again when it has changed. Not while others play against who hosts
// the match: refusal.
void watch(double seconds)
{
    s_sinceOpen += seconds;
    if (s_sinceOpen < 1.0 || s_demo)
        return;
#if !DEDICATED
    if (playsWithOthers())
        return;
#endif
    s_sinceOpen = 0.0;
    const bool ofMap = s_settings.maps && s_openMap.changed(folderOfLevel() + kMapFile), ofMod = s_openMod.changed(folderOfMod() + kModFile);
    if (!ofMap && !ofMod)
        return;
    if (ofMod)
        s_ofMod = {};
    const std::string now = kinds().nameOf(s_weather.state().kind), fixed = lower(s_settings.kind);
    const Settings was = s_settings;
    s_settings = s_own;
    s_order.on = s_order.ends = false;
    readLevel();
#if !DEDICATED
    if (ofMod)
    {
        sounds::levelBegins();
        groundBegins();
    }
#endif
    s_loading = s_ofMap = true;
    if (s_settings.maps)
        runMap();
    s_loading = s_ofMap = false;
    if (s_ruled)
    {
        s_settings.mode = was.mode;
        s_settings.kind = was.kind;
        s_settings.climate = was.climate;
    }
    const Mode mode = modeHere();
    Kind kind = Clear;
    kinds().find(now, kind);
    s_climate = climateHere(mode);
    s_weather.setKinds(kinds());
    s_weather.setClimate(s_climate);
    if (s_weather.called() || (mode == s_weather.mode() && (mode != Fixed || fixed == lower(s_settings.kind))))
        s_weather.again(mode, kindHere(), kind, kSoon);
    else
        s_weather.setMode(mode, kindHere(), kSoon);
    say("%s", (ofMod ? folderOfMod() + kModFile : folderOfLevel() + kMapFile) + " has been read again: " + nameOf(mode)
                  + (mode == Fixed ? " " + s_settings.kind : std::string()));
    obeyAll();
}

// Whether there is anything to come, for who gets the pictures of a level ready.
void foretell() { s_shared.expected = s_weather.active() || (s_server && modeHere() != Original); }

bool s_groundTold = false;              // of this level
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
    if (!s_groundTold && groundChanges())
    {
        const std::string names = groundNames();
        s_groundTold = !names.empty();
        if (s_groundTold)
            say("the ground of this mod: %s", names);
    }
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

// The ground or the water above it: what drops hit, and what fog lies on.
float openHeightAt(void* from, float x, float z)
{
    world::IHeightmapCluster* const ground = static_cast<world::IHeightmapCluster*>(from);
    return (std::max)(heightAt(from, x, z), ground->getWaterLevelInWorldCoords(x, z));
}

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
        s_land.step(&openHeightAt, ground, 1);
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
    if (s_weather.active() && canBeSeen())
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

void show(double seconds)
{
    if (s_weather.active())
        learnMap();
    s_shared.area = s_shared.half > 0.0f ? (std::min)(5000.0f, (std::max)(900.0f, 1.25f * s_shared.half)) : 0.0f;
    // Whoever hosts a match on a computer that cannot show its weather does not hear it either.
    static const Weather none;
    const Weather& here = canBeSeen() ? s_weather : none;
    if (here.active() && world::objectManager)
    {
        Mat4 camera = Mat4::getIdentity();
        world::objectManager->getCameraInfo(&camera, 0, 0);
        const Vec3 eye = { camera.m[12], camera.m[13], camera.m[14] };
        const float half = s_shared.half;
        const Levels levels = half > 0.0f ? here.levelsAt(eye.x / half, eye.z / half) : here.levels();
        tracksStep(seconds, levels.snow, eye);
        world::IHeightmapCluster* const ground = cluster();
        s_splashes.step(static_cast<float>(seconds), levels.rain, eye, camera.m[8], camera.m[10], ground ? &openHeightAt : 0, ground);
    }
    sounds::step(here, s_shared.half, s_shared.area, static_cast<float>(seconds));
    effects::step(here, s_shared.half, s_shared.area);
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

Settings::Settings()
    : mode("original"), kind("clear"), seed(0), changeTime(0.0f), light(LightForStrangers), restarts(false), maps(true), from(-1.0f), log(0.0f)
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

void hide(bool on)
{
#if !DEDICATED
    // The game takes the fog of the level out of the commander's view from above (Player::setOverheadCameraTopDownView): that sees through all
    // of this too. Both have to be set for the picture to be from there: the first stays while the screen of the commander is open.
    const world::IPlayer* const player = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    on = on || (player && player->getOverheadCameraTopDownView() && player->getCommanderCamOverhead());
#endif
    s_shared.hidden = on;
}
const Settings& settings() { return s_settings; }

void levelBegins(const std::string& levelPath, const std::string& levelName, bool server, bool demo)
{
    calm();
    s_shared.area = s_shared.half = 0.0f;
    s_settings = s_own;                 // what the level before said has gone with it
    s_demo = demo && !server && !s_weather.active();
    s_server = server || s_demo || s_alone;
    s_loading = true;
    s_waits = s_server;
    s_ofMap = true;
    s_ruled = false;
    s_level = levelName;
    s_path = levelPath;
    s_night = isNightLevel(levelName);
    readLevel();
    readOpen(folderOfMod() + kModFile, s_openMod.text);
    s_openMod.fresh = false;
    s_order.on = s_order.ends = false;
    s_land.forget();
    foretell();
    // A client keeps what it has been told: the server may have spoken before the map did.
#if !DEDICATED
    sounds::levelBegins();
    groundBegins();
    s_groundTold = false;
    tracksBegin();
    s_splashes.forget();
#endif
}

void levelScriptsRan()
{
    if (s_server && !s_demo && s_settings.maps)
        runMap();
    s_ofMap = false;
    foretell();
}

void levelEnds()
{
    calm();
    s_night = false;
    s_ofLevel = false;                  // what is set now is for all that come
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
    strangers += canBeSeen() ? 0 : 1;                                   // who hosts it, on such a computer
    // Before any weather is there: one that comes later must not get through for a minute.
    s_weather.setLimited(s_settings.light == LightAlways || (s_settings.light == LightForStrangers && strangers > 0));
    if (s_waits)
    {
        s_waits = false;
        begin(seedHere());
        obeyAll();
    }
    watch(seconds);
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
    if (!s_wentOn)
    {
        // It spoke while the level was loading: the time went on meanwhile.
        const double since = std::chrono::duration<double>(std::chrono::steady_clock::now() - s_heardAt).count();
        seconds = since > 1.0 ? (std::max)(seconds, since) : seconds;
        s_wentOn = true;
    }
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
    s_heardAt = std::chrono::steady_clock::now();
    s_wentOn = false;
    foretell();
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

std::string setMode(const std::string& name)
{
    std::string answer;
    if (notHere(answer))
        return answer;
    Mode mode;
    if (!modeOf(name, mode))
        return "openbf2.weather.mode original, fixed or dynamic";
    keep(&Settings::mode, std::string(nameOf(mode)));
    s_order.on = false;                         // as in a match: an order is for the mode that it was given in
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

std::string setMaps(bool count)
{
    std::string answer;
    if (!notHere(answer))
        keep(&Settings::maps, count);           // from the next map on
    return answer;
}

std::string setFrom(float degrees)
{
    std::string answer;
    if (notHere(answer))
        return answer;
    if (!(degrees <= 360.0f))
        return "openbf2.weather.from 0 to 360 degrees: 0 north, 90 east; -1: as the climate has it";
    keep(&Settings::from, degrees < 0.0f ? -1.0f : std::fmod(degrees, 360.0f));
    renew();
    return "";
}

void tell(const std::string& text)
{
    if (text.empty())
        return;
    if (s_heard)
        *s_heard = s_heard->empty() ? text : *s_heard;
    else if (io::mainConsole)
        io::mainConsole->output(text + "\n");
}

std::string setOnMap(const std::string& part, const std::string& kind, const std::string& value)
{
    std::string answer, trouble;
    if (notHere(answer))
        return answer;
    const bool there = s_weather.active() && !s_loading && !s_waits;
    const Change what = { part, !kind.empty() ? kind : there ? std::string(kinds().nameOf(s_weather.state().kind)) : s_settings.kind, value };
    if (!s_ofLevel)
    {
        s_files = ofTheMod();
        s_shipped = s_files.kinds;
    }
    if (!change(what, trouble))
        return "openbf2.weather." + part + ": " + trouble;
    if (!s_ofLevel)
    {
        s_everywhere.push_back(what);
        return "";
    }
    renew();
    Kind meant;
    if (s_alone && !s_loading && kinds().find(what.kind, meant) && (!there || s_weather.state().kind != meant))
        s_weather.call(meant, 0.0f);            // one looks at what one sets
    return there || s_loading || s_waits || !s_server || s_alone ? "" : "There is no weather now: openbf2.weather.call " + what.kind + " shows it";
}

std::string onMap(const std::string& part, const std::string& name)
{
    Kind kind = Clear;
    const bool named = !name.empty() && kinds().find(name, kind);
    const bool there = s_weather.active() && (!named || kind == s_weather.state().kind);
    if (!named)
        kind = there ? s_weather.state().kind : kindHere();
    std::string text = partOf(there ? s_weather.state().after : kinds().levelsOf(kind), part);
    const std::string what = lower(part);
    if (text == "none" && there && (what == "hazecolor" || what == "cloudcolor"))
    {
        char own[64];
        const float* const color = s_shared.shown[what == "cloudcolor" ? 1 : 0];
        std::snprintf(own, sizeof(own), ", which makes it %.2f/%.2f/%.2f", color[0], color[1], color[2]);
        text += own;
    }
    return std::string(kinds().nameOf(kind)) + ": " + text;
}

namespace {

// The climate that the map has for itself, changed by `with`; the first time it begins with nothing.
template <class With>
std::string onClimate(With with)
{
    std::string answer;
    if (notHere(answer))
        return answer;
    if (!s_ofLevel)
        return "No map is loaded: this stands in its openbf2_weather.con";
    Climate own;
    if (!s_files.file.climateNamed(kLevelClimate, own))
        own.name = kLevelClimate;
    with(own);
    s_files.file.setClimate(own);
    renew();
    return "";
}

std::string quoted(const std::string& name) { return name.find(' ') == std::string::npos ? name : "\"" + name + "\""; }

} // namespace

std::string setOften(const std::string& name, float often)
{
    Kind kind;
    if (!kinds().find(name, kind))
        return "openbf2.weather.often <weather> <number>, 0 for never:" + allKinds();
    return onClimate([&](Climate& own) { own.weight[kind] = (std::min)(1000.0f, (std::max)(0.0f, often)); });
}

std::string setHold(float least, float most)
{
    if (!(least > 0.0f && most > 0.0f))
        return "openbf2.weather.hold <minutes> [<minutes at most>]";
    return onClimate([&](Climate& own) {
        own.holdLow = (std::min)(86400.0f, (std::max)(10.0f, 60.0f * (std::min)(least, most)));
        own.holdHigh = (std::min)(86400.0f, (std::max)(10.0f, 60.0f * (std::max)(least, most)));
    });
}

std::string save()
{
    std::string answer;
    if (notHere(answer) || s_loading)
        return answer;
    if (!s_server || !s_ofLevel || s_waits)
        return "No match is running";
    const Mode mode = s_weather.called() ? Fixed : modeHere();
    std::string text = "rem The weather of " + s_level + ", as it was in a match. It counts in the folder of the level, or beside the Init.con in its\r\n"
                       "rem server.zip, under the name " + kMapFile + ".\r\n";
    char number[64];
    const auto line = [&](const std::string& what) { text += "openbf2.weather." + what + "\r\n"; };
    line(std::string("mode ") + nameOf(mode));
    if (mode == Fixed)
        line("kind " + quoted(kinds().nameOf(s_weather.called() ? s_weather.state().kind : kindHere())));
    Climate own;
    if (mode == Dynamic && !s_settings.climate.empty())
        line("climate " + quoted(s_settings.climate));
    else if (mode == Dynamic && file().climateNamed(kLevelClimate, own))
    {
        for (int i = 0; i < kinds().size(); ++i)
            if (own.weight[i] > 0.0f)
            {
                std::snprintf(number, sizeof(number), " %g", own.weight[i]);
                line("often " + quoted(kinds().nameOf(i)) + number);
            }
        std::snprintf(number, sizeof(number), "hold %g %g", own.holdLow / 60.0f, own.holdHigh / 60.0f);
        line(number);
    }
    if (s_settings.from >= 0.0f)
    {
        std::snprintf(number, sizeof(number), "from %g", s_settings.from);
        line(number);
    }
    for (int i = 0; i < kinds().size(); ++i)
        for (const char* const* part = kParts; *part; ++part)
        {
            const std::string value = partOf(kinds().levelsOf(i), *part);
            if (value != partOf(s_shipped.levelsOf(i), *part))
                line(std::string(*part) + " " + quoted(kinds().nameOf(i)) + " " + value);
        }

    // Nobody's file is written over.
    std::string name = folderOfLevel() + kMapFile, taken;
    const bool free = !readOpen(name, taken);
    for (int i = 2; readOpen(name, taken); ++i)
        name = folderOfLevel() + "openbf2_weather_" + std::to_string(i) + ".con";
    std::ofstream to(name.c_str(), std::ios::binary);
    to << text;
    to.close();
    if (!to)
        return "Cannot write " + name;
    return "Written to " + name + (free ? "" : std::string(". What counts is ") + kMapFile + ", which was there already");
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
    if (s_night)
        return s_level + ": " + kNight;
    if (s_loading || s_waits)
    {
        s_order.on = true;
        s_order.ends = false;
        s_order.kind = name;
        s_order.seconds = seconds;
        return "";
    }
    if (!s_server)
        return "No match is running";
    obey(kind, seconds);
    return "";
}

std::string stop(float seconds)
{
    std::string answer;
    if (notHere(answer))
        return answer;
    s_order.on = false;
    s_order.ends = s_loading;
    s_order.seconds = seconds;
    if (s_server && !s_loading && !s_waits)
        endOrder(seconds);
    return "";
}

std::string status()
{
    const State& state = s_weather.state();
    if (!state.on)
        return s_night ? std::string("off: ") + kNight : "off: the map's own weather";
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

void previews() { s_alone = true; }
bool canBeDrawn() { return !s_shared.unseen; }
bool canBeSeen() { return canBeDrawn() && !s_night; }

std::string ofLevel()
{
    std::string text;
    return textOf(s_path + kMapFile, text) ? text : std::string();
}
void unregisterHost() { classManager->unregisterSimpleSingleton(std::string(kSingleton)); }

} // namespace weather
} // namespace hfe
} // namespace dice
