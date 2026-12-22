// [CHOSEN, not recovered] docs/weather.md. The weather of a match: one state, worked out by the server and told to its
// clients. It depends on nothing but the time of the match, a seed, the climate of the map and the orders that were given.
//
// This half is plain values, without the engine: Code/Tests/weather_state.cpp. WeatherEngine.cpp puts it to work.

#ifndef GAME_WEATHER_WEATHER_H
#define GAME_WEATHER_WEATHER_H

#include <cstdint>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace weather {

// The order is that of the wire and of the climate file: new ones go to the end.
enum Kind { Clear, Cloudy, Overcast, LightRain, Rain, Storm, LightSnow, Snow, Blizzard, KindCount };
enum Mode { Original, Fixed, Dynamic, ModeCount };          // of the server; an order comes on top of it

const char* nameOf(Kind kind);
bool        kindOf(const std::string& name, Kind& kind);    // the name, or its number
const char* nameOf(Mode mode);
bool        modeOf(const std::string& name, Mode& mode);

// 0 to 1, except for the wind. All of them 0: what the map has by itself.
struct Levels
{
    float cloud, rain, snow, storm;
    float wind;                         // metres per second, on top of the map's
    float from;                         // degrees, where the wind and the clouds come from: 0 north (+z), 90 east (+x)

    Levels() : cloud(0), rain(0), snow(0), storm(0), wind(0), from(0) {}
};
Levels levelsOf(Kind kind);

// How likely each kind is on a map, and how long it stays.
struct Climate
{
    std::string name;
    float weight[KindCount];
    float holdLow, holdHigh;            // seconds
    float wind;                         // a factor
    float from;                         // of Levels; below 0: drawn from the seed

    Climate();
    bool known() const;                 // one that has nothing to offer keeps the weather of the map
};

// The text of the file that comes with the engine, and that of a level: docs/weather.md
class Climates
{
public:
    // Lines that say nothing useful are told in `complaints` and left out.
    void read(const std::string& text, std::vector<std::string>* complaints = nullptr);
    // `map` is the name of the level's directory, without regard to upper and lower case.
    bool of(const std::string& map, Climate& climate) const;
    bool named(const std::string& name, Climate& climate) const;
    size_t size() const { return m_climates.size(); }

private:
    struct Place { std::string map, climate; };
    std::vector<Climate> m_climates;
    std::vector<Place>   m_places;
};

const int kTicksPerSecond = 10;

// Everything that a client needs. A server tells it whole: who joins in a storm is in the storm.
struct State
{
    bool     on;                        // false: the map's own weather, and nothing here is used
    bool     limited;                   // light rain and light snow only: somebody here cannot see any of it
    Kind     kind;                      // where it is going, or where it is
    uint16_t orders;                    // changes with each step that did not come by itself
    uint32_t seed;
    uint32_t clock;                     // ticks since the map began
    uint32_t began, lasts;              // the change under way, in ticks of `clock`
    Levels   before, after;
    float    wet, cover, limit;         // the ground; how far `limited` has come

    State();
    bool operator==(const State& other) const;
};

// Of a fixed size. unpack takes nothing that it would not have written: it comes from the network.
std::vector<unsigned char> pack(const State& state);
bool unpack(const unsigned char* data, size_t size, State& state);

struct Strike
{
    double time;                        // seconds of the clock
    float  x, z;                        // -1 to 1, of the area that the storm covers
    float  strength;                    // 0 to 1
    bool   inside;                      // a flash in the clouds, without a bolt
    unsigned number;                    // what the shape of the bolt is drawn from
};

class Weather
{
public:
    Weather();

    // --- the server ---
    // A map begins: no change to be seen, the weather is there.
    void begin(Mode mode, Kind fixed, const Climate& climate, uint32_t seed);
    // While it is played; `seconds` 0 for one to three minutes, as drawn. `at once` only for a map that begins.
    void setMode(Mode mode, Kind fixed, float seconds);
    void call(Kind kind, float seconds);
    void release(float seconds);        // the order ends: back to what the mode says
    void setLimited(bool limited);
    void setClimate(const Climate& climate) { m_climate = climate; }    // before setMode
    void setChangeTime(float seconds) { m_changeTime = seconds; }   // for those that come by themselves; 0: drawn
    bool called() const { return m_called; }
    Mode mode() const { return m_mode; }
    double untilNext() const;           // seconds; below 0: nothing will come by itself

    // --- a client ---
    // Small differences of the clock are made up for slowly.
    void follow(const State& state);
    void forget();

    // --- both ---
    void advance(double seconds);

    const State& state() const { return m_state; }
    bool   active() const { return m_state.on; }
    double now() const;                                             // seconds, between the ticks too
    Levels levels() const;                                          // at now(), under the limit
    float  wet() const { return m_state.wet; }
    float  cover() const { return m_state.cover; }
    float  change() const;                                          // 0 to 1; 1: nothing is changing
    // The clouds come from where the wind does. The share of the sky that they have passed, and what is before and behind.
    float  front() const;
    // With gusts: metres per second and degrees.
    void   windAt(double time, float& speed, float& from) const;
    float  gustAt(double time) const;                               // 0 to 1
    // Those of [begin, end), seconds of the clock.
    void   strikes(double begin, double end, std::vector<Strike>& found) const;

private:
    void  tick();
    void  changeTo(Kind kind, float seconds);
    void  drawNext(bool soon);
    Kind  draw(Kind now);
    float drawn(float low, float high);
    float changeTime(float seconds);
    Levels levelsAt(double clock) const;
    Levels goalOf(Kind kind);

    State    m_state;
    double   m_rest;                    // of a tick, 0 to 1
    double   m_behind;                  // ticks that a client still has to make up for
    bool     m_directs;                 // a server
    Mode     m_mode;
    Kind     m_fixed;
    bool     m_called;
    Climate  m_climate;
    uint32_t m_draws, m_next;
    float    m_changeTime;
};

} // namespace weather
} // namespace hfe
} // namespace dice

#endif // GAME_WEATHER_WEATHER_H
