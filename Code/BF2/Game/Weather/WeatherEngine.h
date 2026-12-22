// [CHOSEN, not recovered] docs/weather.md. The weather of Weather.h in the engine. The server, or the player's own game,
// decides; the clients that can show it are told, and nobody else hears a word. A dedicated server needs no graphics for it.

#ifndef GAME_WEATHER_WEATHERENGINE_H
#define GAME_WEATHER_WEATHERENGINE_H

#include "Weather.h"

#include <string>

namespace dice {
namespace hfe {
namespace weather {

// The data block that carries pack(). GameClient::handleDataBlock of the retail game drops numbers that it does not know
// (BF2.exe 0x004D5A40), and it is never sent to such a client anyway: ClientInfo.h, kSeesWeather.
const unsigned int kBlock = 0x57544852u;

const Weather& current();

// --- the server, a player's own game among them ---
// Before the level's scripts. `demo`: one is played back; who watches it decides, unless the demo has a weather of its own.
void levelBegins(const std::string& levelPath, const std::string& levelName, bool server, bool demo);
void roundBegins();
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
    float log;                          // seconds between two lines on stderr; 0: none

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
void        setLog(float seconds);
std::string call(const std::string& kind, float seconds);
std::string stop(float seconds);
std::string status();
// For a page with buttons. Whether a match runs whose weather this program decides, and the kind that was called; -1: none.
bool decides();
int  ordered();

// For the renderer, which is another image: `const Shared*` under this name.
const char kSingleton[] = "OpenBF2Weather";
struct Shared
{
    const Weather* weather;
    float area;                         // metres from the middle of the map to where lightning strikes at most; 0: not known yet
    mutable float soldier[3];           // told by the renderer for the log: the water and the snow on what this player holds, and the
                                        // rain that reaches it, 0 to 1; the first is -1 until there is an answer
    bool hidden;                        // this picture is to show the map in its own weather, whatever falls
};
void registerHost();
void unregisterHost();
void hide(bool on);                     // before each picture

} // namespace weather
} // namespace hfe
} // namespace dice

#endif // GAME_WEATHER_WEATHERENGINE_H
