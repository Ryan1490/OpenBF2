// [CHOSEN, not recovered] docs/weather.md. The weather of Weather.h in the engine. The server, or the player's own game,
// decides; the clients that can show it are told, and nobody else hears a word. A dedicated server needs no graphics for it.

#ifndef GAME_WEATHER_WEATHERENGINE_H
#define GAME_WEATHER_WEATHERENGINE_H

#include "WeatherFile.h"
#include "WeatherLand.h"
#include "WeatherPlan.h"

#include "../../Math/Vec3.h"

#include <string>

namespace dice {
namespace hfe {
namespace weather {

// The data block that carries pack(). GameClient::handleDataBlock of the retail game drops numbers that it does not know
// (BF2.exe 0x004D5A40), and it is never sent to such a client anyway: ClientInfo.h, kSeesWeather.
const unsigned int kBlock = 0x57544852u;

const Weather& current();
// What the engine, the mod and the level say about the weather, one over the other: openbf2_climates.txt, Common/Weather/Weather.con with
// the S_Weather_<...> of Common/Sound/ModGameSounds.con, and openbf2_weather.con.
const Kinds& kinds();
const File&  file();
float halfOfMap();                      // its half width in metres; 0: not known yet
const Land& land();                     // not ready before some seconds of weather; on a dedicated server, of one with a mist
Weather::Place placeOf(const Vec3& at);
// The wind over the level without its gusts, that of the map and that of the weather, metres a second: the server and every computer that knows the weather have the same.
Vec3 windNow();
// How far a bot sees from there, metres, that would see `own` on a clear day. The player beside it sees the same through the picture.
float sightFrom(const Vec3& eye, float own);
// And whether it sees through what stands on the way to a place, such as the wall of a storm of sand that has not come to the bot yet.
bool sees(const Vec3& eye, const Vec3& place);
// How much of what a bot could hear there the rain, the storm and the wind cover, 0 to 1.
float noiseAt(const Vec3& at);

// --- the server, a player's own game among them ---
// Before the level's scripts. `demo`: one is played back; who watches it decides, unless the demo has a weather of its own.
// openbf2.con of the mod runs, or has run. What it says counts where nobody has chosen anything: a server has read its own settings by then, and they stay.
void modLines(bool run);
void levelBegins(const std::string& levelPath, const std::string& levelName, bool server, bool demo);
void levelScriptsRan();                 // before the rules of the match speak: what the map sets itself, openbf2_weather.con
void roundBegins();
void levelEnds();
// `strangers`: clients that cannot show the weather. True: tell the others now.
bool serverStep(double seconds, int strangers);
std::vector<unsigned char> message(bool everybody);

// --- a client of somebody else's server ---
void clientStep(double seconds);
void received(const unsigned char* data, unsigned int size);
void forget();                          // before it joins and after it has left

// --- what the console sets: Weather/WeatherConsole.cpp ---
enum Light { LightNever, LightForStrangers, LightAlways };
struct Settings
{
    std::string mode, kind, climate;    // "original"; of the mode "fixed"; "": the map's
    int   seed;                         // 0: another one for each match
    float changeTime;                   // seconds; 0: one to three minutes
    int   light;                        // enum Light
    bool  restarts;                     // with each round
    bool  maps;                         // what a map asks for counts
    float from;                         // degrees, where the wind comes from; below 0: as the climate has it
    float log;                          // seconds between two lines on stderr; 0: none
    std::vector<Turn> then;             // what comes in the course of each round

    Settings();
};
const Settings& settings();
// Each answers "" or why not. On somebody else's server they change nothing.
std::string setMode(const std::string& mode);
std::string setKind(const std::string& kind);
std::string setClimate(const std::string& climate);
std::string setSeed(int seed);
std::string setChangeTime(float seconds);
std::string setLight(int light);
std::string setRestarts(bool restarts);
std::string setMaps(bool count);
std::string setFrom(float degrees);
void        setLog(float seconds);
// "blizzard 10 5 again" adds one, "none" takes all of them away; without words it answers what they are.
std::string setThen(const std::vector<std::string>& words);
// On this map alone, or on all of them while none is loaded. A part of a weather (WeatherFile.h): of a kind, of "all", or without one of the
// weather that is there; how often a kind comes, and the minutes that one stays, in the mode "dynamic".
// "default" takes back what has been set.
std::string setOnMap(const std::string& part, const std::string& kind, const std::string& value);
std::string onMap(const std::string& part, const std::string& kind = "");
// One of kWords: what a weather is made of. Without words it answers what that is now.
std::string define(const std::string& what, const std::vector<std::string>& words);
std::string setOften(const std::string& kind, float often);
std::string setHold(float least, float most);
std::string save();                     // all of that as the openbf2_weather.con of the map
void        tell(const std::string& text);          // to who has typed it, or with the line of the file that it stands in
std::string call(const std::string& kind, float seconds);
std::string stop(float seconds);
std::string status();
// For a page with buttons. Whether a match runs whose weather this program decides, and the kind that was called; -1: none.
bool decides();
int  ordered();

// For the renderer, which is another image: `const Shared*` under this name.
const char kSingleton[] = "OpenBF2Weather";
struct Tracks;
class Splashes;
struct Shared
{
    const Weather* weather;
    float area;                         // metres from the middle of the map to where lightning strikes at most; 0: not known yet
    float half;                         // half of the map's width in metres, for Weather::levelsAt; 0: not known yet
    unsigned level;                     // another number for other textures than before
    char textures[TextureCount][160];   // files of the mod or the level; "": the engine's own
    float snowMetres, snowStrength;     // Picture, of its snow
    mutable float soldier[3];           // told by the renderer for the log: the water and the snow on what this player holds, and the
                                        // rain that reaches it, 0 to 1; the first is -1 until there is an answer
    mutable float shown[2][3];          // told by the renderer for the console: the colours of the haze and of the clouds
    bool hidden;                        // this picture is to show the map in its own weather, whatever falls
    const Land* land;
    const Tracks* tracks;               // WeatherTracks.h
    const Splashes* splashes;           // WeatherSplashes.h
    bool expected;                      // this level has a weather of ours, or is to have one as soon as it begins
    mutable bool unseen;                // told by the renderer: this graphics card cannot draw any of it
};
void registerHost();
void modIsThere();                      // its archives are mounted, and nobody has set anything yet
void unregisterHost();
void previews();                        // the editor: it is no server, and still has the weather of its maps. serverStep once per picture
std::string ofLevel();                  // the editor: what openbf2_weather.con of the level says, in its archives or open
void hide(bool on);                     // before each picture
bool canBeDrawn();                      // by this computer: ClientInfo::m_seesWeather
bool canBeSeen();                       // the same, and this is no night map. If not, nothing of it is heard or thrown up here either

} // namespace weather
} // namespace hfe
} // namespace dice

#endif // GAME_WEATHER_WEATHERENGINE_H
