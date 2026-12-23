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

// The order is that of the wire and of the climate file: new ones go to the end. Those of a mod come after them (WeatherFile.h).
enum { Clear, Cloudy, Overcast, LightRain, Rain, Storm, LightSnow, Snow, Blizzard, Fog, Sandstorm, KindCount };
typedef int Kind;
const int kMostKinds = 32;
enum Mode { Original, Fixed, Dynamic, ModeCount };          // of the server; an order comes on top of it

const char* nameOf(Mode mode);
bool        modeOf(const std::string& name, Mode& mode);
std::string lower(std::string text);

// A colour that somebody gives a weather, and how much of it, 0 to 1. Without one it comes from the map's own fog and sun.
struct Paint
{
    float share, color[3];

    Paint() : share(0) { color[0] = color[1] = color[2] = 1.0f; }
};
enum { OfHaze, OfClouds, OfLight, OfSnow, OfSand, PaintCount };

// 0 to 1, except for lightning, wind, its direction and the brightness. As it begins: what the map has by itself. The colours show only
// as far as there is a weather.
struct Levels
{
    float cloud, rain, snow, storm, fog, sand;
    float lightning;                    // bolts and flashes a minute
    float wind;                         // metres per second, on top of the map's
    float from;                         // degrees, where the wind and the clouds come from: 0 north (+z), 90 east (+x)
    float mapColor;                     // how much of the hue of the map's own horizon stays in the grey of the haze, the clouds and the light
    float brightness;                   // of the light that is left, times what the engine works out
    Paint paints[PaintCount];

    Levels() : cloud(0), rain(0), snow(0), storm(0), fog(0), sand(0), lightning(0), wind(0), from(0), mapColor(0), brightness(1) {}
};
const float kDarkest = 0.25f, kBrightest = 2.0f;            // Levels::brightness
Levels between(const Levels& a, const Levels& b, float share);

// How far one sees through it, in metres; 0: as far as the map lets one. The picture fades by it.
float sightIn(const Levels& levels);
// What lies on the ground beside that, a mist and the sand of a storm: how much of the light is lost there in a metre, and how many
// metres up a third of it is left. In a hollow it is thicker.
struct Mist { float lost, high; };
Mist mistIn(const Levels& levels);
Mist sandIn(const Levels& levels);
// How much of it is on a way: the light that comes through is exp(-that). `from` and `to`: metres above the ground around either end.
float mistOver(const Mist& mist, float from, float to, float metres);
// How far one sees through all of it, from so many metres above the ground around to somebody who stands on it; 0: as far as the map
// lets one. Bots see no further.
float sightAt(const Levels& levels, float above);

// The clouds: metres from the highest ground of the map up to them, and how deep they are. A closed cover hangs low enough to fly into;
// `lost`: of the light in a metre of it, 0 while there are gaps. `reach`: 0 keeps them where nobody gets, 1 does not.
struct Layer { float base, deep, lost; };
Layer layerIn(const Levels& levels, float reach);

// The kinds of weather there are: the engine's own, then what a mod or a level adds.
class Kinds
{
public:
    Kinds();
    int  size() const { return static_cast<int>(m_kinds.size()); }
    const char* nameOf(Kind kind) const;                    // "?": there is none
    bool find(const std::string& name, Kind& kind) const;   // the name, or its number
    const Levels& levelsOf(Kind kind) const;
    int  rankOf(Kind kind) const;                           // two that are far apart seldom follow each other
    // One that is there already is changed. False: there is no room, or this cannot be a name.
    bool set(const std::string& name, const Levels& levels, Kind& kind);

private:
    struct One { std::string name; Levels levels; };
    std::vector<One> m_kinds;
};
const Kinds& ownKinds();                // the engine's alone
inline const char* nameOf(Kind kind) { return ownKinds().nameOf(kind); }
inline bool kindOf(const std::string& name, Kind& kind) { return ownKinds().find(name, kind); }

// How likely each kind is on a map, and how long it stays.
struct Climate
{
    std::string name;
    float weight[kMostKinds];
    float holdLow, holdHigh;            // seconds
    float wind;                         // a factor
    float from;                         // of Levels; below 0: drawn from the seed. In the mode Fixed it is that, in Dynamic around it

    Climate();
    bool known() const;                 // one that has nothing to offer keeps the weather of the map
};

const int kTicksPerSecond = 10;

// How long a change takes, in seconds. This: as long as usual, one to three minutes or what setChangeTime says. 0: it is there at once, and the
// ground is wet, white or dry as after a while of it.
const float kUsual = -1.0f;

// Everything that a client needs. A server tells it whole: who joins in a storm is in the storm.
struct State
{
    bool     on;                        // false: the map's own weather, and nothing here is used
    bool     limited;                   // light rain and light snow only: somebody here cannot see any of it
    Kind     kind, last;                // where it is going, or where it is; and where it comes from
    uint16_t orders;                    // changes with each step that did not come by itself
    uint32_t seed;
    uint32_t clock;                     // ticks since the map began
    uint32_t began, lasts;              // the change under way, in ticks of `clock`
    Levels   before, after;
    float    wet, cover, limit;         // the ground; how far `limited` has come
    float    wetBefore, coverBefore;    // the ground when the change began

    State();
    bool operator==(const State& other) const;
};

// Of a fixed size. unpack takes nothing that it would not have written: it comes from the network.
// The kinds travel by name, for a client whose files say something else: one that it does not have is kNoKind there.
const Kind kNoKind = -1;
std::vector<unsigned char> pack(const State& state, const Kinds& kinds);
bool unpack(const unsigned char* data, size_t size, const Kinds& kinds, State& state);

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
    // Those of the map that comes: before it begins.
    void setKinds(const Kinds& kinds) { m_kinds = kinds; }
    const Kinds& kinds() const { return m_kinds; }

    // --- the server ---
    // A map begins: no change to be seen, the weather is there.
    void begin(Mode mode, Kind fixed, const Climate& climate, uint32_t seed);
    // While it is played; `seconds`: or kUsual.
    void setMode(Mode mode, Kind fixed, float seconds);
    void call(Kind kind, float seconds);
    void release(float seconds);        // the order ends: back to what the mode says
    // Its kinds have changed (setKinds, setClimate): the same weather by its new values, `now` in the new ones. The wind keeps its way.
    void again(Mode mode, Kind fixed, Kind now, float seconds);
    void setLimited(bool limited);
    void setClimate(const Climate& climate) { m_climate = climate; }    // before setMode
    void setChangeTime(float seconds) { m_changeTime = seconds; }   // what kUsual is; 0: drawn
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
    Levels levels() const { return levelsAt(0.0f, 0.0f); }          // at now(), under the limit, in the middle of the map
    // A change comes over the horizon where the wind comes from and leaves on the other side. The place is in halves of the map from
    // its middle, and may be far outside: the clouds that one sees there.
    Levels levelsAt(float x, float z) const;
    float  wet() const { return m_state.wet; }
    float  cover() const { return m_state.cover; }
    float  change() const;                                          // 0 to 1; 1: nothing is changing
    float  changeAt(float x, float z) const;                        // the same in this place
    // What of the rain or the snow of this change has come here, 0 to 1 of what the middle has: the ground is not wet before it.
    float  fallenAt(float x, float z) const;
    // The sand of a storm comes as a wall, with clear air before it. How much of the change has come to a place: x * alongX +
    // z * alongZ + come, kept between 0 and 1. And what is lost there in a metre (sandIn) before it has come, and after.
    struct Wall { float alongX, alongZ, come, before, after; };
    Wall   wall() const;
    // `up`: metres above the ground around; `high`: above the highest ground of the map.
    struct Place { float x, z, up, high; };
    // How much mist, sand and cloud is on the way between two places, as mistOver.
    float  mistBetween(const Place& from, const Place& to, float metres) const;
    // The clouds over a place. While somebody is here who cannot see any of this, nobody gets into them.
    Layer  layerAt(float x, float z) const;
    // How much of them is below somebody who flies there, 0 to 1; and what the weather is for him: above them the sun shines.
    float  over(const Place& at) const;
    Levels levelsAt(const Place& at) const;
    // With gusts: metres per second and degrees.
    void   windAt(double time, float& speed, float& from) const;
    float  gustAt(double time) const;                               // 0 to 1
    // Those of [begin, end), seconds of the clock.
    void   strikes(double begin, double end, std::vector<Strike>& found) const;

private:
    void  tick();
    void  changeTo(Kind kind, float seconds) { changeTo(kind, goalOf(kind), seconds); }
    void  changeTo(Kind kind, const Levels& goal, float seconds);
    void  drawNext(bool soon);
    Kind  draw(Kind now);
    float drawn(float low, float high);
    float changeTime(float seconds);
    void  settle();                     // the weather that comes is there, with the ground of it
    Levels levelsWith(float progress, float x, float z) const;
    Levels goalOf(Kind kind);

    Kinds    m_kinds;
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
