// [CHOSEN, not recovered] docs/camera-shake.md. The contract is in the header.
#include "ShakeRules.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace dice {
namespace hfe {
namespace feel {

namespace {

const float kTurn = 6.2831853f;

float within(float value, float least, float most) { return value < least ? least : value > most ? most : value; }

bool numbers(const Words& words, std::size_t count, float least, float most, float* out, std::string& complaint)
{
    if (words.size() != count)
        return complaint = count == 1 ? "it takes one number" : "it takes " + std::to_string(count) + " numbers", false;
    for (std::size_t i = 0; i < count; ++i)
    {
        char*        end = 0;
        const double value = std::strtod(words[i].c_str(), &end);
        if (words[i].empty() || *end || !std::isfinite(value))
            return complaint = "'" + words[i] + "' is no number", false;
        if (value < least || value > most)
        {
            std::ostringstream text;
            text << words[i] << " is not within " << least << " and " << most;
            return complaint = text.str(), false;
        }
        out[i] = static_cast<float>(value);
    }
    return true;
}

bool one(const Words& words, float least, float most, float& value, std::string& complaint)
{
    float read = 0.0f;
    if (!numbers(words, 1, least, most, &read, complaint))
        return false;
    value = read;
    return true;
}

bool rising(const Words& words, float most, float& first, float& second, const char* what, std::string& complaint)
{
    float read[2];
    if (!numbers(words, 2, 0.0f, most, read, complaint))
        return false;
    if (read[0] > read[1])
        return complaint = what, false;
    first = read[0];
    second = read[1];
    return true;
}

bool onOff(const Words& words, bool& value, std::string& complaint)
{
    float read = 0.0f;
    if (!numbers(words, 1, 0.0f, 1.0f, &read, complaint))
        return false;
    value = read != 0.0f;
    return true;
}

const char* const kRadius = "the first radius is the one of all its power, and no greater than the second";

float wave(float t, float frequency, const float* phase)
{
    return (std::sin(kTurn * frequency * t + phase[0]) + 0.6f * std::sin(kTurn * 1.73f * frequency * t + phase[1])
            + 0.4f * std::sin(kTurn * 2.41f * frequency * t + phase[2])) / 1.5f;
}

float bounded(float value) { return kMost * std::tanh(value / kMost); }

} // anonymous namespace

const std::vector<std::string>& Blow::lines()
{
    static const std::vector<std::string> names = { "active", "power", "radius", "time", "axes" };
    return names;
}

bool Blow::says(const std::string& line, const Words& words, std::string& complaint)
{
    if (line == "active")
        return onOff(words, active, complaint);
    if (line == "power")
        return one(words, 0.0f, 100000.0f, power, complaint);
    if (line == "radius")
        return rising(words, 20000.0f, whole, gone, kRadius, complaint);
    if (line == "time")
        return one(words, 0.01f, 10.0f, time, complaint);
    if (line == "axes")
    {
        float read[3];
        if (!numbers(words, 3, 0.0f, 4.0f, read, complaint))
            return false;
        std::copy(read, read + 3, axes);
        return true;
    }
    return complaint = "there is no such line", false;
}

std::string Blow::script() const
{
    std::ostringstream out;
    out << "ObjectTemplate.cameraShake.active " << (active ? 1 : 0) << "\nObjectTemplate.cameraShake.power " << power << "\nObjectTemplate.cameraShake.radius " << whole << ' ' << gone
        << "\nObjectTemplate.cameraShake.time " << time << "\nObjectTemplate.cameraShake.axes " << axes[0] << ' ' << axes[1] << ' ' << axes[2] << '\n';
    return out.str();
}

const std::vector<std::string>& Rumble::lines()
{
    static const std::vector<std::string> names = { "active", "power", "radius", "speed", "frequency" };
    return names;
}

bool Rumble::says(const std::string& line, const Words& words, std::string& complaint)
{
    if (line == "active")
        return onOff(words, active, complaint);
    if (line == "power")
        return one(words, 0.0f, 100000.0f, power, complaint);
    if (line == "radius")
        return rising(words, 20000.0f, whole, gone, kRadius, complaint);
    if (line == "speed")
        return rising(words, 5000.0f, slow, fast, "the first speed is the one from which on it shakes, and no greater than the second", complaint);
    if (line == "frequency")
        return one(words, 0.5f, 30.0f, frequency, complaint);
    return complaint = "there is no such line", false;
}

std::string Rumble::script() const
{
    std::ostringstream out;
    out << "ObjectTemplate.vehicleShake.active " << (active ? 1 : 0) << "\nObjectTemplate.vehicleShake.power " << power << "\nObjectTemplate.vehicleShake.radius " << whole << ' ' << gone
        << "\nObjectTemplate.vehicleShake.speed " << slow << ' ' << fast << "\nObjectTemplate.vehicleShake.frequency " << frequency << '\n';
    return out.str();
}

const std::vector<std::string>& Response::lines()
{
    static const std::vector<std::string> names = { "active", "threshold", "hitThreshold", "explosion", "fire", "vehicle" };
    return names;
}

bool Response::says(const std::string& line, const Words& words, std::string& complaint)
{
    if (line == "active")
        return onOff(words, active, complaint);
    if (line == "threshold")
        return one(words, 0.0f, 100000.0f, threshold, complaint);
    if (line == "hitThreshold")
        return one(words, 0.0f, 100000.0f, hitThreshold, complaint);
    if (line == "explosion")
        return one(words, 0.0f, 100.0f, explosion, complaint);
    if (line == "fire")
        return one(words, 0.0f, 100.0f, fire, complaint);
    if (line == "vehicle")
        return one(words, 0.0f, 100.0f, vehicle, complaint);
    return complaint = "there is no such line", false;
}

std::string Response::script() const
{
    std::ostringstream out;
    out << "ObjectTemplate.cameraResponse.active " << (active ? 1 : 0) << "\nObjectTemplate.cameraResponse.threshold " << threshold << "\nObjectTemplate.cameraResponse.hitThreshold " << hitThreshold
        << "\nObjectTemplate.cameraResponse.explosion " << explosion << "\nObjectTemplate.cameraResponse.fire " << fire << "\nObjectTemplate.cameraResponse.vehicle " << vehicle << '\n';
    return out.str();
}

Response usual(bool open)
{
    Response who;
    if (!open)
        who.explosion = who.fire = who.vehicle = 0.2f;         // explosion-camshake-insidevehicle-mod of the original
    return who;
}

float part(float distance, float whole, float gone)
{
    if (!(distance > whole))
        return 1.0f;
    return distance < gone ? within(1.0f - (distance - whole) / (gone - whole), 0.0f, 1.0f) : 0.0f;
}

float arrives(float power, const Response& who, Source source, bool hit)
{
    const float left = power - (hit ? who.hitThreshold : who.threshold);
    return left > 0.0f ? left * (source == OfBlast ? who.explosion : source == OfShot ? who.fire : who.vehicle) : 0.0f;
}

float degrees(float felt) { return felt > 0.0f ? bounded(kPerPower * felt) : 0.0f; }

float Shaker::chance()
{
    m_seed = m_seed * 1664525u + 1013904223u;
    return static_cast<float>(m_seed >> 8) / 16777216.0f;
}

void Shaker::add(float degrees, float time, const float axes[3], const float from[2], float later)
{
    if (!(degrees > 0.0f) || !(degrees < 1000.0f) || !(time > 0.0f) || !(later >= 0.0f) || !(later < 60.0f))
        return;
    One blow;
    blow.degrees = degrees;
    blow.time = time;
    std::copy(axes, axes + 3, blow.axes);
    std::copy(from, from + 2, blow.from);
    blow.at = -later;
    for (float& phase : blow.phase)
        phase = kTurn * chance();
    if (m_blows.size() >= 24)               // a barrage: the weakest one makes room
    {
        const std::vector<One>::iterator weakest = std::min_element(m_blows.begin(), m_blows.end(), [](const One& a, const One& b) {
            return a.degrees * std::exp(-(std::max)(0.0f, a.at)) < b.degrees * std::exp(-(std::max)(0.0f, b.at));
        });
        *weakest = blow;
        return;
    }
    m_blows.push_back(blow);
}

void Shaker::hum(float degrees, float frequency)
{
    if (!(degrees > m_wanted) || !(frequency > 0.0f))
        return;
    m_wanted = (std::min)(degrees, kMost);
    m_frequency = frequency;
}

void Shaker::step(float seconds)
{
    const float dt = seconds > 0.0f ? seconds : 0.0f;
    float       roll = 0.0f, side = 0.0f, rise = 0.0f;
    for (One& blow : m_blows)
        blow.at += dt;
    m_blows.erase(std::remove_if(m_blows.begin(), m_blows.end(), [](const One& blow) { return blow.at >= blow.time + 3.0f; }), m_blows.end());
    for (const One& blow : m_blows)
    {
        const float t = blow.at;
        if (t <= 0.0f)
            continue;
        // The blow that throws the head away from where it came from, the shaking, what is left of it, and a slow growl.
        const float ends = within((blow.time + 3.0f - t) / 0.3f, 0.0f, 1.0f), comes = within(t / 0.015f, 0.0f, 1.0f);
        const float thrown = comes * std::exp(-t / 0.07f);
        const float shakes = within(t / 0.06f, 0.0f, 1.0f) * (std::pow(within(1.0f - t / blow.time, 0.0f, 1.0f), 1.2f) + 0.22f * std::exp(-t / 0.28f)) * ends;
        const float growl = 0.05f * blow.degrees * within(t / 0.1f, 0.0f, 1.0f) * std::exp(-t / 0.9f) * ends;
        roll += blow.axes[0] * (blow.degrees * (shakes * wave(t, 12.0f, blow.phase) + 0.5f * thrown * blow.from[0]) + growl * wave(t, 3.0f, blow.phase + 3));
        side += blow.axes[1] * blow.degrees * (shakes * wave(t, 11.0f, blow.phase + 6) - 0.6f * thrown * blow.from[0]);
        rise += blow.axes[2] * (blow.degrees * (shakes * wave(t, 13.0f, blow.phase + 1) + thrown * blow.from[1]) + growl * wave(t, 3.5f, blow.phase + 4));
    }
    const float reach = m_wanted > m_hum ? 0.15f : 0.35f;       // seconds: it neither begins nor ends with a jump
    m_hum += (m_wanted - m_hum) * within(dt / reach, 0.0f, 1.0f);
    if (m_wanted == 0.0f && m_hum < 0.0005f)
        m_hum = 0.0f;
    m_wanted = 0.0f;
    if (m_hum > 0.0f)
    {
        static const float phases[9] = { 0.4f, 1.9f, 3.1f, 0.9f, 2.2f, 5.1f, 1.2f, 0.3f, 4.0f };
        m_turns = std::fmod(m_turns + dt * m_frequency, 1000.0f);                   // the sum of three waves comes round with it, near enough
        roll += 0.7f * m_hum * wave(m_turns, 0.9f, phases);
        side += 0.35f * m_hum * wave(m_turns, 1.1f, phases + 3);
        rise += m_hum * wave(m_turns, 1.0f, phases + 6);
    }
    m_angles.roll = bounded(roll);
    m_angles.side = bounded(side);
    m_angles.rise = bounded(rise);
}

void Shaker::clear()
{
    m_blows.clear();
    m_angles = Angles();
    m_hum = m_wanted = 0.0f;
}

void turn(float view[16], const Angles& by)
{
    if (by.roll == 0.0f && by.side == 0.0f && by.rise == 0.0f)
        return;
    const float per = kTurn / 360.0f;
    const auto  pair = [view](int a, int b, float angle) {          // a goes towards b
        const float c = std::cos(angle), s = std::sin(angle);
        for (int i = 0; i < 3; ++i)
        {
            const float x = view[a + i], y = view[b + i];
            view[a + i] = c * x + s * y;
            view[b + i] = c * y - s * x;
        }
    };
    pair(8, 0, by.side * per);
    pair(8, 4, by.rise * per);
    pair(0, 4, by.roll * per);
}

Angles zoomed(Angles angles, float now, float whole)
{
    if (now > 0.0f && whole > now && whole < 3.0f)
    {
        const float less = std::tan(0.5f * now) / std::tan(0.5f * whole);
        angles.side *= less;
        angles.rise *= less;
    }
    return angles;
}

} // namespace feel
} // namespace hfe
} // namespace dice
