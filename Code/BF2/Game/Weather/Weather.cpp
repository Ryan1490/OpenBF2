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

const char* const kKinds[KindCount] = { "clear", "cloudy", "overcast", "lightRain", "rain", "storm", "lightSnow", "snow", "blizzard" };
const char* const kModes[ModeCount] = { "original", "fixed", "dynamic" };

// Two kinds that are far apart seldom follow each other.
const int kRank[KindCount] = { 0, 1, 2, 3, 4, 5, 3, 4, 5 };

const float kLightest = 0.35f;          // the rain and the snow that a client of the original game may miss
const float kPi = 3.14159265f;

std::string lower(std::string text)
{
    for (char& one : text)
        one = static_cast<char>(std::tolower(static_cast<unsigned char>(one)));
    return text;
}

bool named(const char* const* names, int count, const std::string& name, int& found)
{
    const std::string wanted = lower(name);
    for (int i = 0; i < count; ++i)
        if (wanted == lower(names[i]) || wanted == std::to_string(i))
        {
            found = i;
            return true;
        }
    return false;
}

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

enum { DrawKind = 1, DrawHold, DrawChange, DrawWind, DrawStrike, DrawStrikeX, DrawStrikeZ, DrawStrikeTime, DrawStrikeStrength,
       DrawStrikeInside, DrawGust };

} // namespace

const char* nameOf(Kind kind) { return kind >= 0 && kind < KindCount ? kKinds[kind] : "?"; }
const char* nameOf(Mode mode) { return mode >= 0 && mode < ModeCount ? kModes[mode] : "?"; }

bool kindOf(const std::string& name, Kind& kind)
{
    int found = 0;
    if (!named(kKinds, KindCount, name, found))
        return false;
    kind = static_cast<Kind>(found);
    return true;
}

bool modeOf(const std::string& name, Mode& mode)
{
    int found = 0;
    if (!named(kModes, ModeCount, name, found))
        return false;
    mode = static_cast<Mode>(found);
    return true;
}

Levels levelsOf(Kind kind)
{
    static const float kLevels[KindCount][5] =
    {
        // cloud  rain   snow   storm  wind
        { 0.0f,  0.0f,  0.0f,  0.0f,  0.0f },
        { 0.45f, 0.0f,  0.0f,  0.0f,  2.0f },
        { 0.85f, 0.0f,  0.0f,  0.0f,  4.0f },
        { 0.8f,  0.35f, 0.0f,  0.0f,  4.0f },
        { 1.0f,  0.75f, 0.0f,  0.0f,  6.0f },
        { 1.0f,  1.0f,  0.0f,  1.0f, 12.0f },
        { 0.75f, 0.0f,  0.35f, 0.0f,  2.0f },
        { 0.95f, 0.0f,  0.75f, 0.0f,  4.0f },
        { 1.0f,  0.0f,  1.0f,  0.0f, 14.0f },
    };
    Levels levels;
    if (kind >= 0 && kind < KindCount)
    {
        levels.cloud = kLevels[kind][0];
        levels.rain = kLevels[kind][1];
        levels.snow = kLevels[kind][2];
        levels.storm = kLevels[kind][3];
        levels.wind = kLevels[kind][4];
    }
    return levels;
}

// --- climates ---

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

void Climates::read(const std::string& text, std::vector<std::string>* complaints)
{
    std::istringstream lines(text);
    std::string line;
    int number = 0;
    int current = -1;                   // in m_climates
    while (std::getline(lines, line))
    {
        ++number;
        if (number == 1 && line.compare(0, 3, "\xEF\xBB\xBF") == 0)
            line.erase(0, 3);
        const size_t comment = line.find('#');
        if (comment != std::string::npos)
            line.erase(comment);
        std::istringstream words(line);
        std::string word;
        if (!(words >> word))
            continue;
        word = lower(word);

        std::string trouble;
        if (word == "climate")
        {
            std::string name;
            if (words >> name)
            {
                name = lower(name);
                current = -1;
                for (size_t i = 0; i < m_climates.size(); ++i)
                    if (m_climates[i].name == name)
                        current = static_cast<int>(i);
                if (current < 0)
                {
                    m_climates.push_back(Climate());
                    current = static_cast<int>(m_climates.size()) - 1;
                }
                m_climates[current] = Climate();
                m_climates[current].name = name;
            }
            else
                trouble = "a climate needs a name";
        }
        else if (word == "map")
        {
            Place place;
            if (words >> place.map >> place.climate)
            {
                place.map = lower(place.map);
                place.climate = lower(place.climate);
                m_places.push_back(place);
            }
            else
                trouble = "map <directory> <climate>";
        }
        else if (current < 0)
            trouble = "no climate begun";
        else
        {
            Climate& climate = m_climates[current];
            float one = 0.0f, two = 0.0f;
            Kind kind;
            if (!(words >> one) || !std::isfinite(one))
                trouble = "a number is missing";
            else if (word == "hold")
            {
                if (!(words >> two) || !std::isfinite(two))
                    two = one;
                climate.holdLow = bounded(std::min(one, two) * 60.0f, 10.0f, 86400.0f);
                climate.holdHigh = bounded(std::max(one, two) * 60.0f, 10.0f, 86400.0f);
            }
            else if (word == "wind")
                climate.wind = bounded(one, 0.0f, 3.0f);
            else if (word == "from")
                climate.from = turned(one);
            else if (!std::isdigit(static_cast<unsigned char>(word[0])) && kindOf(word, kind))
                climate.weight[kind] = bounded(one, 0.0f, 1000.0f);
            else
                trouble = "'" + word + "' is not known";
        }
        if (!trouble.empty() && complaints)
            complaints->push_back("line " + std::to_string(number) + ": " + trouble);
    }
}

bool Climates::named(const std::string& name, Climate& climate) const
{
    const std::string wanted = lower(name);
    for (const Climate& one : m_climates)
        if (one.name == wanted)
        {
            climate = one;
            return true;
        }
    return false;
}

bool Climates::of(const std::string& map, Climate& climate) const
{
    const std::string wanted = lower(map);
    for (size_t i = m_places.size(); i-- > 0;)          // the last word counts
        if (m_places[i].map == wanted)
            return named(m_places[i].climate, climate);
    return false;
}

// --- the state on the wire ---

State::State()
    : on(false), limited(false), kind(Clear), orders(0), seed(0), clock(0), began(0), lasts(0), wet(0), cover(0), limit(0)
{
}

namespace {

const unsigned char kVersion = 1;
const size_t kPacked = 4 + 2 + 4 * 4 + 2 * 6 * 4 + 3 * 4;

struct Writer
{
    std::vector<unsigned char> bytes;
    void small(unsigned value) { bytes.push_back(static_cast<unsigned char>(value)); }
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
    to.real(levels.wind);
    to.real(levels.from);
}

bool get(Reader& from, Levels& levels)
{
    bool good = from.real(levels.cloud, 0.0f, 1.0f);
    good &= from.real(levels.rain, 0.0f, 1.0f);
    good &= from.real(levels.snow, 0.0f, 1.0f);
    good &= from.real(levels.storm, 0.0f, 1.0f);
    good &= from.real(levels.wind, 0.0f, 100.0f);
    good &= from.real(levels.from, 0.0f, 360.0f);
    return good;
}

bool same(const Levels& a, const Levels& b)
{
    return a.cloud == b.cloud && a.rain == b.rain && a.snow == b.snow && a.storm == b.storm && a.wind == b.wind && a.from == b.from;
}

} // namespace

bool State::operator==(const State& other) const
{
    return on == other.on && limited == other.limited && kind == other.kind && orders == other.orders && seed == other.seed &&
           clock == other.clock && began == other.began && lasts == other.lasts && same(before, other.before) &&
           same(after, other.after) && wet == other.wet && cover == other.cover && limit == other.limit;
}

std::vector<unsigned char> pack(const State& state)
{
    Writer to;
    to.small(kVersion);
    to.small((state.on ? 1u : 0u) | (state.limited ? 2u : 0u));
    to.small(static_cast<unsigned>(state.kind));
    to.small(0);
    to.small(state.orders & 255u);
    to.small(state.orders >> 8);
    to.whole(state.seed);
    to.whole(state.clock);
    to.whole(state.began);
    to.whole(state.lasts);
    put(to, state.before);
    put(to, state.after);
    to.real(state.wet);
    to.real(state.cover);
    to.real(state.limit);
    return to.bytes;
}

bool unpack(const unsigned char* data, size_t size, State& state)
{
    if (!data || size != kPacked || data[0] != kVersion)
        return false;
    Reader from = { data + 1 };
    State read;
    const unsigned flags = from.small();
    const unsigned kind = from.small();
    from.small();
    if (flags > 3 || kind >= KindCount)
        return false;
    read.on = (flags & 1) != 0;
    read.limited = (flags & 2) != 0;
    read.kind = static_cast<Kind>(kind);
    read.orders = static_cast<uint16_t>(from.small());
    read.orders = static_cast<uint16_t>(read.orders | (from.small() << 8));
    read.seed = from.whole();
    read.clock = from.whole();
    read.began = from.whole();
    read.lasts = from.whole();
    bool good = get(from, read.before);
    good &= get(from, read.after);
    good &= from.real(read.wet, 0.0f, 1.0f);
    good &= from.real(read.cover, 0.0f, 1.0f);
    good &= from.real(read.limit, 0.0f, 1.0f);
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
    if (seconds <= 0.0f)
        seconds = m_changeTime;
    if (!(seconds > 0.0f))
        seconds = drawn(60.0f, 180.0f);
    return bounded(seconds, 1.0f, 3600.0f);
}

Levels Weather::goalOf(Kind kind)
{
    Levels goal = levelsOf(kind);
    goal.wind *= m_climate.wind;
    if (kind == Clear)
        goal.from = m_state.after.from;                 // it dies down where it blew from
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
    m_state = State();
    m_state.seed = seed;
    m_state.orders = orders;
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

    const Kind kind = mode == Fixed ? fixed : climate.known() ? draw(KindCount) : Clear;
    m_state.on = mode == Fixed || climate.known();
    m_state.kind = kind;
    m_state.after = goalOf(kind);
    m_state.before = m_state.after;
    m_state.wet = m_state.after.rain > 0.0f ? bounded(0.4f + m_state.after.rain, 0.0f, 1.0f) : 0.0f;
    m_state.cover = m_state.after.snow > 0.0f ? bounded(0.3f + 0.7f * m_state.after.snow, 0.0f, 1.0f) : 0.0f;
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
}

void Weather::setLimited(bool limited)
{
    if (m_state.limited == limited)
        return;
    m_state.limited = limited;
    ++m_state.orders;
}

double Weather::untilNext() const
{
    if (!m_directs || m_called || m_mode != Dynamic || !m_climate.known())
        return -1.0;
    return m_next > m_state.clock ? static_cast<double>(m_next - m_state.clock) / kTicksPerSecond : 0.0;
}

void Weather::changeTo(Kind kind, float seconds)
{
    const Levels here = levelsAt(m_state.clock);        // without the limit, which has its own way
    Levels goal = goalOf(kind);
    m_state.before = here;
    if (here.wind <= 0.0f)
        m_state.before.from = goal.from;
    m_state.after = goal;
    m_state.kind = kind;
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

// `now` KindCount: anything the climate has.
Kind Weather::draw(Kind now)
{
    float share[KindCount];
    float all = 0.0f;
    for (int i = 0; i < KindCount; ++i)
    {
        share[i] = i == now ? 0.0f : m_climate.weight[i];
        if (now != KindCount)
        {
            const int apart = std::abs(kRank[i] - kRank[now]);
            share[i] *= apart <= 1 ? 1.0f : apart == 2 ? 0.6f : apart == 3 ? 0.25f : 0.08f;
            if ((levelsOf(now).rain > 0.0f && levelsOf(static_cast<Kind>(i)).snow > 0.0f) ||
                (levelsOf(now).snow > 0.0f && levelsOf(static_cast<Kind>(i)).rain > 0.0f))
                share[i] *= 0.3f;
        }
        all += share[i];
    }
    if (!(all > 0.0f))
        return now == KindCount ? Clear : now;
    float at = all * chance(m_state.seed, DrawKind, ++m_draws);
    int last = 0;
    for (int i = 0; i < KindCount; ++i)
        if (share[i] > 0.0f)
        {
            last = i;
            if ((at -= share[i]) < 0.0f)
                break;
        }
    return static_cast<Kind>(last);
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
    *this = Weather();
    m_changeTime = changeTime;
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
    const float limit = m_state.limited ? 1.0f : 0.0f;
    if (m_state.limit != limit)
        m_state.limit = bounded(m_state.limit + (m_state.limited ? step : -step) / 60.0f, 0.0f, 1.0f);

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
        changeTo(draw(m_state.kind), changeTime(0.0f));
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

float Weather::front() const
{
    const float progress = change();
    return m_state.after.cloud >= m_state.before.cloud ? within(progress, 0.0f, 0.7f) : within(progress, 0.3f, 1.0f);
}

Levels Weather::levelsAt(double clock) const
{
    const Levels& a = m_state.before;
    const Levels& b = m_state.after;
    const float at = m_state.lasts ? bounded(static_cast<float>((clock - m_state.began) / m_state.lasts), 0.0f, 1.0f) : 1.0f;
    Levels here;
    here.cloud = grown(a.cloud, b.cloud, at, 0.0f, 0.7f, 0.3f, 1.0f);
    here.rain = grown(a.rain, b.rain, at, 0.4f, 1.0f, 0.0f, 0.6f);
    here.snow = grown(a.snow, b.snow, at, 0.4f, 1.0f, 0.0f, 0.6f);
    here.storm = grown(a.storm, b.storm, at, 0.6f, 1.0f, 0.0f, 0.4f);
    here.wind = grown(a.wind, b.wind, at, 0.0f, 0.6f, 0.2f, 1.0f);
    here.from = towards(a.from, b.from, within(at, 0.0f, 0.6f));
    return here;
}

Levels Weather::levels() const
{
    if (!m_state.on)
        return Levels();
    Levels here = levelsAt(m_state.clock + m_rest);
    if (m_state.limit > 0.0f)
    {
        const float share = eased(m_state.limit);
        here.rain = between(here.rain, std::min(here.rain, kLightest), share);
        here.snow = between(here.snow, std::min(here.snow, kLightest), share);
        here.storm = between(here.storm, 0.0f, share);
        here.cloud = between(here.cloud, std::min(here.cloud, 0.8f), share);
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
    const float storm = levels().storm;
    if (!m_state.on || storm <= 0.05f || !(end > begin) || begin < 0.0)
        return;
    if (end - begin > 10.0)
        begin = end - 10.0;             // somebody has been away: not all of them at once
    for (uint32_t second = static_cast<uint32_t>(begin); second <= static_cast<uint32_t>(end); ++second)
    {
        if (chance(m_state.seed, DrawStrike, second) >= 0.17f * storm)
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
