// [CHOSEN, not recovered] docs/stun.md, docs/suppression.md. The contract is in the header.
#include "FeelRules.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace dice {
namespace hfe {
namespace feel {

using namespace said;

namespace {

// From 0 to 1 between two moments, without a corner; the other way round where the first one is the later one.
float eased(float x, float from, float to)
{
    const float y = from == to ? (x >= to ? 1.0f : 0.0f) : within((x - from) / (to - from), 0.0f, 1.0f);
    return y * y * (3.0f - 2.0f * y);
}

const float kDeaf = 0.15f;                  // seconds
const float kFlashAgain = 0.34f;            // seconds from one flash to the next
const float kNothing = 0.25f;               // seconds: less than that is not worth a sound

} // anonymous namespace

// ---- sounds

bool isFile(const std::string& name)
{
    const std::string last = name.size() > 4 ? name.substr(name.size() - 4) : "";
    return last == ".wav" || last == ".ogg" || last == ".WAV" || last == ".OGG";
}

bool Layers::says(const Words& words, std::string& complaint)
{
    if (words.size() != 1 || words[0].empty())
        return complaint = "it takes the name of one Sound template or of a file, or none", false;
    if (words[0] == "none")
    {
        names.clear();
        silent = true;
        return true;
    }
    if (std::find(names.begin(), names.end(), words[0]) != names.end())
        return true;
    if (names.size() >= kLayers)
        return complaint = "no more than " + std::to_string(kLayers) + " sounds lie over each other", false;
    names.push_back(words[0]);
    silent = false;
    return true;
}

std::string Layers::script(const char* object) const
{
    std::string out;
    if (silent)
        out = std::string("ObjectTemplate.") + object + ".sound none\n";
    for (const std::string& name : names)
        out += std::string("ObjectTemplate.") + object + ".sound " + name + "\n";
    return out;
}

// ---- a bomb

const std::vector<std::string>& Stun::lines()
{
    static const std::vector<std::string> names = { "active", "radius", "time", "trail", "blur", "sway", "sprint", "sound", "muffle", "soundSpeed" };
    return names;
}

bool Stun::says(const std::string& line, const Words& words, std::string& complaint)
{
    if (line == "active")
        return onOff(words, active, complaint);
    if (line == "radius")
        return rising(words, 2000.0f, whole, gone, kRadius, complaint);
    if (line == "time")
        return one(words, 0.0f, kLongestStun, time, complaint);
    if (line == "trail")
        return one(words, 0.0f, 2.0f, trail, complaint);
    if (line == "blur")
        return one(words, 0.0f, 100.0f, blur, complaint);
    if (line == "sway")
        return one(words, 0.0f, 10.0f, sway, complaint);
    if (line == "sprint")
        return onOff(words, sprint, complaint);
    if (line == "sound")
        return sounds.says(words, complaint);
    if (line == "muffle")
        return one(words, 0.0f, 100.0f, muffle, complaint);
    if (line == "soundSpeed")
        return one(words, 20.0f, 100.0f, soundSpeed, complaint);
    return complaint = kUnknown, false;
}

std::string Stun::script() const
{
    std::ostringstream out;
    out << "ObjectTemplate.explosionStun.active " << (active ? 1 : 0) << "\nObjectTemplate.explosionStun.radius " << whole << ' ' << gone << "\nObjectTemplate.explosionStun.time " << time
        << "\nObjectTemplate.explosionStun.trail " << trail << "\nObjectTemplate.explosionStun.blur " << blur << "\nObjectTemplate.explosionStun.sway " << sway
        << "\nObjectTemplate.explosionStun.sprint " << (sprint ? 1 : 0) << "\n" << sounds.script("explosionStun") << "ObjectTemplate.explosionStun.muffle " << muffle
        << "\nObjectTemplate.explosionStun.soundSpeed " << soundSpeed << '\n';
    return out.str();
}

// ---- who lies there

const std::vector<std::string>& Down::lines()
{
    static const std::vector<std::string> names = { "active", "sound", "muffle", "far" };
    return names;
}

bool Down::says(const std::string& line, const Words& words, std::string& complaint)
{
    if (line == "active")
        return onOff(words, active, complaint);
    if (line == "sound")
        return sounds.says(words, complaint);
    if (line == "muffle")
        return one(words, 0.0f, 100.0f, muffle, complaint);
    if (line == "far")
    {
        Words first(words.begin(), words.begin() + (words.empty() ? 0 : 1)), last(words.empty() ? words.end() : words.end() - 1, words.end());
        if (words.size() > 2)
            return complaint = "one number or two", false;
        return one(first, 0.0f, 100.0f, away[0], complaint) && one(last, 0.0f, 100.0f, away[1], complaint);
    }
    return complaint = kUnknown, false;
}

void Faint::step(const Down* down, float gone, bool alive, float seconds)
{
    m_dead = alive ? 0.0f : m_dead + seconds;
    if (down && alive)
    {
        m_shut = 0.01f * down->muffle;
        m_away = 0.01f * (down->away[0] + (down->away[1] - down->away[0]) * (std::min)(1.0f, (std::max)(0.0f, gone)));
        m_is = (std::min)(1.0f, m_is + seconds);
    }
    else if (alive || m_dead > 3.0f)
        m_is = (std::max)(0.0f, m_is - seconds / (alive ? 0.4f : 2.5f));
}

std::string Down::script() const
{
    std::ostringstream out;
    out << "ObjectTemplate.downState.active " << (active ? 1 : 0) << '\n' << sounds.script("downState") << "ObjectTemplate.downState.muffle " << muffle << "\nObjectTemplate.downState.far " << away[0] << ' ' << away[1] << '\n';
    return out.str();
}

// ---- who is hit

const std::vector<std::string>& Flinch::lines()
{
    static const std::vector<std::string> names = { "active", "view", "weapon", "time", "fullDamage" };
    return names;
}

bool Flinch::says(const std::string& line, const Words& words, std::string& complaint)
{
    if (line == "active")
        return onOff(words, active, complaint);
    if (line == "view")
        return one(words, 0.0f, 20.0f, view, complaint);
    if (line == "weapon")
        return one(words, 0.0f, 50.0f, weapon, complaint);
    if (line == "time")
    {
        float read[2];
        if (!numbers(words, 2, 0.01f, 3.0f, read, complaint))
            return false;
        comes = read[0];
        goes = read[1];
        return true;
    }
    if (line == "fullDamage")
        return one(words, 1.0f, 100.0f, fullDamage, complaint);
    return complaint = kUnknown, false;
}

std::string Flinch::script() const
{
    std::ostringstream out;
    out << "ObjectTemplate.hitReaction.active " << (active ? 1 : 0) << "\nObjectTemplate.hitReaction.view " << view << "\nObjectTemplate.hitReaction.weapon " << weapon
        << "\nObjectTemplate.hitReaction.time " << comes << ' ' << goes << "\nObjectTemplate.hitReaction.fullDamage " << fullDamage << '\n';
    return out.str();
}

// ---- a round, and who it passes

const std::vector<std::string>& Presses::lines()
{
    static const std::vector<std::string> names = { "active", "nearMiss", "explosion", "explosionHold", "nearMissRadius", "impact", "maxLevel" };
    return names;
}

bool Presses::says(const std::string& line, const Words& words, std::string& complaint)
{
    if (line == "active")
        return onOff(words, active, complaint);
    if (line == "nearMiss")
        return one(words, 0.0f, 100000.0f, nearMiss, complaint);
    if (line == "explosion")
        return one(words, 0.0f, 100000.0f, explosion, complaint);
    if (line == "explosionHold")
        return one(words, 0.0f, 60.0f, explosionHold, complaint);
    if (line == "nearMissRadius")
        return one(words, 0.1f, 20.0f, nearMissRadius, complaint);
    if (line == "impact")
        return one(words, 0.0f, 100000.0f, impact, complaint);
    if (line == "maxLevel")
        return one(words, 1.0f, 100.0f, maxLevel, complaint);
    return complaint = kUnknown, false;
}

std::string Presses::script() const
{
    std::ostringstream out;
    out << "ObjectTemplate.suppression.active " << (active ? 1 : 0) << "\nObjectTemplate.suppression.nearMiss " << nearMiss << "\nObjectTemplate.suppression.explosion " << explosion
        << "\nObjectTemplate.suppression.explosionHold " << explosionHold << "\nObjectTemplate.suppression.nearMissRadius " << nearMissRadius << "\nObjectTemplate.suppression.impact " << impact
        << "\nObjectTemplate.suppression.maxLevel " << maxLevel << '\n';
    return out.str();
}

const std::vector<std::string>& Meter::lines()
{
    static const std::vector<std::string> names = { "active", "size", "lockTime", "reductionPerSecond", "sound" };
    return names;
}

bool Meter::says(const std::string& line, const Words& words, std::string& complaint)
{
    if (line == "active")
        return onOff(words, active, complaint);
    if (line == "size")
        return one(words, 1.0f, 100000.0f, size, complaint);
    if (line == "lockTime")
        return one(words, 0.0f, 60.0f, lockTime, complaint);
    if (line == "reductionPerSecond")
        return one(words, 0.0f, 100000.0f, reductionPerSecond, complaint);
    if (line == "sound")
        return sounds.says(words, complaint);
    return complaint = kUnknown, false;
}

std::string Meter::script() const
{
    std::ostringstream out;
    out << "ObjectTemplate.suppressionMeter.active " << (active ? 1 : 0) << "\nObjectTemplate.suppressionMeter.size " << size << "\nObjectTemplate.suppressionMeter.lockTime " << lockTime
        << "\nObjectTemplate.suppressionMeter.reductionPerSecond " << reductionPerSecond << '\n' << sounds.script("suppressionMeter");
    return out.str();
}

// ---- stunned

float stunShare(float distance, const Stun& stun, bool covered)
{
    const float near = part(distance, stun.whole, stun.gone);
    return near * near * (covered ? 0.5f : 1.0f);
}

bool Stunned::add(const Stun& stun, float share)
{
    share = within(share, 0.0f, 1.0f) * (m_hard > 0.0f ? 0.5f : 1.0f);
    float seconds = stun.time * share;
    if (is())
        seconds = (std::min)(seconds, kLongestStun - m_row);
    if (!(seconds >= kNothing))
        return false;
    const float strength = std::sqrt(share);
    if (m_flash >= kFlashAgain)
    {
        m_flash = 0.0f;
        m_flashOf = strength;
    }
    m_runs = runs() && stun.sprint;
    if (seconds <= m_left)                  // what he has already lasts longer
        return true;
    // One more, while he is still dazed: that goes on, and does not begin again.
    m_at = is() ? (std::min)(m_at, 0.3f * seconds) : 0.0f;
    m_whole = m_at + seconds;
    m_left = seconds;
    m_strength = (std::max)(is() ? m_strength : 0.0f, strength);
    m_by = stun;
    return true;
}

void Stunned::step(float seconds)
{
    const float dt = seconds > 0.0f ? seconds : 0.0f;
    m_flash += dt;
    m_hard = (std::max)(0.0f, m_hard - dt);
    if (!is())
        return;
    m_at += dt;
    m_left -= dt;
    m_row += dt;
    if (m_row >= kLongestStun - kNothing)
        m_hard = kHardened;
    if (m_left <= 0.0f)
    {
        m_left = m_row = m_at = m_strength = 0.0f;
        m_runs = true;
    }
}

void Stunned::clear() { *this = Stunned(); }

Senses Stunned::senses() const
{
    Senses now;
    now.flash = 0.9f * m_flashOf * (1.0f - eased(m_flash, 0.05f, 0.4f));
    if (!is())
        return now;
    const float t = m_at / m_whole, deaf = (std::min)(kDeaf, 0.2f * m_whole);
    now.deaf = 1.0f - eased(m_at, deaf, deaf + 0.25f);
    now.dull = m_strength * (1.0f - eased(t, 0.6f, 0.8f));
    now.rings = m_strength * eased(m_at, 0.0f, deaf + 0.35f) * (1.0f - eased(t, 0.6f, 0.93f));
    now.dazed = m_strength * (1.0f - eased(t, 0.6f, 1.0f));
    return now;
}

float keeps(float trail, float seconds) { return trail > 0.001f ? std::exp(-3.0f * (seconds > 0.0f ? seconds : 0.0f) / trail) : 0.0f; }

// ---- hit

void Flinches::add(const Flinch& flinch, float lost, const float from[2])
{
    if (!(lost > 0.0f))
        return;
    m_seed = m_seed * 1664525u + 1013904223u;
    One one;
    one.share = within(lost / flinch.fullDamage, 0.15f, 1.0f);
    one.view = flinch.view;
    one.weapon = flinch.weapon;
    one.comes = flinch.comes;
    one.goes = flinch.goes;
    one.from[0] = from[0];
    one.from[1] = from[1];
    one.turn = m_seed & 0x10000u ? 1.0f : -1.0f;            // from the front the head goes to one side or the other
    one.at = 0.0f;
    if (m_all.size() >= 12)
        m_all.erase(m_all.begin());
    m_all.push_back(one);
}

void Flinches::step(float seconds)
{
    const float dt = seconds > 0.0f ? seconds : 0.0f;
    m_now = Jolt();
    float most = 0.0f, furthest = 0.0f;
    for (One& one : m_all)
        one.at += dt;
    m_all.erase(std::remove_if(m_all.begin(), m_all.end(), [](const One& one) { return one.at >= one.comes + one.goes; }), m_all.end());
    for (const One& one : m_all)
    {
        const float there = one.at < one.comes ? eased(one.at, 0.0f, one.comes) : 1.0f - eased(one.at, one.comes, one.comes + one.goes);
        const float aside = std::fabs(one.from[0]) > 0.35f ? one.from[0] : 0.35f * one.turn;
        const float view = one.view * one.share * there, weapon = one.weapon * one.share * there;
        // Mostly over to the side: what he aims at stays in the middle, and his shots go where he sees them go.
        m_now.view.roll += view * aside;
        m_now.view.rise += 0.22f * view * one.from[1];
        m_now.view.side -= 0.12f * view * one.from[0];
        m_now.across -= 0.6f * weapon * aside;
        m_now.up += 0.75f * weapon;
        m_now.roll += 0.5f * view * aside;
        most = (std::max)(most, 1.6f * one.view);
        furthest = (std::max)(furthest, 1.6f * one.weapon);
    }
    const auto keep = [](float value, float bound) { return within(value, -bound, bound); };
    m_now.view.roll = keep(m_now.view.roll, most);
    m_now.view.rise = keep(m_now.view.rise, 0.3f * most);
    m_now.view.side = keep(m_now.view.side, 0.3f * most);
    m_now.across = keep(m_now.across, furthest);
    m_now.up = keep(m_now.up, furthest);
    m_now.roll = keep(m_now.roll, most);
}

// ---- pressed

float nearMissPart(float distance, float radius) { return part(distance, 0.5f * radius, radius); }

bool passes(const float start[3], const float end[3], const float body[3], float& distance)
{
    const float d[3] = { end[0] - start[0], end[1] - start[1], end[2] - start[2] }, c[3] = { body[0] - start[0], body[1] - start[1], body[2] - start[2] };
    const float length = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    if (!(length > 0.0f))
        return false;
    const float at = (c[0] * d[0] + c[1] * d[1] + c[2] * d[2]) / length;
    if (!(at > 0.0f) || at > 1.0f)
        return false;
    const float o[3] = { at * d[0] - c[0], at * d[1] - c[1], at * d[2] - c[2] };
    distance = std::sqrt(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]);
    return true;
}

double Level::at(double time) const
{
    if (time <= held)
        return value;
    const double left = value - reductionPerSecond * (time - held);
    return left > 0.0 ? left : 0.0;
}

void Level::add(float amount, float most, double hold, double time)
{
    const double now = at(time), top = 0.01 * most * size;
    value = (std::max)(now, (std::min)(now + amount, top));
    held = (std::max)(held, time + hold);
}

float Claims::claim(int shooter, int victim, int pull, float part, float amount, double time)
{
    m_all.erase(std::remove_if(m_all.begin(), m_all.end(), [time](const One& one) { return time - one.time > 3.0; }), m_all.end());
    for (One& one : m_all)
        if (one.shooter == shooter && one.victim == victim && one.pull == pull)
        {
            one.largest = (std::max)(one.largest, amount);
            const float left = (std::max)(0.0f, (std::min)(part, kPellets * one.largest - one.given));
            one.given += left;
            one.time = time;
            return left;
        }
    const One first = { shooter, victim, pull, amount, part, time };
    m_all.push_back(first);
    return part;
}

float botWeight(const Presses& presses) { return within((std::max)(presses.nearMiss, presses.impact) / 2.0f, 0.0f, 3.0f); }

} // namespace feel
} // namespace hfe
} // namespace dice
