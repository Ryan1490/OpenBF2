// [CHOSEN, not recovered] See EffectStore.h.
#include "EffectStore.h"
#include "EffectBook.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace dice {
namespace hfe {
namespace effects {

namespace {

std::string lower(std::string word)
{
    for (std::string::iterator c = word.begin(); c != word.end(); ++c)
        *c = static_cast<char>(std::tolower(static_cast<unsigned char>(*c)));
    return word;
}

float value(const std::vector<std::string>& words, std::size_t i, float otherwise)
{
    double out = otherwise;
    return i < words.size() && number(words[i], out) ? static_cast<float>(out) : otherwise;
}

int among(const std::string& word, const char* const* names, int count)
{
    const std::string wanted = lower(word);
    for (int i = 0; i < count; ++i)
        if (wanted == names[i])
            return i;
    return -1;
}

} // anonymous namespace

bool Store::say(const std::string& thing, unsigned of, const std::string& name, const std::vector<std::string>& words, std::string& complaint)
{
    const Line* const line = effects::line(name);
    if (!line || !line->ours)
    {
        const std::string meant = nearest(name);
        complaint = "there is no such line" + (meant.empty() ? std::string() : "; perhaps " + meant);
        return false;
    }
    if (!(line->of & of))
    {
        complaint = "not for a template of this kind";
        return false;
    }
    if (!fits(*line, words, complaint))
        return false;

    Said& said = m_said[lower(thing)];
    EffectLines& out = said.lines;
    const std::string what = lower(line->name.compare(0, 3, "fx.") == 0 ? line->name.substr(3) : line->name);
    if (what.compare(0, 7, "tracer.") == 0)
    {
        Tracer& tracer = m_tracers[lower(thing)];
        if (what == "tracer.effect") { tracer.said |= Tracer::Effect; tracer.effect = words[0]; }
        else if (what == "tracer.visiblefrom") { tracer.said |= Tracer::From; tracer.visibleFrom = value(words, 0, 0.0f); }
        else if (what == "tracer.burn") { tracer.said |= Tracer::Burn; tracer.burns = value(words, 0, 0.0f); }
        else if (what == "tracer.color")
        {
            std::vector<double> colour;
            numbers(words[0], colour);
            for (std::size_t i = 0; i < 3 && i < colour.size(); ++i) tracer.colour[i] = static_cast<float>(colour[i]);
            tracer.bright = value(words, 1, 1.0f);
            tracer.said |= Tracer::Color;
        }
        else if (what == "tracer.width") { tracer.said |= Tracer::Width; tracer.width = value(words, 0, 7.0f); }
        else if (what == "tracer.length") { tracer.said |= Tracer::Length; tracer.length = value(words, 0, 0.02f); }
        else if (what == "tracer.halo") { tracer.said |= Tracer::Halo; tracer.halo = value(words, 0, 13.0f); tracer.haloBright = value(words, 1, 0.8f); }
        else if (what == "tracer.glow") { tracer.said |= Tracer::Glow; tracer.glow = value(words, 0, 1.0f); tracer.glowSize = value(words, 1, 1.0f); }
        else if (what == "tracer.light") { tracer.said |= Tracer::Light; tracer.light = value(words, 0, 0.0f); tracer.lightBright = value(words, 1, 1.0f); }
        else if (what == "tracer.flicker") { tracer.said |= Tracer::Flicker; tracer.flicker = value(words, 0, 0.15f); }
        else if (what == "tracer.smoke") { tracer.said |= Tracer::Smoke; tracer.smoke = value(words, 0, 0.0f); tracer.smokeCovers = value(words, 1, 0.4f); tracer.smokeWide = value(words, 2, 0.35f); }
        else if (what == "tracer.glance")
        {
            tracer.said |= Tracer::Glance;
            tracer.glances = value(words, 0, 0.0f);
            tracer.glanceAngle = value(words, 1, 20.0f);
            tracer.glanceSpeed = value(words, 2, 0.4f);
            tracer.glanceLasts = value(words, 3, 0.9f);
        }
        else
        {
            tracer.said |= Tracer::Ricochet;
            tracer.chance = value(words, 0, 0.0f);
            tracer.ricochet = words[1];
            tracer.angle = value(words, 2, 20.0f);
        }
    }
    else if (what == "mark")
    {
        const Marked mark = { words[0], value(words, 1, 1.0f) };
        m_marks[lower(thing)] = mark;
    }
    else if (what == "scale")
        m_scales[lower(thing)] = value(words, 0, 1.0f);
    else if (what == "hides")
    {
        std::vector<double> how;
        if (!numbers(words[0], how) || (how.size() != 1 && how.size() != 3) || !(how[0] >= 0.0) || how[0] > 200.0)
        {
            complaint = "0, how many times as much as its particles say, or metres/seconds/seconds";
            return false;
        }
        Hides hides = { how.size() == 3 ? Hides::Ball : how[0] > 0.0 ? Hides::Times : Hides::Never, static_cast<float>(how[0]), static_cast<float>(how[0]), 0.0f, 0.0f };
        if (how.size() == 3)
        {
            hides.thick = static_cast<float>(how[1] > 0.1 ? how[1] : 0.1);
            hides.thins = static_cast<float>(how[2] > 0.1 ? how[2] : 0.1);
        }
        m_hides[lower(thing)] = hides;
    }
    else if (what == "cloud")
    {
        Dust& dust = m_dusts[lower(thing)];
        dust.cubic = value(words, 0, 0.0f);
        std::vector<double> times;
        if (words.size() > 1)
        {
            if (!numbers(words[1], times) || times.size() != 3 || !(times[0] >= 0.0 && times[1] >= 0.0 && times[2] > 0.0) || times[0] + times[1] + times[2] > 120.0)
            {
                complaint = "three times in seconds: until all of it is out, that it stays thick, until it is gone";
                return false;
            }
            dust.grows = static_cast<float>(times[0]);
            dust.thick = static_cast<float>(times[1]);
            dust.thins = static_cast<float>(times[2]);
        }
        dust.heat = value(words, 2, dust.heat);
    }
    else if (what == "cloudcolor")
    {
        Dust& dust = m_dusts[lower(thing)];
        std::vector<double> colour;
        numbers(words[0], colour);
        for (std::size_t i = 0; i < 3 && i < colour.size(); ++i) dust.colour[i] = static_cast<float>(colour[i]);
        dust.ground = value(words, 1, dust.ground);
    }
    else if (what == "heat")
    {
        Habits& habits = m_habits[lower(thing)];
        habits.shots = static_cast<int>(value(words, 0, 25.0f));
        habits.cools = value(words, 1, 8.0f);
    }
    else if (what == "play")
    {
        Habits& habits = m_habits[lower(thing)];
        if (habits.moments.size() >= 8) { complaint = "no more than 8 effects"; return false; }
        Moment moment = { lower(words[0]) == "hot" ? Moment::Hot : Moment::Fire, words[1], words.size() > 2, { 0.0f, 0.0f, 0.0f } };
        std::vector<double> at;
        if (moment.placed && numbers(words[2], at))
            for (std::size_t i = 0; i < 3 && i < at.size(); ++i) moment.at[i] = static_cast<float>(at[i]);
        habits.moments.push_back(moment);
    }
    else
    if (what == "burst")
    {
        if (out.bursts == EffectLines::kBursts) { complaint = "no more than 8 bursts"; return false; }
        out.burst[out.bursts].at = value(words, 0, 0.0f);
        out.burst[out.bursts++].many = static_cast<int>(value(words, 1, 0.0f));
    }
    else if (what == "permetre")
        out.perMetre = value(words, 0, 0.0f);
    else if (what == "shape")
    {
        static const char* const kShapes[] = { "", "cone", "ring", "disc", "line", "camera" };
        static const float kSize[] = { 0.0f, 30.0f, 1.0f, 1.0f, 1.0f, 20.0f };
        out.shape = static_cast<EffectLines::Shape>(among(words[0], kShapes, 6));
        out.size = value(words, 1, kSize[out.shape]);
        out.width = value(words, 2, 0.0f);
    }
    else if (what == "turbulence")
    {
        out.turbulence = value(words, 0, 0.0f);
        out.eddy = value(words, 1, 1.0f);
    }
    else if (what == "vortex")
    {
        out.vortex = value(words, 0, 0.0f);
        out.vortexRadius = value(words, 1, 1.0f);
    }
    else if (what == "hugground")
        out.hugGround = value(words, 0, 0.0f);
    else if (what == "walls")
        out.walls = value(words, 0, 0.0f);
    else if (what == "curve")
    {
        const bool size = lower(words[0]) == "size";
        EffectPoint* const points = size ? out.sizeCurve : out.opacityCurve;
        if (words.size() - 1 > EffectLines::kPoints) { complaint = "no more than nine points"; return false; }
        std::vector<EffectPoint> read;
        for (std::size_t i = 1; i < words.size(); ++i)
        {
            std::vector<double> pair;
            numbers(words[i], pair);
            const EffectPoint point = { static_cast<float>(pair[0]), static_cast<float>(pair[1]) };
            if (point.at < 0.0f || point.at > 1.0f || point.value < 0.0f || (!read.empty() && point.at < read.back().at))
            {
                complaint = "time goes from 0 to 1 and forward, and nothing is below 0: " + words[i];
                return false;
            }
            read.push_back(point);
        }
        std::copy(read.begin(), read.end(), points);
        (size ? out.sizePoints : out.opacityPoints) = static_cast<int>(read.size());
    }
    else if (what == "temperature")
    {
        out.hot[0] = value(words, 0, 0.0f);
        out.hot[1] = value(words, 1, 0.0f);
    }
    else if (what == "fromground")
        out.fromGround = value(words, 0, 0.0f);
    else if (what == "fromray" || what == "beam")
    {
        (what == "beam" ? out.beam : out.fromRay) = value(words, 0, 0.0f);
        if (what == "beam") out.beamWidth = value(words, 1, 0.02f);
        m_carried = true;
    }
    else if (what == "trail")
    {
        said.names.push_back(words[0]);
        out.trail = said.names.back().c_str();
    }
    else if (what == "decor")
        out.decor = value(words, 0, 0.0f) != 0.0f;
    else if (what == "solid")
        out.solid = value(words, 0, 0.0f) != 0.0f;
    else if (what == "groundcolor")
        out.groundColour = value(words, 0, 0.0f);
    else if (what == "softedge")
        out.softEdge = value(words, 0, 0.0f);
    else if (what == "glow" || what == "haze")
        (what == "glow" ? out.glow : out.haze) = value(words, 0, 0.0f);
    else if (what == "reliefmap")
        for (int i = 0; i < 2; ++i)
        {
            said.names.push_back(words[i]);
            out.relief[i] = said.names.back().c_str();
        }
    else if (what == "motionmap")
    {
        said.names.push_back(words[0]);
        out.motionMap = said.names.back().c_str();
        out.motion = value(words, 1, 0.05f);
    }
    else if (what == "count" || what == "rest" || what == "stretch" || what == "lit")
        (what == "count" ? out.count : what == "rest" ? out.rest : what == "stretch" ? out.stretch : out.lit) = value(words, 0, 0.0f);
    else if (what == "when")
    {
        static const char* const kStates[] = { "dry", "wet", "rain", "snow", "day", "night", "water", "air" };
        if (out.whens == EffectLines::kWhens) { complaint = "no more than 4 of these lines"; return false; }
        unsigned any = 0u;
        for (std::size_t i = 0; i < words.size(); ++i) any |= 1u << among(words[i], kStates, 8);
        out.when[out.whens++] = any;
    }
    else if (what == "drive")
    {
        static const char* const kDriven[] = { "count", "size", "opacity", "speed", "life" };
        static const char* const kDrivers[] = { "speed", "height", "wind", "rain", "wet", "engine", "heat", "damage", "ammo" };
        if (out.drives == EffectLines::kDrives) { complaint = "no more than 6 of these lines"; return false; }
        const EffectLines::Drive drive = { static_cast<EffectLines::Driven>(among(words[0], kDriven, 5)), static_cast<EffectLines::Driver>(among(words[1], kDrivers, 9)),
                                           value(words, 2, 0.0f), value(words, 3, 1.0f), value(words, 4, 0.0f), value(words, 5, 1.0f) };
        if (!(drive.to > drive.from)) { complaint = "the second number is to be larger than the first"; return false; }
        out.drive[out.drives++] = drive;
        m_carried = m_carried || drive.by >= EffectLines::ByEngine;
        m_heat = m_heat || drive.by == EffectLines::ByHeat;
    }
    else if (what == "on")
    {
        static const char* const kMoments[] = { "birth", "hit", "death" };
        if (out.chains == EffectLines::kChains) { complaint = "no more than 6 effects that follow"; return false; }
        said.names.push_back(words[1]);
        EffectLines::Chain& chain = out.chain[out.chains++];
        chain.when = static_cast<EffectLines::Moment>(among(words[0], kMoments, 3));
        chain.effect = said.names.back().c_str();
        chain.chance = value(words, 2, 1.0f);
        chain.many = value(words, 3, 12.0f);
    }
    else
    {
        complaint = "this line does nothing yet";
        return false;
    }
    std::string text = line->name;
    for (const std::string& word : words)
        text += " " + word;
    if (!line->adds)
    {
        const std::string head = what == "curve" ? line->name + " " + words[0] : line->name;        // one curve for each thing
        for (std::vector<std::string>::iterator one = said.text.begin(); one != said.text.end(); )
            one = lower(*one).compare(0, head.size() + 1, lower(head) + " ") == 0 ? said.text.erase(one) : one + 1;
    }
    said.text.push_back(text);
    ++m_version;
    return true;
}

void Store::forget(const std::string& thing)
{
    m_scales.erase(lower(thing));
    m_marks.erase(lower(thing));
    m_hides.erase(lower(thing));
    m_dusts.erase(lower(thing));
    m_tracers.erase(lower(thing));
    if (m_habits.erase(lower(thing)))
        ++m_version;
    if (m_said.erase(lower(thing)))
        ++m_version;
}

const Habits* Store::habits(const std::string& weapon) const
{
    const std::map<std::string, Habits>::const_iterator one = m_habits.empty() ? m_habits.end() : m_habits.find(lower(weapon));
    if (one != m_habits.end() && !one->second.moments.empty())
        return &one->second;
    return m_everyBarrel.moments.empty() ? 0 : &m_everyBarrel;
}

void Store::everyBarrel(const std::string& effect, int shots, float cools)
{
    m_everyBarrel = Habits();
    if (effect != "0")
    {
        const Moment moment = { Moment::Hot, effect, false, { 0.0f, 0.0f, 0.0f } };
        m_everyBarrel.moments.push_back(moment);
        m_everyBarrel.shots = shots > 0 ? shots : 25;
        m_everyBarrel.cools = cools > 0.0f ? cools : 8.0f;
    }
    ++m_version;
}

const Marked* Store::mark(const std::string& effect) const
{
    const std::map<std::string, Marked>::const_iterator one = m_marks.empty() ? m_marks.end() : m_marks.find(lower(effect));
    return one == m_marks.end() ? 0 : &one->second;
}

const Hides* Store::hides(const std::string& effect) const
{
    const std::map<std::string, Hides>::const_iterator one = m_hides.empty() ? m_hides.end() : m_hides.find(lower(effect));
    return one == m_hides.end() ? 0 : &one->second;
}

const Dust* Store::dust(const std::string& effect) const
{
    const std::map<std::string, Dust>::const_iterator one = m_dusts.empty() ? m_dusts.end() : m_dusts.find(lower(effect));
    return one == m_dusts.end() || !(one->second.cubic > 0.0f) ? 0 : &one->second;
}

// tracerSizeModifier of 2005 goes on saying which round is a thin one: mods have one for each of their calibres, from a pistol (0.16) to a tank (2). Not as many times as thin, or a pistol would have
// none and a tank a beam. How far it lights the ground and how much of it spills over go along.
void Tracer::sized(float modifier)
{
    const float size = std::min(std::max(std::pow(std::max(modifier, 0.0f), 0.65f), 0.2f), 2.0f);
    width = std::min(width * size, 26.0f + std::max(width - 26.0f, 0.0f));
    light *= size;
    glow = std::min(glow * size, std::max(glow, 2.0f));
}

void Tracer::addFrom(const Tracer& other)
{
    const unsigned more = other.said & ~said;
    if (more & Effect) effect = other.effect;
    if (more & From) visibleFrom = other.visibleFrom;
    if (more & Burn) burns = other.burns;
    if (more & Ricochet) { ricochet = other.ricochet; chance = other.chance; angle = other.angle; }
    if (more & Color) { for (int i = 0; i < 3; ++i) colour[i] = other.colour[i]; bright = other.bright; }
    if (more & Width) width = other.width;
    if (more & Length) length = other.length;
    if (more & Halo) { halo = other.halo; haloBright = other.haloBright; }
    if (more & Glow) { glow = other.glow; glowSize = other.glowSize; }
    if (more & Light) { light = other.light; lightBright = other.lightBright; }
    if (more & Flicker) flicker = other.flicker;
    if (more & Smoke) { smoke = other.smoke; smokeCovers = other.smokeCovers; smokeWide = other.smokeWide; }
    if (more & Glance) { glances = other.glances; glanceAngle = other.glanceAngle; glanceSpeed = other.glanceSpeed; glanceLasts = other.glanceLasts; }
    said |= more;
}

const Tracer* Store::tracer(const std::string& round) const
{
    const std::map<std::string, Tracer>::const_iterator one = m_tracers.empty() ? m_tracers.end() : m_tracers.find(lower(round));
    return one == m_tracers.end() ? 0 : &one->second;
}

float Store::scale(const std::string& effect) const
{
    const std::map<std::string, float>::const_iterator one = m_scales.empty() ? m_scales.end() : m_scales.find(lower(effect));
    return one == m_scales.end() ? 1.0f : one->second;
}

void Store::clear()
{
    m_said.clear();
    m_scales.clear();
    m_habits.clear();
    m_marks.clear();
    m_hides.clear();
    m_dusts.clear();
    m_tracers.clear();
    m_carried = m_heat = m_pairs = false;
    m_everyBarrel = Habits();
    m_instead.clear();
    ++m_version;
}

const EffectLines* Store::lines(const std::string& thing) const
{
    const std::map<std::string, Said>::const_iterator one = m_said.find(lower(thing));
    return one == m_said.end() ? 0 : &one->second.lines;
}

std::string Store::script(const std::string& thing) const
{
    std::string out;
    const std::map<std::string, Said>::const_iterator one = m_said.find(lower(thing));
    if (one != m_said.end())
        for (const std::string& line : one->second.text)
            out += "ObjectTemplate." + line + "\n";
    return out;
}

bool Store::replace(const std::string& old, const std::string& with, bool meshes, std::string& complaint)
{
    const std::string from = lower(old);
    std::string at = lower(with);
    if (at == from)                                     // itself again
    {
        m_instead.erase(from);
        ++m_version;
        return true;
    }
    for (std::size_t steps = 0; steps <= m_instead.size(); ++steps)
    {
        const std::map<std::string, Other>::const_iterator next = m_instead.find(at);
        if (next == m_instead.end())
            break;
        at = lower(next->second.name);
        if (at == from)
        {
            complaint = with + " is replaced by " + old + " already";
            return false;
        }
    }
    const Other other = { with, meshes };
    m_instead[from] = other;
    m_pairs = m_pairs || from.find('+') != std::string::npos;
    ++m_version;
    return true;
}

const std::string* Store::insteadOf(const std::string& effect, bool* meshes) const
{
    const std::string* out = 0;
    std::map<std::string, Other>::const_iterator one = m_instead.empty() ? m_instead.end() : m_instead.find(lower(effect));
    if (meshes)
        *meshes = one != m_instead.end() && one->second.meshes;
    for (std::size_t steps = 0; one != m_instead.end() && steps <= m_instead.size(); ++steps)
    {
        out = &one->second.name;
        one = m_instead.find(lower(*out));
    }
    return out;
}

const std::string* Store::insteadOfBoth(const std::string& round, const std::string& ground, bool* meshes) const
{
    const std::map<std::string, Other>::const_iterator one = m_pairs ? m_instead.find(lower(round) + "+" + lower(ground)) : m_instead.end();
    if (one == m_instead.end())
        return 0;
    if (meshes)
        *meshes = one->second.meshes;
    return &one->second.name;
}

} // namespace effects
} // namespace hfe
} // namespace dice
