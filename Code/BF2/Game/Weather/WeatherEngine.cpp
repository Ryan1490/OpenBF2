// [CHOSEN, not recovered] docs/weather.md
#include "WeatherEngine.h"
#include "../Functions/ModLog.h"

#include "../IGameLogic.h"
#include "../ModInfo.h"
#include "../GameLogic/ScoreSystem/ScoreManager.h"
#include "../../Scene/Object/WindManager.h"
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
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <set>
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
namespace world { extern IBase* scoreManager; extern IBase* windManager; }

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
Plan     s_plan;                        // Settings::then, in this round
struct { bool on = false, ends = false; std::string kind; float seconds = 0.0f; } s_order;     // by a script or a file while it was read
bool     s_planned = false;             // what is there is there by the plan
std::chrono::steady_clock::time_point s_heardAt;        // the last message of the server
bool     s_wentOn = true;               // a step has been made since

uint16_t s_told = 0;                    // State::orders of the last message
bool     s_toldOn = false;
double   s_sinceTold = 0.0, s_sinceLog = 0.0;

// About a file of the mod or of the level.
void wrong(const char* format, const std::string& what)
{
    char text[512];
    std::snprintf(text, sizeof(text), format, what.c_str());
    modlog::wrong("Weather: %s", text);
}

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
const char kModFile[] = "Common/Weather/Weather.con";       // what a mod sets for all of its maps, in the same words
const char* const kModSounds[] = { "Common/Sound/GameSounds.con", "Common/Sound/ModGameSounds.con" };      // S_Weather_<...> among the others

struct Files
{
    Kinds kinds;
    File  file;
};
bool  s_modIsThere = false;             // its archives are mounted
bool  s_modRuns = false;                // its script does: what it says is of the mod
Settings s_modSays;                     // and counts where nobody has set anything else
bool  s_linesRun = false;               // likewise the lines of its openbf2.con
std::set<std::ptrdiff_t> s_chosen;      // which of the settings somebody has set for all levels who is not the mod: a server's own settings, the console
Files s_files;                          // with what the level says
bool  s_ofLevel = false;                // s_files is filled
Kinds s_shipped;                        // those of s_files, before anybody has changed one
struct Change { std::string what; std::vector<std::string> words; };        // a part, then a kind and a value; or one of kWords
std::vector<Change> s_everywhere;       // made while there was no level: on all of them
std::string* s_heard = 0;               // who runs a file wants to know what is wrong with its line

struct Open                             // a file that somebody may have open beside the game
{
    std::string text;
    bool fresh = false;

    bool changed(const std::string& name);              // once, as soon as it has been the same twice since
};
Open   s_openMap, s_openMod, s_openSounds;      // in the folders of the level and of the mod
double s_sinceOpen = 0.0;

// None of these files comes near to it. What is longer counts up to there, in whole lines, and one is told.
const size_t kMostText = 262144;
void shorten(std::string& text, const std::string& name)
{
    if (text.size() <= kMostText)
        return;
    text.erase(text.find_last_of('\n', kMostText) + 1);
    wrong("%s is too long: only its first 256 KB count", name);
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

// The engine's own climates and what the mod says; a program has one mod as long as it runs.
struct { Files files; bool shipped = false, mod = false, open = false; } s_ofMod;
void runMod();
const Files& ofTheMod()
{
    if (!s_ofMod.shipped)
    {
        s_ofMod.shipped = true;
        const std::string path = besideTheProgram("openbf2_climates.txt");
        std::ifstream file(path.c_str(), std::ios::binary);
        std::stringstream text;
        text << file.rdbuf();
        if (!file || text.str().empty())
            wrong("%s is missing: without a climate the weather does not change by itself", path);
        std::vector<std::string> complaints;
        s_ofMod.files.file.read(text.str(), s_ofMod.files.kinds, &complaints);
        for (const std::string& one : complaints)
            wrong("%s", "openbf2_climates.txt, " + one);
    }
    if (!s_ofMod.mod && s_modIsThere)
    {
        s_ofMod.mod = true;
        runMod();
    }
    return s_ofMod.files;
}

const Files& files() { return s_ofLevel && !s_modRuns ? s_files : ofTheMod(); }

const char kLevelClimate[] = "level";

std::string allKinds()
{
    std::string names;
    for (int i = 0; i < files().kinds.size(); ++i)
        names += std::string(" ") + files().kinds.nameOf(i);
    return names;
}

// What a weather is made of, or a part of one kind of it or of all. False: `trouble` says why not, and nothing has changed.
bool change(Files& files, const Change& what, std::string& trouble)
{
    for (const Word* word = kWords; word->name; ++word)
        if (lower(word->name) == lower(what.what))
        {
            std::vector<std::string> words = what.words;
            const bool back = words.size() == 1 && lower(words[0]) == "default";
            if (back)                       // what the mod has, or in its own script the engine
                words[0] = s_modRuns ? File().said(what.what, files.kinds) : ofTheMod().file.said(what.what, files.kinds);
            return files.file.say(what.what, words, files.kinds, trouble);
        }

    Kinds& all = files.kinds;
    const std::string& name = what.words[0], &value = what.words[1];
    Kind first = 0, last = all.size() - 1;
    if (lower(name) != "all")
    {
        if (!all.find(name, first))
        {
            trouble = "there is no weather '" + name + "'; all, or one of" + allKinds();
            return false;
        }
        last = first;
    }
    const Kinds& before = s_modRuns ? ownKinds() : s_shipped;
    for (Kind i = first; i <= last; ++i)
    {
        Levels levels = all.levelsOf(i);
        Kind kind = i;
        std::vector<std::string> parts(1, what.what);
        const bool back = lower(value) == "default";
        if (back && i >= before.size())
            continue;
        if (back && lower(what.what) == "color")
            parts = { "hazeColor", "cloudColor", "sandColor" };
        for (const std::string& part : parts)
            if (!setPart(levels, part, back ? partOf(before.levelsOf(i), part) : value, trouble))
                return false;
        all.set(all.nameOf(i), levels, kind);
    }
    return true;
}

void readLevel()
{
    s_files = ofTheMod();
    s_ofLevel = true;
    s_shipped = s_files.kinds;
    std::string trouble;
    for (const Change& one : s_everywhere)
        change(s_files, one, trouble);
    s_weather.setKinds(s_files.kinds);
}

// The pictures, for the renderer: it takes them again when the number is another one.
void share(bool again = false)
{
    bool same = !again && s_shared.level != 0;
    for (int i = 0; i < TextureCount; ++i)
    {
        std::string name = s_files.file.texture(static_cast<Texture>(i)).file;
        char (&to)[sizeof(s_shared.textures[0])] = s_shared.textures[i];
        if (name.size() >= sizeof(to))
        {
            wrong("the way to %s is too long", name);
            name.clear();
        }
        same = same && name == to;
        std::memcpy(to, name.c_str(), name.size() + 1);
    }
    const Picture& snow = s_files.file.texture(SnowTexture);
    same = same && snow.strength == s_shared.snowStrength;
    s_shared.snowMetres = snow.metres;
    s_shared.snowStrength = snow.strength;
    if (!same)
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
    if (s_modRuns)
        return "";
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

template <class T>
std::ptrdiff_t memberAt(T Settings::* member)
{
    static const Settings none;
    return reinterpret_cast<const char*>(&(none.*member)) - reinterpret_cast<const char*>(&none);
}

template <class T, class U>
void keep(T Settings::* member, const U& value)
{
    if (s_modRuns)
    {
        s_modSays.*member = value;
        return;
    }
    if (s_linesRun && s_chosen.count(memberAt(member)))
        return;
    if (!s_linesRun && !s_loading)
        s_chosen.insert(memberAt(member));
    s_settings.*member = value;
    if (!s_loading)
        s_own.*member = value;
    s_ruled = s_ruled || (s_loading && !s_ofMap);
}

void apply()
{
    if (!s_server || s_loading || s_waits || s_modRuns)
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
    if (s_modRuns)
        return;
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
    if (!io::mainConsole)
        return;
    for (const Line& line : linesOf(text))
    {
        std::string trouble, answer;
        if (lower(line.text).compare(0, 16, "openbf2.weather.") != 0)
            trouble = "only commands of openbf2.weather count here";
        else if (line.text.size() > 1000)       // OldConsole::executeLine would take no notice of it
            trouble = "the line is too long";
        else
        {
            s_heard = &trouble;
            io::mainConsole->executeLine(line.text + "\n", answer, false, false, false, false, true);
            s_heard = 0;
            if (trouble.empty())
                trouble = answer.substr(0, answer.find_last_not_of("\r\n") + 1);
        }
        if (trouble.empty())
            continue;
        wrong("%s", name + ", line " + std::to_string(line.number) + ": " + trouble);
        io::mainConsole->output(name + ", line " + std::to_string(line.number) + ": " + trouble + "\n");
    }
}

// That of the archives, then the one in the folder of the level, which takes no archive to change. On somebody else's server only what one
// sees and hears of it counts, and nothing that lies open.
void runMap()
{
    std::string text;
    if (!s_server || !readOpen(folderOfLevel() + kMapFile, s_openMap.text))
        s_openMap.text.clear();
    s_openMap.fresh = false;
    if (textOf(s_path + kMapFile, text) && text != s_openMap.text)
        run(text, std::string(kMapFile) + " of the level");
    run(s_openMap.text, folderOfLevel() + kMapFile);
}

template <class T>
void follow(T Settings::* member, const Settings& before)
{
    if (s_own.*member == before.*member)
        s_own.*member = s_modSays.*member;
}

// The sounds of the mod, then its script. `s_ofMod.open`: what lies in its folder goes before what is in its archives.
void runMod()
{
    const auto script = [](const std::string& name) {
        std::string text;
        if (!s_ofMod.open || !readOpen(folderOfMod() + name, text))
            textOf(name, text);
        return text;
    };
    for (const char* const name : kModSounds)
        s_ofMod.files.file.readSounds(script(name));
    const Settings before = s_modSays;
    s_modSays = Settings();
    s_modRuns = true;
    run(script(kModFile), kModFile);
    s_modRuns = false;
    follow(&Settings::mode, before);
    follow(&Settings::kind, before);
    follow(&Settings::climate, before);
    follow(&Settings::seed, before);
    follow(&Settings::changeTime, before);
    follow(&Settings::light, before);
    follow(&Settings::restarts, before);
    follow(&Settings::maps, before);
    follow(&Settings::from, before);
    follow(&Settings::log, before);
    follow(&Settings::then, before);
}

void readMod(bool open)
{
    s_ofMod = {};
    s_ofMod.open = open;
    ofTheMod();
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

// What comes in the course of the round. An order that somebody gives stands until the next of these.
void plan(double seconds)
{
    if (!(s_plan.turns() == s_settings.then))
        s_plan.take(s_settings.then);
    if (s_plan.turns().empty() && !s_planned)
        return;
    const int kPlayed = 1;              // GameLogic's status of a round that goes on
    if (s_night || !gameLogic || gameLogic->getGameStatus() != kPlayed || !world::scoreManager)
        return;
    world::IScoreManager* const scores = static_cast<world::IScoreManager*>(world::scoreManager);
    const int one = scores->getTeamScore(1)->m_tickets, two = scores->getTeamScore(2)->m_tickets;
    const Turn before = s_plan.now() ? *s_plan.now() : Turn();
    if (!s_plan.step(seconds, static_cast<float>(std::min(one, two))) && !(s_planned && !s_plan.now()))
        return;
    Kind kind;
    const Turn* const now = s_plan.now();
    if (now && kinds().find(now->kind, kind))
        obey(kind, Plan::changeOf(*now));
    else if (s_planned)
        endOrder(Plan::changeOf(before));
    s_planned = now != 0;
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
    const bool ofMap = s_settings.maps && s_openMap.changed(folderOfLevel() + kMapFile), sayings = s_openMod.changed(folderOfMod() + kModFile),
               recordings = s_openSounds.changed(folderOfMod() + kModSounds[1]), ofMod = sayings || recordings;
    if (!ofMap && !ofMod)
        return;
    const std::string now = kinds().nameOf(s_weather.state().kind), fixed = lower(s_settings.kind);
    const Settings was = s_settings;
    if (ofMod)
        readMod(true);
    s_settings = s_own;
    s_order.on = s_order.ends = false;
    readLevel();
    s_loading = s_ofMap = true;
    if (s_settings.maps)
        runMap();
    s_loading = s_ofMap = false;
    share(true);
#if !DEDICATED
    sounds::levelBegins();
    groundBegins();
#endif
    if (s_ruled)
    {
        s_settings.mode = was.mode;
        s_settings.kind = was.kind;
        s_settings.climate = was.climate;
        s_settings.then = was.then;
    }
    const Mode mode = modeHere();
    Kind kind = Clear;
    kinds().find(now, kind);
    s_climate = climateHere(mode);
    s_weather.setKinds(kinds());
    s_weather.setClimate(s_climate);
    s_weather.setChangeTime(s_settings.changeTime);
    if (s_weather.called() || (mode == s_weather.mode() && (mode != Fixed || fixed == lower(s_settings.kind))))
        s_weather.again(mode, kindHere(), kind, kSoon);
    else
        s_weather.setMode(mode, kindHere(), kSoon);
    say("%s", (sayings ? folderOfMod() + kModFile : recordings ? folderOfMod() + kModSounds[1] : folderOfLevel() + kMapFile) + " has been read again: " + nameOf(mode)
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

Vec3 windNow()
{
    Vec3 wind = { 0.0f, 0.0f, 0.0f };
#if !DEDICATED
    if (s_wind.ours)
        wind = Vec3{ s_wind.direction.x * s_wind.speed, 0.0f, s_wind.direction.z * s_wind.speed };
    else
#endif
    if (world::windManager)
        wind = static_cast<world::WindManager*>(world::windManager)->getGlobalWind();
    if (s_weather.active())
    {
        const Levels here = s_weather.levels();
        const float  angle = here.from * 3.14159265f / 180.0f;
        wind.x -= here.wind * std::sin(angle);
        wind.z -= here.wind * std::cos(angle);
    }
    return wind;
}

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

float noiseAt(const Vec3& at)
{
    if (!s_weather.active())
        return 0.0f;
    const Levels here = s_weather.levelsAt(placeOf(at));
    return (std::min)(0.6f * here.rain + 0.45f * here.storm + 0.55f * here.sand + 0.018f * (std::max)(here.wind, 0.0f), 1.0f);
}

// A commander has all of it in his view from above, on the page and on the screen of the game: only the fog of the level itself is taken out there.
void hide(bool on) { s_shared.hidden = on; }
const Settings& settings() { return s_settings; }

void modLines(bool run)
{
    s_linesRun = run;
    if (run && !s_chosen.count(memberAt(&Settings::then)))       // read once more, they would stand there twice
    {
        s_own.then.clear();
        s_settings.then.clear();
    }
}

void levelBegins(const std::string& levelPath, const std::string& levelName, bool server, bool demo)
{
    calm();
    s_shared.area = s_shared.half = 0.0f;
    s_ofLevel = false;
    // In a match of one's own, and on a server, the files that lie open in the folder of the mod go before those of its archives.
    readOpen(folderOfMod() + kModFile, s_openMod.text);
    readOpen(folderOfMod() + kModSounds[1], s_openSounds.text);
    s_openMod.fresh = s_openSounds.fresh = false;
    const bool open = (server || s_alone) && !(s_openMod.text.empty() && s_openSounds.text.empty());
    if (open || s_ofMod.open)
        readMod(open);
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
    share();
    s_order.on = s_order.ends = false;
    s_plan = Plan();
    s_planned = false;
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
    if (!s_demo && s_settings.maps)
    {
        runMap();
        s_weather.setKinds(kinds());
        share();
#if !DEDICATED
        sounds::levelBegins();
        groundBegins();
#endif
    }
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
    s_plan.roundBegins();
    if (s_server && s_planned && s_weather.called())
        endOrder(kSoon);
    s_planned = false;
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
    plan(seconds);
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
        return "There is no climate " + wanted;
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
    const bool there = s_weather.active() && !s_loading && !s_waits && !s_modRuns;
    const Change what = { part, { !kind.empty() ? kind : there ? std::string(kinds().nameOf(s_weather.state().kind)) : s_modRuns ? s_modSays.kind : s_settings.kind, value } };
    if (s_modRuns)
        return change(s_ofMod.files, what, trouble) ? "" : "openbf2.weather." + part + ": " + trouble;
    if (!s_ofLevel)
    {
        s_files = ofTheMod();
        s_shipped = s_files.kinds;
        for (const Change& one : s_everywhere)
            change(s_files, one, trouble);
    }
    if (!change(s_files, what, trouble))
        return "openbf2.weather." + part + ": " + trouble;
    if (!s_ofLevel)
    {
        s_everywhere.push_back(what);
        return "";
    }
    renew();
    Kind meant;
    if (s_alone && !s_loading && kinds().find(what.words[0], meant) && (!there || s_weather.state().kind != meant))
        s_weather.call(meant, 0.0f);            // one looks at what one sets
    return there || s_loading || s_waits || !s_server || s_alone ? "" : "There is no weather now: openbf2.weather.call " + what.words[0] + " shows it";
}

std::string define(const std::string& what, const std::vector<std::string>& words)
{
    std::string answer, trouble;
    if (words.empty())
    {
        answer = files().file.said(what, kinds());
        if (answer.empty())
            s_ofMod.files.file.say(what, words, s_ofMod.files.kinds, answer);           // how it is said
        return answer;
    }
    // Unlike the rest, the script of a map says this to a client too: it is what one sees and hears of a weather, and no server sends it.
    if (s_loading ? s_ofMap && !s_settings.maps : !(answer = refusal()).empty())
        return answer;
    const Change one = { what, words };
    if (s_modRuns)
        return change(s_ofMod.files, one, trouble) ? "" : trouble;
    if (!s_ofLevel)
    {
        Files all = ofTheMod();
        for (const Change& before : s_everywhere)
            change(all, before, trouble);
        if (!change(all, one, trouble))
            return trouble;
        s_everywhere.push_back(one);
        return "";
    }
    if (!change(s_files, one, trouble))
        return trouble;
    if (s_loading)
        return "";
    share();
    const std::string word = lower(what);
    if (word == "addkind" || word == "addclimate" || word == "mapclimate")
        renew();
#if !DEDICATED
    if (word == "sound" || word == "loop")
        sounds::levelBegins();
    if (word.find("material") != std::string::npos)
        groundBegins();
#endif
    return "";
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

// The climate that the map has for itself, changed by `with`; the first time it begins with nothing. In the script of a mod: the one of the
// last addClimate.
template <class With>
std::string onClimate(With with)
{
    std::string answer;
    if (notHere(answer))
        return answer;
    Climate own;
    if (s_modRuns)
    {
        if (!s_ofMod.files.file.climateNamed(s_ofMod.files.file.active(), own))
            return "openbf2.weather.addClimate <name> comes first";
        with(own);
        s_ofMod.files.file.setClimate(own);
        return "";
    }
    if (!s_ofLevel)
        return "No map is loaded: this stands in its openbf2_weather.con";
    if (!s_files.file.climateNamed(kLevelClimate, own))
        own.name = kLevelClimate;
    with(own);
    s_files.file.setClimate(own);
    renew();
    return "";
}

std::string quoted(const std::string& name) { return name.find_first_of(" ,/") == std::string::npos ? name : "\"" + name + "\""; }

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
    for (const Turn& one : s_settings.then)
        line("then " + textOf(one));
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
    for (const Word* word = kWords; word->name; ++word)
    {
        const std::string value = s_files.file.said(word->name, s_files.kinds);
        if (lower(word->name) != "addkind" && value != ofTheMod().file.said(word->name, s_files.kinds))
            line(std::string(word->name) + " " + quoted(value));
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

std::string setThen(const std::vector<std::string>& words)
{
    std::vector<Turn> turns = s_modRuns ? s_modSays.then : s_settings.then;
    std::string answer;
    if (words.empty())
    {
        for (const Turn& one : turns)
            answer += (answer.empty() ? "" : "; ") + textOf(one);
        return answer.empty() ? "nothing" : answer;
    }
    if (notHere(answer))
        return answer;
    if (words.size() == 1 && words[0] == "none")
    {
        keep(&Settings::then, std::vector<Turn>());
        return "";
    }
    Turn turn;
    Kind kind;
    if (!turnOf(words, turn) || (!s_modRuns && turn.kind != "again" && !kinds().find(turn.kind, kind)))
        return "openbf2.weather.then <weather, or again: all anew> <minutes of the round, +5: after the one before, or 50%: of its tickets> [<minutes that it stays> [again]], or none; weather" + allKinds();
    if (turns.size() >= 16)
        return "openbf2.weather.then: there are 16 already";
    turns.push_back(turn);
    keep(&Settings::then, turns);
    return "";
}

std::string call(const std::string& name, float seconds)
{
    std::string answer;
    if (notHere(answer))
        return answer;
    if (s_modRuns)
        return "No map is loaded: this stands in its openbf2_weather.con";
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
    if (notHere(answer) || s_modRuns)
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
        if (!s_plan.turns().empty())
            answer += ", minute " + std::to_string(static_cast<int>(s_plan.minutes())) + " of the round, then: " + setThen({});
    }
    return answer;
}

bool decides() { return s_server && !s_loading && !s_waits; }
int ordered() { return s_weather.called() ? static_cast<int>(s_weather.state().kind) : -1; }

void modIsThere()
{
    s_modIsThere = true;
    ofTheMod();                         // before anybody else sets anything
    s_settings = s_own;
}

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
