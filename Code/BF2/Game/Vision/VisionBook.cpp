// [CHOSEN, not recovered] See VisionBook.h.
#include "VisionBook.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace vision {

namespace {

const char* const kNames[kKinds] = { "day", "night", "thermal", "thermalBlack", "fusion" };

std::string small(const std::string& text)
{
    std::string out = text;
    for (char& one : out)
        if (one >= 'A' && one <= 'Z')
            one = static_cast<char>(one + 32);
    return out;
}

bool number(const std::string& word, float& out)
{
    char*        end = 0;
    const double value = std::strtod(word.c_str(), &end);
    if (word.empty() || !end || *end || !(value > -1.0e6 && value < 1.0e6))
        return false;
    out = static_cast<float>(value);
    return true;
}

bool numbers(const std::string& word, float* out, int count)
{
    std::size_t from = 0;
    for (int i = 0; i < count; ++i)
    {
        const std::size_t to = i + 1 < count ? word.find('/', from) : word.size();
        if (to == std::string::npos || !number(word.substr(from, to - from), out[i]))
            return false;
        from = to + 1;
    }
    return true;
}

float within(float value, float least, float most) { return std::max(least, std::min(most, value)); }

struct Rule
{
    const char* line;
    int         least, most;
    const char* wants;
};
const Rule kRules[] = {
    { "vision.add", 1, 2, "day, night, thermal, thermalBlack or fusion, and its key: PIVision1 to PIVision9" },
    { "vision.transition", 1, 2, "cut, fade, iris or blur, and seconds" },
    { "vision.range", 1, 1, "metres, 50 to 5000" },
    { "vision.battery", 1, 2, "seconds of use, and seconds until it is full again" },
    { "vision.throughSmoke", 1, 1, "0 or 1" },
    { "vision.zoomOnly", 1, 1, "0 or 1" },
    { "vision.sound", 1, 1, "the name of a sound" },
    { "heat.body", 1, 1, "0 to 1" },
    { "heat.wreck", 1, 1, "0 to 1" },
    { "heat.engine", 1, 3, "0 to 1, right/up/ahead in metres, and how wide" },
    { "heat.barrel", 1, 3, "0 to 1, right/up/ahead in metres, and how wide" },
    { "heat.time", 2, 2, "seconds until the engine is warm, and until it is cold again" },
    { "infrared.beacon", 1, 3, "right/up/ahead in metres, seconds from one flash to the next, 0 for none, and metres as far as it is seen" },
};

} // anonymous namespace

const char* kindName(Kind kind) { return kNames[kind >= 0 && kind < kKinds ? kind : Day]; }

bool kindNamed(const std::string& name, Kind& kind)
{
    for (int i = 0; i < kKinds; ++i)
        if (small(name) == small(kNames[i]))
            return kind = static_cast<Kind>(i), true;
    return false;
}

const std::vector<std::string>& VisionBook::lines()
{
    static const std::vector<std::string> s_lines = [] {
        std::vector<std::string> all;
        for (const Rule& one : kRules)
            all.push_back(one.line);
        return all;
    }();
    return s_lines;
}

bool VisionBook::says(const std::string& model, const std::string& line, const std::vector<std::string>& words, std::string& complaint)
{
    const Rule* rule = 0;
    for (const Rule& one : kRules)
        if (line == one.line)
            rule = &one;
    if (!rule)
        return complaint = "there is no line " + line, false;
    const auto wrong = [&]() { return complaint = std::string("it wants ") + rule->wants, false; };
    if (static_cast<int>(words.size()) < rule->least || static_cast<int>(words.size()) > rule->most)
        return wrong();
    const std::string name = small(model), what = line.substr(line.find('.') + 1);
    float             first = 0.0f, second = 0.0f;
    if (what == "beacon")
    {
        Beacon beacon;
        if (!numbers(words[0], beacon.place, 3) || (words.size() > 1 && !number(words[1], beacon.every)) || (words.size() > 2 && !number(words[2], beacon.reach)))
            return wrong();
        beacon.every = within(beacon.every, 0.0f, 60.0f);
        beacon.reach = within(beacon.reach, 5.0f, 3000.0f);
        if (m_beacons[name].size() >= 4)
            return complaint = "an object has four beacons at the most", false;
        m_beacons[name].push_back(beacon);
        return true;
    }
    if (line.compare(0, 5, "heat.") == 0)
    {
        if (what == "time")
        {
            if (!number(words[0], first) || !number(words[1], second))
                return wrong();
            m_warm[name].warms = within(first, 0.1f, 3600.0f);
            m_warm[name].cools = within(second, 0.1f, 3600.0f);
            return true;
        }
        if (!number(words[0], first))
            return wrong();
        if (what == "body" || what == "wreck")
        {
            (what == "body" ? m_warm[name].body : m_warm[name].wreck) = within(first, 0.0f, 1.0f);
            return true;
        }
        Spot spot;
        spot.of = what == "engine" ? Spot::Engine : Spot::Barrel;
        spot.heat = within(first, 0.0f, 1.0f);
        spot.radius = what == "engine" ? 1.6f : 0.7f;
        if ((words.size() > 1 && !numbers(words[1], spot.place, 3)) || (words.size() > 2 && !number(words[2], spot.radius)))
            return wrong();
        spot.radius = within(spot.radius, 0.05f, 30.0f);
        if (m_warm[name].spots.size() >= 8)
            return complaint = "an object has eight warm places at the most", false;
        m_warm[name].spots.push_back(spot);
        return true;
    }
    if (what == "add")
    {
        Sense sense;
        if (!kindNamed(words[0], sense.kind))
            return wrong();
        if (words.size() > 1)
        {
            const std::string key = small(words[1]);
            if (key.compare(0, 8, "pivision") != 0 || key.size() != 9 || key[8] < '1' || key[8] > '9')
                return wrong();
            sense.key = key[8] - '0';
        }
        Device& device = m_devices[name];
        for (const Sense& one : device.senses)
            if (one.kind == sense.kind)
                return complaint = std::string("it has ") + kindName(sense.kind) + " already", false;
        device.senses.push_back(sense);
        return true;
    }
    const auto there = m_devices.find(name);
    if (there == m_devices.end())
        return complaint = "ObjectTemplate.vision.add comes first", false;
    Device& device = there->second;
    if (what == "sound")
        return device.sound = words[0], true;
    if (what == "transition")
    {
        const std::string way = small(words[0]);
        if ((way != "cut" && way != "fade" && way != "iris" && way != "blur") || (words.size() > 1 && !number(words[1], second)))
            return wrong();
        device.transition = way;
        device.seconds = way == "cut" ? 0.0f : words.size() > 1 ? within(second, 0.0f, 5.0f) : device.seconds;
        return true;
    }
    if (!number(words[0], first) || (words.size() > 1 && !number(words[1], second)))
        return wrong();
    if (what == "range")
        device.range = within(first, 50.0f, 5000.0f);
    else if (what == "battery")
    {
        device.battery = within(first, 0.0f, 36000.0f);
        device.charge = words.size() > 1 ? within(second, 0.0f, 36000.0f) : device.battery;
    }
    else if (what == "throughSmoke")
        device.throughSmoke = first != 0.0f;
    else
        device.zoomed = first != 0.0f;
    return true;
}

const Device* VisionBook::device(const std::string& model) const
{
    const auto there = m_devices.find(small(model));
    return there == m_devices.end() ? 0 : &there->second;
}

const Warmth* VisionBook::warmth(const std::string& model) const
{
    const auto there = m_warm.find(small(model));
    return there == m_warm.end() ? 0 : &there->second;
}

const std::vector<Beacon>* VisionBook::beacons(const std::string& model) const
{
    const auto there = m_beacons.find(small(model));
    return there == m_beacons.end() ? 0 : &there->second;
}

float flash(const Beacon& beacon, double now, int number)
{
    if (beacon.every <= 0.0f)
        return 1.0f;
    const double on = std::min(0.14, 0.5 * beacon.every), turn = std::fmod(std::fabs(now) + 0.37 * std::abs(number % 97), static_cast<double>(beacon.every));
    return turn < on ? static_cast<float>(std::sin(3.14159265358979 * turn / on)) : 0.0f;
}

void Wheel::moves(float right, float up)
{
    m_x += right;
    m_y += up;
    const float far = std::sqrt(m_x * m_x + m_y * m_y);
    if (far > 1.0f)
    {
        m_x /= far;
        m_y /= far;
    }
}

int Wheel::pointed() const
{
    if (m_count <= 0 || m_x * m_x + m_y * m_y < 0.35f * 0.35f)
        return -1;
    const double whole = 6.28318530717959, angle = std::fmod(std::atan2(static_cast<double>(m_x), static_cast<double>(m_y)) + whole, whole);
    return static_cast<int>(angle * m_count / whole + 0.5) % m_count;
}

int letGo(const Wheel& wheel, double held)
{
    if (!wheel.isOpen())
        return kNextWay;
    // A frame that takes long opens the wheel on what was a short press.
    return wheel.pointed() >= 0 ? wheel.pointed() : held < 0.5 ? kNextWay : kSameWay;
}

bool VisionBook::has(int key) const
{
    for (const auto& one : m_devices)
        for (const Sense& sense : one.second.senses)
            if (sense.key == key)
                return true;
    return false;
}

void Goggles::hold(const std::string& model, const Device* device)
{
    if (model == m_model && m_has == (device != 0))
        return;
    m_model = device ? model : std::string();
    m_has = device != 0;
    m_device = device ? *device : Device();
}

Kind Goggles::chosen() const
{
    const auto        there = m_kept.find(m_model);
    const std::size_t sense = there == m_kept.end() ? 0u : static_cast<std::size_t>(there->second.sense);
    return m_has && sense < m_device.senses.size() ? m_device.senses[sense].kind : Day;
}

bool Goggles::press(int key)
{
    for (std::size_t i = 0; m_has && key > 0 && i < m_device.senses.size(); ++i)
        if (m_device.senses[i].key == key)
        {
            kept().sense = kept().sense == static_cast<int>(i) ? 0 : static_cast<int>(i);
            return true;
        }
    return false;
}

bool Goggles::next()
{
    if (!m_has || m_device.senses.size() < 2)
        return false;
    kept().sense = (kept().sense + 1) % static_cast<int>(m_device.senses.size());
    return true;
}

bool Goggles::choose(int sense)
{
    if (!m_has || sense < 0 || sense >= static_cast<int>(m_device.senses.size()))
        return false;
    kept().sense = sense;
    return true;
}

float Goggles::battery() const
{
    const auto there = m_kept.find(m_model);
    return m_has && m_device.battery > 0.0f && there != m_kept.end() ? static_cast<float>(100.0 * there->second.charge) : 100.0f;
}

void Goggles::step(double seconds, bool usable)
{
    Kind wanted = m_has && (usable || !m_device.zoomed) ? chosen() : Day;
    // All batteries: the one in use runs down, the others fill up.
    for (std::pair<const std::string, Kept>& one : m_kept)
    {
        const bool used = m_has && one.first == m_model && wanted != Day;
        if (used && m_device.battery > 0.0f)
        {
            one.second.charge = std::max(0.0, one.second.charge - seconds / m_device.battery);
            if (one.second.charge <= 0.0)
            {
                one.second.sense = 0;
                wanted = chosen();
            }
        }
        else if (!used)
        {
            const float whole = one.first == m_model && m_has ? m_device.charge : 60.0f;
            one.second.charge = whole > 0.0f ? std::min(1.0, one.second.charge + seconds / whole) : 1.0;
        }
    }
    if (wanted != m_wanted)
    {
        m_wanted = wanted;
        m_shown = 0.0f;
        ++m_changes;
    }
    // The first half goes to dark, the second one comes out of it as another picture: Vision.cpp of the renderer.
    m_shown = m_device.seconds > 0.0f ? std::min(1.0f, m_shown + static_cast<float>(seconds) / m_device.seconds) : 1.0f;
    if (m_shown >= 0.5f)
        m_now = m_wanted;
}

void Goggles::forget() { *this = Goggles(); }

float engineAfter(float now, bool runs, float seconds, const Warmth& warmth)
{
    const float way = runs ? seconds / std::max(0.1f, warmth.warms) : -seconds / std::max(0.1f, warmth.cools);
    return within(now + way, 0.0f, 1.0f);
}

float barrelAfter(float now, int shots, float seconds) { return within((now + 0.045f * static_cast<float>(std::max(0, shots))) * std::exp(-seconds / 14.0f), 0.0f, 1.0f); }

} // namespace vision
} // namespace hfe
} // namespace dice
