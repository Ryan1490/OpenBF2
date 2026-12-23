// [CHOSEN, not recovered] docs/weather.md
#include "Weather.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace dice {
namespace hfe {
namespace weather {

namespace {

struct Own
{
    const char* name;
    float cloud, rain, snow, storm, fog, sand, lightning, wind;
};
const Own kOwn[KindCount] = {
    { "clear",     0.0f,  0.0f,  0.0f,  0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
    { "cloudy",    0.45f, 0.0f,  0.0f,  0.0f, 0.0f, 0.0f, 0.0f, 2.0f },
    { "overcast",  0.85f, 0.0f,  0.0f,  0.0f, 0.0f, 0.0f, 0.0f, 4.0f },
    { "lightRain", 0.8f,  0.35f, 0.0f,  0.0f, 0.0f, 0.0f, 0.0f, 4.0f },
    { "rain",      1.0f,  0.75f, 0.0f,  0.0f, 0.0f, 0.0f, 0.0f, 6.0f },
    { "storm",     1.0f,  1.0f,  0.0f,  1.0f, 0.0f, 0.0f, 3.5f, 12.0f },
    { "lightSnow", 0.75f, 0.0f,  0.35f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f },
    { "snow",      0.95f, 0.0f,  0.75f, 0.0f, 0.0f, 0.0f, 0.0f, 4.0f },
    { "blizzard",  1.0f,  0.0f,  1.0f,  0.0f, 0.0f, 0.0f, 0.0f, 14.0f },
    { "fog",       0.6f,  0.0f,  0.0f,  0.0f, 1.0f, 0.0f, 0.0f, 1.0f },
    { "sandstorm", 0.4f,  0.0f,  0.0f,  0.0f, 0.0f, 1.0f, 0.0f, 16.0f },
};
const char* const kModes[ModeCount] = { "original", "fixed", "dynamic" };

const float kLightest = 0.35f;          // the rain and the snow that a client of the original game may miss
const float kHorizon = 100.0f;          // halves of the map: nothing is seen beyond
const float kSweep = 0.6f;              // of the time that a change takes in one place: between the one horizon and the other
const float kFar = 3.0f;                // halves of the map: half of the way to a horizon, for what follows
const float kWallReach = 1.2f;          // halves of the map: how far from its middle a wall of sand is after a quarter of its time
const float kWallDeep = 0.12f;          // from clear air to all of it
const float kCloudLost = 0.02f;         // of the light in a metre of a closed cover: one sees 150 metres in it
const float kPi = 3.14159265f;
const Kind  kAnything = -1;

uint32_t mixed(uint32_t value)
{
    value ^= value >> 16;
    value *= 0x7FEB352Du;
    value ^= value >> 15;
    value *= 0x846CA68Bu;
    value ^= value >> 16;
    return value;
}

// 0 to 1, always the same for the same three.
float chance(uint32_t seed, uint32_t what, uint32_t number)
{
    return static_cast<float>(mixed(seed ^ mixed(what * 0x9E3779B9u + mixed(number + 0x51ED270Bu))) >> 8) / 16777216.0f;
}

float bounded(float value, float low, float high) { return value < low ? low : value > high ? high : value; }

float eased(float value)
{
    value = bounded(value, 0.0f, 1.0f);
    return value * value * (3.0f - 2.0f * value);
}

float within(float progress, float begin, float end) { return eased((progress - begin) / (end - begin)); }

float between(float a, float b, float share) { return share <= 0.0f ? a : share >= 1.0f ? b : a + (b - a) * share; }

float turned(float degrees)
{
    degrees = std::fmod(degrees, 360.0f);
    return degrees < 0.0f ? degrees + 360.0f : degrees;
}

// The shorter way round.
float towards(float a, float b, float share)
{
    float way = turned(b - a);
    if (way > 180.0f)
        way -= 360.0f;
    return share >= 1.0f ? turned(b) : turned(a + way * share);
}

// The wind gets up and the clouds come before the rain; the rain ends before they go.
float grown(float before, float after, float progress, float riseBegin, float riseEnd, float fallBegin, float fallEnd)
{
    return between(before, after, after >= before ? within(progress, riseBegin, riseEnd) : within(progress, fallBegin, fallEnd));
}

// A colour comes in with its share: where there is none, there is nothing to mix.
void paint(Levels& here, const Levels& a, const Levels& b, float share)
{
    here.mapColor = between(a.mapColor, b.mapColor, share);
    here.brightness = between(a.brightness, b.brightness, share);
    for (int i = 0; i < PaintCount; ++i)
    {
        const float left = a.paints[i].share * (1.0f - share), come = b.paints[i].share * share, all = left + come;
        here.paints[i].share = all;
        for (int k = 0; k < 3 && all > 0.0f; ++k)
            here.paints[i].color[k] = bounded((a.paints[i].color[k] * left + b.paints[i].color[k] * come) / all, 0.0f, 1.0f);
    }
}

// Colours travel as bytes, and a server has them as its clients do.
float stepped(float value, float steps) { return std::floor(value * steps + 0.5f) / steps; }
Levels travelling(Levels levels)
{
    levels.mapColor = stepped(levels.mapColor, 255.0f);
    levels.brightness = stepped(levels.brightness, 100.0f);
    for (Paint& one : levels.paints)
    {
        one.share = stepped(one.share, 255.0f);
        for (float& part : one.color)
            part = stepped(part, 255.0f);
    }
    return levels;
}

enum { DrawKind = 1, DrawHold, DrawChange, DrawWind, DrawStrike, DrawStrikeX, DrawStrikeZ, DrawStrikeTime, DrawStrikeStrength,
       DrawStrikeInside, DrawGust };

} // namespace

std::string lower(std::string text)
{
    for (char& one : text)
        one = static_cast<char>(std::tolower(static_cast<unsigned char>(one)));
    return text;
}

const char* nameOf(Mode mode) { return mode >= 0 && mode < ModeCount ? kModes[mode] : "?"; }

bool modeOf(const std::string& name, Mode& mode)
{
    const std::string wanted = lower(name);
    for (int i = 0; i < ModeCount; ++i)
        if (wanted == kModes[i] || wanted == std::to_string(i))
        {
            mode = static_cast<Mode>(i);
            return true;
        }
    return false;
}

Levels between(const Levels& a, const Levels& b, float share)
{
    Levels result;
    result.cloud = between(a.cloud, b.cloud, share);
    result.rain = between(a.rain, b.rain, share);
    result.snow = between(a.snow, b.snow, share);
    result.storm = between(a.storm, b.storm, share);
    result.fog = between(a.fog, b.fog, share);
    result.sand = between(a.sand, b.sand, share);
    result.lightning = between(a.lightning, b.lightning, share);
    result.wind = between(a.wind, b.wind, share);
    result.from = towards(a.from, b.from, share);
    paint(result, a, b, share);
    return result;
}

namespace {

// What each of them takes from the light of a metre, wherever one is. Light rain and light snow take next to nothing: a client of the
// original game, which sees none of it, must not see further than the others.
float lostIn(const Levels& levels)
{
    return 0.0027f * levels.rain * levels.rain + 0.0023f * levels.storm + 0.0136f * levels.snow * levels.snow * levels.snow
         + 0.004f * levels.fog * levels.fog;
}

// A twentieth of the contrast is left there.
float sightThrough(float lost) { return lost > 3.0f / 8000.0f ? 3.0f / lost : 0.0f; }

} // namespace

float sightIn(const Levels& levels) { return sightThrough(lostIn(levels)); }

Mist mistIn(const Levels& levels)
{
    const Mist result = { 0.027f * levels.fog * levels.fog, 12.0f };
    return result;
}

Layer layerIn(const Levels& levels, float reach)
{
    const float storm = bounded(levels.storm, 0.0f, 1.0f), closed = bounded(std::max(levels.cloud * 3.0f - 1.7f, storm), 0.0f, 1.0f) * reach;
    const Layer result = { between(1050.0f - 400.0f * storm, 480.0f - 100.0f * storm, closed),
                           between(between(850.0f, 420.0f, closed), 2200.0f, storm), kCloudLost * closed };
    return result;
}

Mist sandIn(const Levels& levels)
{
    const Mist result = { 0.05f * levels.sand * levels.sand, 90.0f };
    return result;
}

// As MistBefore of openbf2_weather.fxh.
float mistOver(const Mist& mist, float from, float to, float metres)
{
    const float a = std::max(-1.0f, from / mist.high), b = std::max(-1.0f, to / mist.high);
    const float mean = std::fabs(b - a) > 0.02f ? (std::exp(-a) - std::exp(-b)) / (b - a) : std::exp(-a);
    return mist.lost * mean * metres;
}

float sightAt(const Levels& levels, float above)
{
    return sightThrough(lostIn(levels) + mistOver(mistIn(levels), above, 0.0f, 1.0f) + mistOver(sandIn(levels), above, 0.0f, 1.0f));
}

// --- the kinds ---

Kinds::Kinds()
{
    m_kinds.reserve(KindCount);
    for (const Own& own : kOwn)
    {
        One one;
        one.name = own.name;
        one.levels.cloud = own.cloud;
        one.levels.rain = own.rain;
        one.levels.snow = own.snow;
        one.levels.storm = own.storm;
        one.levels.fog = own.fog;
        one.levels.sand = own.sand;
        one.levels.lightning = own.lightning;
        one.levels.wind = own.wind;
        m_kinds.push_back(one);
    }
}

const Kinds& ownKinds()
{
    static const Kinds kinds;
    return kinds;
}

const char* Kinds::nameOf(Kind kind) const { return kind >= 0 && kind < size() ? m_kinds[kind].name.c_str() : "?"; }
const Levels& Kinds::levelsOf(Kind kind) const { return m_kinds[kind >= 0 && kind < size() ? kind : Clear].levels; }

bool Kinds::find(const std::string& name, Kind& kind) const
{
    const std::string wanted = lower(name);
    for (int i = 0; i < size(); ++i)
        if (wanted == lower(m_kinds[i].name) || wanted == std::to_string(i))
        {
            kind = i;
            return true;
        }
    return false;
}

int Kinds::rankOf(Kind kind) const
{
    const Levels& levels = levelsOf(kind);
    const float falls = std::max(std::max(levels.rain, levels.snow), std::max(0.5f * levels.fog, levels.sand));
    if (falls > 0.0f)
        return levels.storm > 0.5f || falls > 0.8f ? 5 : falls > 0.5f ? 4 : 3;
    return levels.cloud > 0.6f ? 2 : levels.cloud > 0.0f || levels.wind > 0.0f ? 1 : 0;
}

bool Kinds::set(const std::string& name, const Levels& levels, Kind& kind)
{
    if (name.empty() || !std::isalpha(static_cast<unsigned char>(name[0])))
        return false;
    if (!find(name, kind))
    {
        if (size() >= kMostKinds)
            return false;
        kind = size();
        m_kinds.push_back(One());
        m_kinds.back().name = name;
    }
    m_kinds[kind].levels = levels;
    return true;
}

Climate::Climate() : holdLow(240.0f), holdHigh(600.0f), wind(1.0f), from(-1.0f)
{
    for (float& one : weight)
        one = 0.0f;
}

bool Climate::known() const
{
    for (float one : weight)
        if (one > 0.0f)
            return true;
    return false;
}

// --- the state on the wire ---

State::State()
    : on(false), limited(false), kind(Clear), last(Clear), orders(0), seed(0), clock(0), began(0), lasts(0), wet(0), cover(0), limit(0),
      wetBefore(0), coverBefore(0)
{
}

namespace {

const unsigned char kVersion = 3;
const size_t kPacked = 4 + 2 * 4 + 4 * 4 + 2 * (9 * 4 + 2 + 4 * PaintCount) + 5 * 4;

uint32_t signOf(const std::string& name)            // FNV-1a, without regard to upper and lower case
{
    uint32_t sign = 2166136261u;
    for (char one : lower(name))
        sign = (sign ^ static_cast<unsigned char>(one)) * 16777619u;
    return sign;
}

Kind signedBy(const Kinds& kinds, uint32_t sign)
{
    for (int i = 0; i < kinds.size(); ++i)
        if (signOf(kinds.nameOf(i)) == sign)
            return i;
    return kNoKind;
}

struct Writer
{
    std::vector<unsigned char> bytes;
    void small(unsigned value) { bytes.push_back(static_cast<unsigned char>(value)); }
    void part(float value, float steps) { small(static_cast<unsigned>(value * steps + 0.5f)); }
    void whole(uint32_t value)
    {
        for (int i = 0; i < 4; ++i)
            small((value >> (8 * i)) & 255u);
    }
    void real(float value)
    {
        uint32_t bits;
        std::memcpy(&bits, &value, 4);
        whole(bits);
    }
};

struct Reader
{
    const unsigned char* at;
    unsigned small() { return *at++; }
    uint32_t whole()
    {
        uint32_t value = 0;
        for (int i = 0; i < 4; ++i)
            value |= static_cast<uint32_t>(small()) << (8 * i);
        return value;
    }
    // False: not a number, or out of bounds.
    bool real(float& value, float low, float high)
    {
        const uint32_t bits = whole();
        std::memcpy(&value, &bits, 4);
        return std::isfinite(value) && value >= low && value <= high;
    }
};

void put(Writer& to, const Levels& levels)
{
    to.real(levels.cloud);
    to.real(levels.rain);
    to.real(levels.snow);
    to.real(levels.storm);
    to.real(levels.fog);
    to.real(levels.sand);
    to.real(levels.lightning);
    to.real(levels.wind);
    to.real(levels.from);
    to.part(levels.mapColor, 255.0f);
    to.part(levels.brightness, 100.0f);
    for (const Paint& one : levels.paints)
    {
        to.part(one.share, 255.0f);
        for (float part : one.color)
            to.part(part, 255.0f);
    }
}

bool get(Reader& from, Levels& levels)
{
    bool good = from.real(levels.cloud, 0.0f, 1.0f);
    good &= from.real(levels.rain, 0.0f, 1.0f);
    good &= from.real(levels.snow, 0.0f, 1.0f);
    good &= from.real(levels.storm, 0.0f, 1.0f);
    good &= from.real(levels.fog, 0.0f, 1.0f);
    good &= from.real(levels.sand, 0.0f, 1.0f);
    good &= from.real(levels.lightning, 0.0f, 60.0f);
    good &= from.real(levels.wind, 0.0f, 100.0f);
    good &= from.real(levels.from, 0.0f, 360.0f);
    levels.mapColor = from.small() / 255.0f;
    levels.brightness = from.small() / 100.0f;
    for (Paint& one : levels.paints)
    {
        one.share = from.small() / 255.0f;
        for (float& part : one.color)
            part = from.small() / 255.0f;
    }
    return good && levels.brightness >= kDarkest && levels.brightness <= kBrightest;
}

bool same(const Levels& a, const Levels& b)
{
    return a.cloud == b.cloud && a.rain == b.rain && a.snow == b.snow && a.storm == b.storm && a.fog == b.fog && a.sand == b.sand &&
           a.lightning == b.lightning && a.wind == b.wind && a.from == b.from && a.mapColor == b.mapColor && a.brightness == b.brightness &&
           std::memcmp(a.paints, b.paints, sizeof(a.paints)) == 0;
}

// Of this weather, what a client of the original game may miss.
Levels lightOf(Levels levels)
{
    levels.rain = std::min(levels.rain, kLightest);
    levels.snow = std::min(levels.snow, kLightest);
    levels.cloud = std::min(levels.cloud, 0.8f);
    levels.storm = levels.fog = levels.sand = levels.lightning = 0.0f;
    return levels;
}

// Does one see any more than that, over the map or at the horizons where a change comes in and leaves?
bool isMoreThanLight(const Weather& weather)
{
    const float angle = weather.state().after.from * kPi / 180.0f;
    for (const float along : { -kHorizon, 0.0f, kHorizon })
    {
        const float x = along * std::sin(angle), z = along * std::cos(angle);
        const Levels here = weather.levelsAt(x, z);
        if (!same(here, lightOf(here)) || weather.layerAt(x, z).lost > 0.0f)
            return true;
    }
    return false;
}

} // namespace

bool State::operator==(const State& other) const
{
    return on == other.on && limited == other.limited && kind == other.kind && last == other.last && orders == other.orders &&
           seed == other.seed && clock == other.clock && began == other.began && lasts == other.lasts && same(before, other.before) &&
           same(after, other.after) && wet == other.wet && cover == other.cover && limit == other.limit &&
           wetBefore == other.wetBefore && coverBefore == other.coverBefore;
}

std::vector<unsigned char> pack(const State& state, const Kinds& kinds)
{
    Writer to;
    to.small(kVersion);
    to.small((state.on ? 1u : 0u) | (state.limited ? 2u : 0u));
    to.small(state.orders & 255u);
    to.small(state.orders >> 8);
    to.whole(signOf(kinds.nameOf(state.kind)));
    to.whole(signOf(kinds.nameOf(state.last)));
    to.whole(state.seed);
    to.whole(state.clock);
    to.whole(state.began);
    to.whole(state.lasts);
    put(to, state.before);
    put(to, state.after);
    to.real(state.wet);
    to.real(state.cover);
    to.real(state.limit);
    to.real(state.wetBefore);
    to.real(state.coverBefore);
    return to.bytes;
}

bool unpack(const unsigned char* data, size_t size, const Kinds& kinds, State& state)
{
    if (!data || size != kPacked || data[0] != kVersion)
        return false;
    Reader from = { data + 1 };
    State read;
    const unsigned flags = from.small();
    if (flags > 3)
        return false;
    read.on = (flags & 1) != 0;
    read.limited = (flags & 2) != 0;
    read.orders = static_cast<uint16_t>(from.small());
    read.orders = static_cast<uint16_t>(read.orders | (from.small() << 8));
    read.kind = signedBy(kinds, from.whole());
    read.last = signedBy(kinds, from.whole());
    read.seed = from.whole();
    read.clock = from.whole();
    read.began = from.whole();
    read.lasts = from.whole();
    bool good = get(from, read.before);
    good &= get(from, read.after);
    good &= from.real(read.wet, 0.0f, 1.0f);
    good &= from.real(read.cover, 0.0f, 1.0f);
    good &= from.real(read.limit, 0.0f, 1.0f);
    good &= from.real(read.wetBefore, 0.0f, 1.0f);
    good &= from.real(read.coverBefore, 0.0f, 1.0f);
    if (!good || read.began > read.clock)
        return false;
    state = read;
    return true;
}

// --- the weather ---

Weather::Weather()
    : m_rest(0), m_behind(0), m_directs(false), m_mode(Original), m_fixed(Clear), m_called(false), m_draws(0), m_next(0),
      m_changeTime(0)
{
}

double Weather::now() const { return (m_state.clock + m_rest) / kTicksPerSecond; }

float Weather::drawn(float low, float high) { return low + (high - low) * chance(m_state.seed, DrawHold, ++m_draws); }

float Weather::changeTime(float seconds)
{
    if (seconds == 0.0f)
        return 0.0f;
    if (!(seconds > 0.0f))
        seconds = m_changeTime > 0.0f ? m_changeTime : drawn(60.0f, 180.0f);
    return bounded(seconds, 1.0f, 3600.0f);
}

void Weather::settle()
{
    const Levels& there = m_state.after;
    m_state.before = there;
    m_state.wet = m_state.wetBefore = there.rain > 0.0f ? bounded(0.4f + there.rain, 0.0f, 1.0f) : 0.0f;
    m_state.cover = m_state.coverBefore = there.snow > 0.0f ? bounded(0.3f + 0.7f * there.snow, 0.0f, 1.0f) : 0.0f;
}

Levels Weather::goalOf(Kind kind)
{
    Levels goal = m_kinds.levelsOf(kind);
    goal.wind = std::min(60.0f, goal.wind * m_climate.wind);
    if (kind == Clear)
        goal.from = m_state.after.from;                 // it dies down where it blew from
    else if (m_mode == Fixed && m_climate.from >= 0.0f)
        goal.from = m_climate.from;
    else
    {
        const float base = m_climate.from >= 0.0f ? m_climate.from : 360.0f * chance(m_state.seed, DrawWind, 0);
        goal.from = turned(base + 80.0f * (chance(m_state.seed, DrawWind, ++m_draws) - 0.5f));
        if (m_state.after.wind <= 0.0f && m_state.before.wind <= 0.0f)
            m_state.before.from = m_state.after.from = goal.from;       // there was none that could turn
    }
    return goal;
}

void Weather::begin(Mode mode, Kind fixed, const Climate& climate, uint32_t seed)
{
    const uint16_t orders = static_cast<uint16_t>(m_state.orders + 1);
    const bool limited = m_state.limited;
    m_state = State();
    m_state.seed = seed;
    m_state.orders = orders;
    m_state.limited = limited;
    m_state.limit = limited ? 1.0f : 0.0f;
    m_directs = true;
    m_mode = mode;
    m_fixed = fixed;
    m_climate = climate;
    m_called = false;
    m_rest = m_behind = 0.0;
    m_draws = 0;
    m_next = 0;
    if (mode == Original)
        return;

    const Kind kind = mode == Fixed ? fixed : climate.known() ? draw(kAnything) : Clear;
    m_state.on = mode == Fixed || climate.known();
    m_state.kind = m_state.last = kind;
    m_state.after = travelling(goalOf(kind));
    settle();
    drawNext(false);
}

void Weather::setMode(Mode mode, Kind fixed, float seconds)
{
    m_directs = true;
    m_mode = mode;
    m_fixed = fixed;
    m_called = false;
    release(seconds);
}

void Weather::call(Kind kind, float seconds)
{
    m_directs = true;
    m_called = true;
    changeTo(kind, changeTime(seconds));
    if (seconds == 0.0f)
        settle();
}

void Weather::release(float seconds)
{
    m_called = false;
    if (m_mode == Dynamic && m_climate.known())
    {
        if (m_state.on)
            changeTo(draw(m_state.kind), changeTime(seconds));
        else
        {
            m_state.on = true;
            ++m_state.orders;
        }
        drawNext(true);
    }
    else if (m_mode == Fixed)
        changeTo(m_fixed, changeTime(seconds));
    else if (m_state.on)
        changeTo(Clear, changeTime(seconds));           // tick() turns it off when the last drop is dry
    if (seconds == 0.0f)
        settle();
}

void Weather::again(Mode mode, Kind fixed, Kind now, float seconds)
{
    m_mode = mode;
    m_fixed = fixed;
    if (!m_state.on)
    {
        release(seconds);                               // nothing is there yet: what it goes by may have come only now
        return;
    }
    const float from = m_state.after.from;
    Levels goal = goalOf(now);
    if (m_mode != Fixed || m_climate.from < 0.0f)
        goal.from = from;
    m_state.kind = now;
    changeTo(now, goal, bounded(seconds, 0.1f, 3600.0f));
}

void Weather::setLimited(bool limited)
{
    if (m_state.limited == limited)
        return;
    m_state.limited = limited;
    if (m_state.on)
        ++m_state.orders;                               // tick() has it come
    else
        m_state.limit = limited ? 1.0f : 0.0f;          // the next weather begins with it, or without
}

double Weather::untilNext() const
{
    if (!m_directs || m_called || m_mode != Dynamic || !m_climate.known())
        return -1.0;
    return m_next > m_state.clock ? static_cast<double>(m_next - m_state.clock) / kTicksPerSecond : 0.0;
}

void Weather::changeTo(Kind kind, const Levels& goal, float seconds)
{
    m_state.before = travelling(levelsWith(changeAt(0.0f, 0.0f), 0.0f, 0.0f));      // without the limit, which has its own way
    if (m_state.before.wind <= 0.0f)
        m_state.before.from = goal.from;
    m_state.after = travelling(goal);
    if (goal.snow <= 0.0f && goal.paints[OfSnow].share <= 0.0f)
        m_state.after.paints[OfSnow] = m_state.before.paints[OfSnow];                   // of what still lies on the ground
    m_state.last = m_state.on ? m_state.kind : Clear;
    m_state.kind = kind;
    m_state.wetBefore = m_state.wet;
    m_state.coverBefore = m_state.cover;
    m_state.began = m_state.clock;
    m_state.lasts = static_cast<uint32_t>(seconds * kTicksPerSecond + 0.5f);
    m_state.on = true;
    ++m_state.orders;
}

void Weather::drawNext(bool soon)
{
    const float hold = drawn(m_climate.holdLow, m_climate.holdHigh);
    m_next = m_state.clock + m_state.lasts + static_cast<uint32_t>((soon ? 0.5f : 1.0f) * hold * kTicksPerSecond);
}

// `now` kAnything: whatever the climate has.
Kind Weather::draw(Kind now)
{
    float share[kMostKinds] = {};
    float all = 0.0f;
    for (int i = 0; i < m_kinds.size(); ++i)
    {
        share[i] = i == now ? 0.0f : m_climate.weight[i];
        if (now != kAnything)
        {
            const Levels& here = m_kinds.levelsOf(now);
            const Levels& there = m_kinds.levelsOf(i);
            const int apart = std::abs(m_kinds.rankOf(i) - m_kinds.rankOf(now));
            share[i] *= apart <= 1 ? 1.0f : apart == 2 ? 0.6f : apart == 3 ? 0.25f : 0.08f;
            if ((here.rain > 0.0f && there.snow > 0.0f) || (here.snow > 0.0f && there.rain > 0.0f))
                share[i] *= 0.3f;
        }
        all += share[i];
    }
    if (!(all > 0.0f))
        return now == kAnything ? static_cast<Kind>(Clear) : now;
    float at = all * chance(m_state.seed, DrawKind, ++m_draws);
    int last = 0;
    for (int i = 0; i < m_kinds.size(); ++i)
        if (share[i] > 0.0f)
        {
            last = i;
            if ((at -= share[i]) < 0.0f)
                break;
        }
    return last;
}

void Weather::follow(const State& state)
{
    m_directs = false;
    m_called = false;
    const double apart = static_cast<double>(state.clock) - (m_state.clock + m_rest);
    // The same map, and only the clock is a little off: no jump of the gusts, the wet and the clouds.
    if (m_state.on && state.on && m_state.seed == state.seed && std::fabs(apart) <= 3.0 * kTicksPerSecond)
    {
        m_behind = apart;
        const uint32_t clock = m_state.clock;
        const float wet = m_state.wet, cover = m_state.cover, limit = m_state.limit;
        m_state = state;
        m_state.clock = clock;
        // What has added up is kept unless it has gone another way.
        m_state.wet = std::fabs(wet - state.wet) < 0.05f ? wet : state.wet;
        m_state.cover = std::fabs(cover - state.cover) < 0.05f ? cover : state.cover;
        m_state.limit = std::fabs(limit - state.limit) < 0.1f ? limit : state.limit;
        return;
    }
    m_state = state;
    m_rest = m_behind = 0.0;
}

void Weather::forget()
{
    const float changeTime = m_changeTime;
    const Kinds kinds = m_kinds;
    *this = Weather();
    m_changeTime = changeTime;
    m_kinds = kinds;
}

void Weather::advance(double seconds)
{
    if (!m_state.on || !(seconds > 0.0))
        return;
    double ticks = std::min(seconds, 3600.0) * kTicksPerSecond;
    if (m_behind != 0.0)
    {
        // A tenth faster or slower.
        double made = std::min(std::fabs(m_behind), 0.1 * ticks);
        if (m_behind < 0.0)
            made = -made;
        ticks += made;
        m_behind -= made;
        if (std::fabs(m_behind) < 1e-6)
            m_behind = 0.0;
    }
    m_rest += ticks;
    while (m_rest >= 1.0 && m_state.on)
    {
        m_rest -= 1.0;
        tick();
    }
    if (!m_state.on)
        m_rest = 0.0;
}

void Weather::tick()
{
    ++m_state.clock;
    const float step = 1.0f / kTicksPerSecond;
    // A storm that is there goes away in a minute, and is back in a minute. Where nothing has to go, none gets through meanwhile.
    if (!m_state.limited)
        m_state.limit = std::max(0.0f, m_state.limit - step / 60.0f);
    else if (m_state.limit < 1.0f)
        m_state.limit = isMoreThanLight(*this) ? std::min(1.0f, m_state.limit + step / 60.0f) : 1.0f;

    const Levels here = levels();
    // Rain soaks the ground in half a minute, and it takes minutes to dry; snow needs longer, both ways.
    if (here.rain > 0.0f)
    {
        const float goal = bounded(0.35f + here.rain, 0.0f, 1.0f);
        if (m_state.wet < goal)
            m_state.wet = std::min(goal, m_state.wet + step * here.rain / 30.0f);
        m_state.cover = std::max(0.0f, m_state.cover - step * here.rain / 60.0f);
    }
    else if (m_state.wet > 0.0f)
        m_state.wet = std::max(0.0f, m_state.wet - step * (1.0f + 0.06f * here.wind) / (180.0f + 180.0f * here.cloud));
    if (here.snow > 0.0f)
    {
        const float goal = bounded(0.3f + 0.7f * here.snow, 0.0f, 1.0f);
        if (m_state.cover < goal)
            m_state.cover = std::min(goal, m_state.cover + step * here.snow / 120.0f);
    }
    else if (m_state.cover > 0.0f)
    {
        m_state.cover = std::max(0.0f, m_state.cover - step / (300.0f + 600.0f * here.cloud));
        m_state.wet = std::max(m_state.wet, std::min(0.5f, 2.0f * m_state.cover));      // it melts
    }

    if (m_directs && !m_called && m_mode == Dynamic && m_climate.known() && m_state.clock >= m_next)
    {
        changeTo(draw(m_state.kind), changeTime(kUsual));
        drawNext(false);
    }
    // Everything of ours has gone: the map is itself again, to the last pixel. A server says so to its clients.
    if (m_directs && !m_called && (m_mode == Original || (m_mode == Dynamic && !m_climate.known())) &&
        m_state.kind == Clear && m_state.clock >= m_state.began + m_state.lasts && m_state.wet <= 0.0f && m_state.cover <= 0.0f)
    {
        m_state.on = false;
        ++m_state.orders;
    }
}

float Weather::change() const
{
    if (!m_state.lasts)
        return 1.0f;
    // As numbers with a sign: the clock of a client can be a little behind the order that it was just told.
    return bounded(static_cast<float>((static_cast<double>(m_state.clock) - m_state.began + m_rest) / m_state.lasts), 0.0f, 1.0f);
}

float Weather::changeAt(float x, float z) const
{
    const float angle = m_state.after.from * kPi / 180.0f;
    const float along = x * std::sin(angle) + z * std::cos(angle);
    const float later = 0.5f - 0.5f * along / (std::fabs(along) + kFar);       // 0 at the horizon where it comes in, 1 at the other
    return bounded(change() * (1.0f + kSweep) - kSweep * later, 0.0f, 1.0f);
}

float Weather::fallenAt(float x, float z) const
{
    const float middle = within(changeAt(0.0f, 0.0f), 0.4f, 1.0f);
    return middle > 0.0f ? bounded(within(changeAt(x, z), 0.4f, 1.0f) / middle, 0.0f, 1.0f) : 0.0f;
}

Weather::Wall Weather::wall() const
{
    // It comes over the horizon, crosses the map in half of the time, and leaves over the other horizon.
    const float gone = 1.0f - 2.0f * change();
    const float at = kWallReach * gone / std::max(1.0f - std::fabs(gone), 0.0001f);
    const float angle = m_state.after.from * kPi / 180.0f, left = 1.0f - eased(m_state.limit);
    Levels before = m_state.before, after = m_state.after;
    before.sand *= left;
    after.sand *= left;
    const Wall result = { std::sin(angle) / kWallDeep, std::cos(angle) / kWallDeep, 0.5f - at / kWallDeep, sandIn(before).lost, sandIn(after).lost };
    return result;
}

// As MistBefore of openbf2_weather.fxh.
float Weather::mistBetween(const Place& from, const Place& to, float metres) const
{
    float mist = mistOver(mistIn(levelsAt(from.x, from.z)), from.up, to.up, metres);
    const Layer layer = layerAt(from.x, from.z);
    if (layer.lost > 0.0f && std::max(from.high, to.high) > layer.base)
    {
        const float top = layer.base + layer.deep, rise = to.high - from.high;
        const float part = std::fabs(rise) > 1.0f ? (bounded(to.high, layer.base, top) - bounded(from.high, layer.base, top)) / rise
                                                  : from.high < top ? 1.0f : 0.0f;
        mist += layer.lost * part * metres;
    }
    const Wall front = wall();
    if (front.before <= 0.0f && front.after <= 0.0f)
        return mist;
    // The wall is a plane here: what of the way lies behind it?
    const float a = from.x * front.alongX + from.z * front.alongZ + front.come - 0.5f, b = to.x * front.alongX + to.z * front.alongZ + front.come - 0.5f;
    const float begin = a >= 0.0f ? 0.0f : b > 0.0f ? a / (a - b) : 1.0f, end = b >= 0.0f ? 1.0f : a > 0.0f ? a / (a - b) : 0.0f;
    const auto over = [&](float one, float other) {
        const Mist sand = { 1.0f, sandIn(Levels()).high };
        return other <= one ? 0.0f : mistOver(sand, from.up + (to.up - from.up) * one, from.up + (to.up - from.up) * other, metres * (other - one));
    };
    return mist + front.before * over(0.0f, 1.0f) + (front.after - front.before) * over(begin, end);
}

Levels Weather::levelsWith(float at, float x, float z) const
{
    const Levels& a = m_state.before;
    const Levels& b = m_state.after;
    Levels here;
    here.cloud = grown(a.cloud, b.cloud, at, 0.0f, 0.7f, 0.3f, 1.0f);
    here.rain = grown(a.rain, b.rain, at, 0.4f, 1.0f, 0.0f, 0.6f);
    here.snow = grown(a.snow, b.snow, at, 0.4f, 1.0f, 0.0f, 0.6f);
    here.storm = grown(a.storm, b.storm, at, 0.6f, 1.0f, 0.0f, 0.4f);
    here.fog = grown(a.fog, b.fog, at, 0.2f, 1.0f, 0.0f, 0.8f);
    const Wall front = wall();
    here.sand = std::sqrt(between(a.sand * a.sand, b.sand * b.sand, bounded(x * front.alongX + z * front.alongZ + front.come, 0.0f, 1.0f)));
    here.lightning = grown(a.lightning, b.lightning, at, 0.6f, 1.0f, 0.0f, 0.4f);
    here.wind = grown(a.wind, b.wind, at, 0.0f, 0.6f, 0.2f, 1.0f);
    here.from = towards(a.from, b.from, within(at, 0.0f, 0.6f));
    paint(here, a, b, at);
    return here;
}

Levels Weather::levelsAt(float x, float z) const
{
    if (!m_state.on)
        return Levels();
    Levels here = levelsWith(changeAt(x, z), x, z);
    return m_state.limit > 0.0f ? between(here, lightOf(here), eased(m_state.limit)) : here;
}

Layer Weather::layerAt(float x, float z) const
{
    return layerIn(levelsAt(x, z), 1.0f - eased(m_state.limit));
}

float Weather::over(const Place& at) const
{
    const Layer layer = layerAt(at.x, at.z);
    return bounded((at.high - layer.base) / layer.deep, 0.0f, 1.0f) * bounded(4.0f * layer.lost / kCloudLost, 0.0f, 1.0f);
}

Levels Weather::levelsAt(const Place& at) const
{
    Levels here = levelsAt(at.x, at.z);
    const float below = over(at);
    if (below > 0.0f)
    {
        const float falls = 1.0f - bounded(below * layerAt(at.x, at.z).deep / 100.0f, 0.0f, 1.0f);
        here.rain *= falls;
        here.snow *= falls;
        here.cloud *= 1.0f - below;
        here.storm *= 1.0f - below;
        here.fog *= 1.0f - below;                       // it lies on the ground, and the clouds are closed
        here.sand *= 1.0f - below;
    }
    return here;
}

// Gusts: four slow swings that do not fit each other, and only their upper half.
float Weather::gustAt(double time) const
{
    static const double kSpeed[4] = { 0.11, 0.23, 0.47, 0.83 };
    static const float  kShare[4] = { 0.4f, 0.3f, 0.2f, 0.1f };
    float sum = 0.0f;
    for (int i = 0; i < 4; ++i)
        sum += kShare[i] * static_cast<float>(std::sin(time * kSpeed[i] + 6.2831853 * chance(m_state.seed, DrawGust, i)));
    return eased(0.5f + 0.9f * sum);
}

void Weather::windAt(double time, float& speed, float& from) const
{
    const Levels here = levels();
    speed = here.wind * (0.65f + 0.75f * gustAt(time));
    from = turned(here.from + 14.0f * static_cast<float>(std::sin(time * 0.071 + 6.2831853 * chance(m_state.seed, DrawGust, 7)) *
                                                         std::sin(time * 0.31)));
}

// One draw for each second of the clock.
void Weather::strikes(double begin, double end, std::vector<Strike>& found) const
{
    const float often = levels().lightning / 60.0f;
    if (!m_state.on || often <= 0.0f || !(end > begin) || begin < 0.0)
        return;
    if (end - begin > 10.0)
        begin = end - 10.0;             // somebody has been away: not all of them at once
    for (uint32_t second = static_cast<uint32_t>(begin); second <= static_cast<uint32_t>(end); ++second)
    {
        if (chance(m_state.seed, DrawStrike, second) >= often)
            continue;
        Strike one;
        one.time = second + static_cast<double>(chance(m_state.seed, DrawStrikeTime, second));
        if (one.time < begin || one.time >= end)
            continue;
        // As many on each square metre: the angle and the root of the distance.
        const float angle = 2.0f * kPi * chance(m_state.seed, DrawStrikeX, second);
        const float distance = std::sqrt(chance(m_state.seed, DrawStrikeZ, second));
        one.x = distance * std::cos(angle);
        one.z = distance * std::sin(angle);
        one.strength = 0.4f + 0.6f * chance(m_state.seed, DrawStrikeStrength, second);
        one.inside = chance(m_state.seed, DrawStrikeInside, second) < 0.4f;
        one.number = mixed(m_state.seed ^ (second * 0x9E3779B9u));
        found.push_back(one);
    }
}

} // namespace weather
} // namespace hfe
} // namespace dice
