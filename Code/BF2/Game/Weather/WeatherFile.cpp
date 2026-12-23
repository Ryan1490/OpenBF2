// [CHOSEN, not recovered] docs/weather.md
#include "WeatherFile.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace weather {

const char* const kSounds[] = { "thunder.near", "thunder.middle", "thunder.far", "rain.light", "rain.heavy", "rain.roof", "rain.metal",
                                "wind.light", "wind.strong", "sand", "step.snow", "prone.snow", 0 };
const char* const kTextures[TextureCount + 1] = { "snow", "flake", "drop", "grain", "drops", 0 };
// The first three are what the ground becomes, the others what becomes it.
const char* const kMaterials[] = { "snow", "mud", "puddle", "soft", "hard", "never", 0 };

namespace {

const size_t kMostLoops = 4;            // of one kind; effects too

// The words of a line; one in quotes may have spaces. What follows # is a remark.
std::vector<std::string> wordsOf(const std::string& line)
{
    std::vector<std::string> words;
    for (size_t i = 0; i < line.size();)
    {
        if (std::isspace(static_cast<unsigned char>(line[i])))
        {
            ++i;
            continue;
        }
        if (line[i] == '#')
            break;
        size_t end;
        if (line[i] == '"')
        {
            end = line.find('"', ++i);
            words.push_back(line.substr(i, end == std::string::npos ? end : end - i));
            i = end == std::string::npos ? line.size() : end + 1;
            continue;
        }
        for (end = i; end < line.size() && line[end] != '#' && !std::isspace(static_cast<unsigned char>(line[end]));)
            ++end;
        words.push_back(line.substr(i, end - i));
        i = end;
    }
    return words;
}

bool number(const std::vector<std::string>& words, size_t at, float low, float high, float& value)
{
    if (at >= words.size())
        return false;
    char* end = 0;
    const double read = std::strtod(words[at].c_str(), &end);
    if (end == words[at].c_str() || *end || !std::isfinite(read))
        return false;
    value = static_cast<float>(std::min<double>(high, std::max<double>(low, read)));
    return true;
}

bool known(const char* const* roles, const std::string& role, std::string& all)
{
    all.clear();
    for (; *roles; ++roles)
    {
        if (role == *roles)
            return true;
        all += std::string(all.empty() ? "" : ", ") + *roles;
    }
    return false;
}

// Each of the names with its folder.
std::string placed(const std::string& files, const std::string& folder)
{
    std::string result;
    for (size_t begin = 0; begin <= files.size();)
    {
        const size_t end = std::min(files.find(',', begin), files.size());
        std::string one = files.substr(begin, end - begin);
        std::replace(one.begin(), one.end(), '\\', '/');
        while (!one.empty() && std::isspace(static_cast<unsigned char>(one[0])))
            one.erase(0, 1);
        while (!one.empty() && std::isspace(static_cast<unsigned char>(one[one.size() - 1])))
            one.erase(one.size() - 1);
        if (!one.empty())
            result += (result.empty() ? "" : ",") + (one.find('/') == std::string::npos ? folder + one : one);
        begin = end + 1;
    }
    return result;
}

struct Number
{
    const char* name;
    float Levels::* member;
    float least, most;
};
const Number kNumbers[] = {
    { "cloud", &Levels::cloud, 0.0f, 1.0f }, { "rain", &Levels::rain, 0.0f, 1.0f }, { "snow", &Levels::snow, 0.0f, 1.0f },
    { "storm", &Levels::storm, 0.0f, 1.0f }, { "fog", &Levels::fog, 0.0f, 1.0f }, { "sand", &Levels::sand, 0.0f, 1.0f },
    { "lightning", &Levels::lightning, 0.0f, 60.0f }, { "wind", &Levels::wind, 0.0f, 60.0f },
    { "mapColor", &Levels::mapColor, 0.0f, 1.0f }, { "brightness", &Levels::brightness, kDarkest, kBrightest },
};
struct Color { const char* name; int first, last; };        // of Levels::paints
const Color kColors[] = {
    { "hazeColor", OfHaze, OfHaze }, { "cloudColor", OfClouds, OfClouds }, { "lightColor", OfLight, OfLight }, { "snowColor", OfSnow, OfSnow },
    { "sandColor", OfSand, OfSand },
};

template <class T, size_t N>
const T* named(const T (&all)[N], const std::string& name)
{
    for (const T& one : all)
        if (lower(one.name) == lower(name))
            return &one;
    return 0;
}

std::string shortly(float value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%.3f", value);
    std::string result = text;
    result.erase(result.find_last_not_of('0') + 1);
    if (result[result.size() - 1] == '.')
        result.erase(result.size() - 1);
    return result;
}

} // namespace

const char* const kParts[] = { "cloud", "rain", "snow", "storm", "fog", "sand", "lightning", "wind", "mapColor", "brightness", "hazeColor",
                               "cloudColor", "lightColor", "snowColor", "sandColor", 0 };

bool setPart(Levels& levels, const std::string& part, const std::string& value, std::string& trouble)
{
    if (const Number* const one = named(kNumbers, part))
    {
        if (number(std::vector<std::string>(1, value), 0, one->least, one->most, levels.*(one->member)))
            return true;
        trouble = std::string(one->name) + " <" + shortly(one->least) + " to " + shortly(one->most) + ">";
        return false;
    }
    // `color` is the haze, the clouds and the sand in one.
    static const Color kAll = { "color", OfHaze, OfClouds };
    const bool all = lower(part) == "color";
    const Color* const one = all ? &kAll : named(kColors, part);
    if (!one)
    {
        trouble = "'" + part + "' is not known";
        return false;
    }
    Paint read;
    if (lower(value) != "none")
    {
        std::vector<std::string> numbers(1);
        for (char each : value)
            if (each == '/')
                numbers.push_back(std::string());
            else
                numbers.back() += each;
        bool good = numbers.size() == 3;
        for (int k = 0; k < 3 && good; ++k)
            good = number(numbers, k, 0.0f, 255.0f, read.color[k]);
        if (!good)
        {
            trouble = std::string(one->name) + " <red>/<green>/<blue>, 0 to 1 or 0 to 255, or none";
            return false;
        }
        if (std::max(read.color[0], std::max(read.color[1], read.color[2])) > 1.0f)
            for (float& each : read.color)
                each /= 255.0f;
        read.share = 1.0f;
    }
    for (int i = one->first; i <= one->last; ++i)
        levels.paints[i] = read;
    if (all)
        levels.paints[OfSand] = read;
    return true;
}

std::string partOf(const Levels& levels, const std::string& part)
{
    if (const Number* const one = named(kNumbers, part))
        return shortly(levels.*(one->member));
    const Color* const color = named(kColors, part);
    if (!color)
        return "";
    const Paint& paint = levels.paints[color->first];
    return paint.share <= 0.0f ? std::string("none") : shortly(paint.color[0]) + "/" + shortly(paint.color[1]) + "/" + shortly(paint.color[2]);
}

size_t File::begin(const std::string& name)
{
    size_t at = 0;
    while (at < m_climates.size() && m_climates[at].name != name)
        ++at;
    if (at == m_climates.size())
        m_climates.push_back(Climate());
    m_climates[at] = Climate();
    m_climates[at].name = name;
    return at;
}

void File::read(const std::string& text, Kinds& kinds, const std::string& folder, std::vector<std::string>* complaints,
                const std::string& first)
{
    enum { Nothing, InClimate, InKind } in = first.empty() ? Nothing : InClimate;
    bool waits = !first.empty();        // `first` begins with its first good line: a file that says nothing of it leaves what there is
    size_t climate = 0;                 // in m_climates
    Kind kind = Clear;
    bool loopsSaid = false, effectsSaid = false;        // of this kind, here: the first one takes the place of what it had
    int line = 0;
    for (size_t at = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0; at < text.size();)
    {
        const size_t end = std::min(text.find('\n', at), text.size());
        std::vector<std::string> words = wordsOf(text.substr(at, end - at));
        at = end + 1;
        ++line;
        if (words.empty())
            continue;
        const std::string word = lower(words[0]), second = words.size() > 1 ? lower(words[1]) : std::string();
        std::string trouble, all;
        float one = 0.0f, two = 0.0f;

        if (word == "climate")
        {
            in = Nothing;
            if (second.empty())
                trouble = "a climate needs a name";
            else
            {
                in = InClimate;
                climate = begin(second);
                waits = false;
            }
        }
        else if (word == "kind")
        {
            in = Nothing;
            const bool there = !second.empty() && kinds.find(words[1], kind);
            const Levels levels = there ? kinds.levelsOf(kind) : Levels();
            if (second.empty() || !kinds.set(there ? std::string(kinds.nameOf(kind)) : words[1], levels, kind))
                trouble = second.empty() ? "a kind of weather needs a name"
                                         : "'" + words[1] + "' cannot be added: a name begins with a letter, and there are " +
                                               std::to_string(kMostKinds) + " kinds at most";
            else
                in = InKind;
            loopsSaid = effectsSaid = false;
        }
        else if (word == "map")
        {
            in = Nothing;
            if (words.size() < 3)
                trouble = "map <directory> <climate>";
            else
            {
                Place place;
                place.map = second;
                place.climate = lower(words[2]);
                m_places.push_back(place);
            }
        }
        else if (word == "sound")
        {
            in = Nothing;
            Recording recording;
            const bool none = words.size() > 2 && lower(words[2]) == "none";
            recording.files = words.size() > 2 && !none ? placed(words[2], folder) : std::string();
            if (!known(kSounds, second, all))
                trouble = "sound <what> <files> [volume]; what: " + all;
            else if ((recording.files.empty() && !none) || (words.size() > 3 && !number(words, 3, 0.0f, 4.0f, recording.volume)))
                trouble = "sound " + second + " <file>[,<file>...] [volume], or none";
            else
                m_sounds[second] = recording;
        }
        else if (word == "texture")
        {
            in = Nothing;
            Picture picture;
            picture.file = words.size() > 2 ? placed(words[2], folder) : std::string();
            if (!known(kTextures, second, all))
                trouble = "texture <what> <file>; what: " + all;
            else if (picture.file.empty() || picture.file.find(',') != std::string::npos
                     || (words.size() > 3 && !number(words, 3, 0.25f, 64.0f, picture.metres))
                     || (words.size() > 4 && !number(words, 4, 0.0f, 4.0f, picture.strength)))
                trouble = "texture " + second + " <file>" + (second == "snow" ? " [metres that it covers] [strength]" : "");
            else
                m_textures[second] = picture;
        }
        else if (word == "material")
        {
            in = Nothing;
            if (!known(kMaterials, second, all))
                trouble = "material <what> <name in this mod>; what: " + all;
            else if (words.size() < 3)
                trouble = "material " + second + " <name in this mod>";
            else
                m_materials[second].assign(words.begin() + 2, words.end());
        }
        else if (in == InClimate)
        {
            Climate begun;
            Climate& here = waits ? begun : m_climates[climate];
            Kind named = Clear;
            if (!number(words, 1, -1.0e6f, 1.0e6f, one))
                trouble = "a number is missing";
            else if (word == "hold")
            {
                if (!number(words, 2, -1.0e6f, 1.0e6f, two))
                    two = one;
                here.holdLow = std::min(86400.0f, std::max(10.0f, std::min(one, two) * 60.0f));
                here.holdHigh = std::min(86400.0f, std::max(10.0f, std::max(one, two) * 60.0f));
            }
            else if (word == "wind")
                here.wind = std::min(3.0f, std::max(0.0f, one));
            else if (word == "from")
                here.from = std::fmod(std::fmod(one, 360.0f) + 360.0f, 360.0f);
            else if (!std::isdigit(static_cast<unsigned char>(word[0])) && kinds.find(word, named))
                here.weight[named] = std::min(1000.0f, std::max(0.0f, one));
            else
                trouble = "'" + words[0] + "' is not known";
            if (waits && trouble.empty())
            {
                climate = begin(lower(first));
                m_climates[climate] = begun;
                m_climates[climate].name = lower(first);
                waits = false;
            }
        }
        else if (in == InKind)
        {
            Levels levels = kinds.levelsOf(kind);
            Look& look = m_looks[lower(kinds.nameOf(kind))];
            Kind like = Clear;
            if (word == "like")
            {
                if (second.empty() || !kinds.find(second, like))
                    trouble = "like <a kind that there is already>";
                else
                {
                    levels = kinds.levelsOf(like);
                    if (const Look* const other = like == kind ? 0 : lookOf(kinds, like))
                        look = *other;
                    loopsSaid = effectsSaid = false;
                }
            }
            else if (word == "loop" && second == "none")
            {
                look.loops.clear();
                loopsSaid = true;
            }
            else if (word == "loop")
            {
                Recording recording;
                recording.files = words.size() > 1 ? placed(words[1], folder) : std::string();
                if (recording.files.empty() || (words.size() > 2 && !number(words, 2, 0.0f, 4.0f, recording.volume)))
                    trouble = "loop <file> [volume]";
                else if (loopsSaid && look.loops.size() >= kMostLoops)
                    trouble = "a kind has " + std::to_string(kMostLoops) + " loops at most";
                else
                {
                    if (!loopsSaid)
                        look.loops.clear();
                    loopsSaid = true;
                    look.loops.push_back(recording);
                }
            }
            else if (word == "effect" && second == "none")
            {
                look.effects.clear();
                effectsSaid = true;
            }
            else if (word == "effect")
            {
                Around around;
                around.effect = words.size() > 1 ? words[1] : std::string();
                around.height = 0.0f;
                if (around.effect.empty() || (words.size() > 2 && !number(words, 2, -100.0f, 200.0f, around.height)))
                    trouble = "effect <EffectBundle of this mod> [metres over the camera]";
                else if (effectsSaid && look.effects.size() >= kMostLoops)
                    trouble = "a kind has " + std::to_string(kMostLoops) + " effects at most";
                else
                {
                    if (!effectsSaid)
                        look.effects.clear();
                    effectsSaid = true;
                    look.effects.push_back(around);
                }
            }
            else if (word == "strike")
            {
                if (words.size() < 2)
                    trouble = "strike <EffectBundle of this mod>";
                else
                    look.strike = second == "none" ? std::string() : words[1];
            }
            else
            {
                std::string value = words.size() > 1 ? words[1] : std::string();
                for (size_t i = 2; i < words.size() && i < 4 && named(kNumbers, word) == 0; ++i)
                    value += "/" + words[i];                // a colour with spaces between its numbers
                setPart(levels, words[0], value, trouble);
            }
            kinds.set(kinds.nameOf(kind), levels, kind);
        }
        else
            trouble = "no climate or kind begun";

        if (!trouble.empty() && complaints)
            complaints->push_back("line " + std::to_string(line) + ": " + trouble);
    }
}

bool File::climateNamed(const std::string& name, Climate& climate) const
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

void File::setClimate(const Climate& climate)
{
    const size_t at = begin(climate.name);
    m_climates[at] = climate;
}

bool File::climateOf(const std::string& map, Climate& climate) const
{
    const std::string wanted = lower(map);
    for (size_t i = m_places.size(); i-- > 0;)          // the last word counts
        if (m_places[i].map == wanted)
            return climateNamed(m_places[i].climate, climate);
    return false;
}

const Look* File::lookOf(const Kinds& kinds, Kind kind) const
{
    const std::map<std::string, Look>::const_iterator found = m_looks.find(lower(kinds.nameOf(kind)));
    return found == m_looks.end() ? 0 : &found->second;
}

const Recording* File::sound(const std::string& role) const
{
    const std::map<std::string, Recording>::const_iterator found = m_sounds.find(role);
    return found == m_sounds.end() ? 0 : &found->second;
}

const Picture* File::texture(const std::string& role) const
{
    const std::map<std::string, Picture>::const_iterator found = m_textures.find(role);
    return found == m_textures.end() ? 0 : &found->second;
}

const std::vector<std::string>* File::material(const std::string& role) const
{
    const std::map<std::string, std::vector<std::string> >::const_iterator found = m_materials.find(role);
    return found == m_materials.end() ? 0 : &found->second;
}

} // namespace weather
} // namespace hfe
} // namespace dice
