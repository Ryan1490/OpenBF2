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

const char* const kSounds[] = { "S_Weather_Thunder_Near", "S_Weather_Thunder_Middle", "S_Weather_Thunder_Far", "S_Weather_Rain_Light",
                                "S_Weather_Rain_Heavy", "S_Weather_Rain_Roof", "S_Weather_Rain_Metal", "S_Weather_Wind_Light",
                                "S_Weather_Wind_Strong", "S_Weather_Sand", "S_Weather_Step_Snow", "S_Weather_Prone_Snow", 0 };
const Word kWords[] = {
    { "addKind", "<name> [<another one that it is like>]" },
    { "loop", "<weather> <sound> [volume], or <weather> none" },
    { "effect", "<weather> <EffectBundle> [metres over the camera], or <weather> none" },
    { "strike", "<weather> <EffectBundle>|none" },
    { "sound", "<S_Weather_...> <file>[,<file>...]|none [volume]" },
    { "snowTexture", "<file.dds>|none" }, { "snowSize", "<metres that its texture covers, 0.25 to 64>" }, { "snowRelief", "<0 smooth, 1 as snow is, up to 4>" },
    { "flakeTexture", "<file.dds>|none" }, { "dropTexture", "<file.dds>|none" }, { "sandTexture", "<file.dds>|none" }, { "wetTexture", "<file.dds>|none" },
    // The first three are what the ground becomes, the others what becomes it.
    { "snowMaterial", "<name in this mod>[,<name>...]" }, { "mudMaterial", "<name in this mod>[,<name>...]" },
    { "puddleMaterial", "<name in this mod>[,<name>...]" }, { "softMaterials", "<name in this mod>[,<name>...]" },
    { "hardMaterials", "<name in this mod>[,<name>...]" }, { "neverMaterials", "<name in this mod>[,<name>...]" },
    { "addClimate", "<name>; its often and hold follow" }, { "mapClimate", "<directory of a map> <climate>" },
    { 0, 0 }
};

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

// Names with commas between them, each without blanks around it.
std::vector<std::string> apart(const std::string& names)
{
    std::vector<std::string> result;
    for (size_t begin = 0; begin <= names.size();)
    {
        const size_t end = std::min(names.find(',', begin), names.size());
        std::string one = names.substr(begin, end - begin);
        while (!one.empty() && std::isspace(static_cast<unsigned char>(one[0])))
            one.erase(0, 1);
        while (!one.empty() && std::isspace(static_cast<unsigned char>(one[one.size() - 1])))
            one.erase(one.size() - 1);
        if (!one.empty())
            result.push_back(one);
        begin = end + 1;
    }
    return result;
}

std::string together(const std::vector<std::string>& names)
{
    std::string all;
    for (const std::string& one : names)
        all += (all.empty() ? "" : ",") + one;
    return all;
}

// The way to one or more files, as the engine writes it.
std::string filesOf(const std::string& names)
{
    std::string files = together(apart(names));
    std::replace(files.begin(), files.end(), '\\', '/');
    return files;
}

const char kOurs[] = "s_weather_";      // what the names of its sounds begin with

const Word* wordCalled(const std::string& name)
{
    for (const Word* one = kWords; one->name; ++one)
        if (lower(one->name) == lower(name))
            return one;
    return 0;
}

const char* const kTextures[TextureCount] = { "snowtexture", "flaketexture", "droptexture", "sandtexture", "wettexture" };
struct Role { const char* word; const char* role; };
const Role kRoles[] = { { "snowmaterial", "snow" }, { "mudmaterial", "mud" }, { "puddlematerial", "puddle" }, { "softmaterials", "soft" },
                        { "hardmaterials", "hard" }, { "nevermaterials", "never" } };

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

std::vector<Line> linesOf(const std::string& text)
{
    std::vector<Line> lines;
    const char* const blank = " \t\r";
    bool aside = false;
    int line = 0;
    for (size_t at = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0; at < text.size();)
    {
        const size_t end = std::min(text.find('\n', at), text.size());
        std::string one = text.substr(at, end - at);
        at = end + 1;
        ++line;
        one.erase(0, one.find_first_not_of(blank));
        one.erase(one.find_last_not_of(blank) + 1);
        const std::string word = lower(one.substr(0, one.find_first_of(blank)));
        if (word == "beginrem" || word == "endrem")
            aside = word == "beginrem";
        else if (!aside && !one.empty() && word != "rem")
            lines.push_back({ line, one });
    }
    return lines;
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

void File::read(const std::string& text, const Kinds& kinds, std::vector<std::string>* complaints)
{
    int begun = -1;                     // in m_climates
    int line = 0;
    for (size_t at = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0; at < text.size();)
    {
        const size_t end = std::min(text.find('\n', at), text.size());
        const std::vector<std::string> words = wordsOf(text.substr(at, end - at));
        at = end + 1;
        ++line;
        if (words.empty())
            continue;
        const std::string word = lower(words[0]), second = words.size() > 1 ? lower(words[1]) : std::string();
        std::string trouble;
        float one = 0.0f, two = 0.0f;

        if (word == "climate")
        {
            begun = second.empty() ? -1 : static_cast<int>(begin(second));
            if (second.empty())
                trouble = "a climate needs a name";
        }
        else if (word == "map")
        {
            begun = -1;
            if (words.size() < 3)
                trouble = "map <directory> <climate>";
            else
                m_places.push_back({ second, lower(words[2]) });
        }
        else if (begun < 0)
            trouble = "no climate begun";
        else if (!number(words, 1, -1.0e6f, 1.0e6f, one))
            trouble = "a number is missing";
        else
        {
            Climate& here = m_climates[begun];
            Kind named = Clear;
            if (word == "hold")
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
        }

        if (!trouble.empty() && complaints)
            complaints->push_back("line " + std::to_string(line) + ": " + trouble);
    }
}

void File::readSounds(const std::string& text)
{
    Recording* one = 0;
    for (const Line& line : linesOf(text))
    {
        const std::vector<std::string> words = wordsOf(line.text);
        const std::string word = words.empty() ? std::string() : lower(words[0]), second = words.size() > 1 ? words[1] : std::string();
        if (word == "sound.addsound")
        {
            one = lower(second).compare(0, sizeof(kOurs) - 1, kOurs) == 0 ? &m_sounds[lower(second)] : 0;
            if (one)
                *one = Recording();
        }
        else if (word.compare(0, 21, "objecttemplate.create") == 0 || word.compare(0, 21, "objecttemplate.active") == 0)
            one = 0;                    // what follows is about something else
        else if (one && word == "objecttemplate.soundfilename")
            one->files = filesOf(second);
        else if (one && word == "objecttemplate.volume")
            number(words, 1, 0.0f, 4.0f, one->volume);
        else if (one && word == "objecttemplate.pitch")
            number(words, 1, 0.1f, 4.0f, one->pitch);
    }
}

bool File::say(const std::string& what, const std::vector<std::string>& words, Kinds& kinds, std::string& trouble)
{
    const Word* const known = wordCalled(what);
    const std::string word = lower(what), first = words.empty() ? std::string() : words[0], second = words.size() > 1 ? words[1] : std::string();
    const bool none = lower(second) == "none";
    Kind kind = Clear, like = Clear;
    float value = 1.0f;
    trouble = known ? "openbf2.weather." + std::string(known->name) + " " + known->takes : "'" + what + "' is not known";
    if (!known || first.empty())
        return false;

    if (word == "addkind")
    {
        if (!second.empty() && !kinds.find(second, like))
            return trouble = "there is no weather '" + second + "'", false;
        const Levels levels = second.empty() ? Levels() : kinds.levelsOf(like);
        const Look* const other = second.empty() ? 0 : lookOf(kinds, like);
        const Look look = other ? *other : Look();
        if (!kinds.set(first, levels, kind))
            return trouble = "'" + first + "' cannot be added: a name begins with a letter, and there are " + std::to_string(kMostKinds) + " kinds at most", false;
        m_looks[lower(kinds.nameOf(kind))] = look;
    }
    else if (word == "loop" || word == "effect" || word == "strike")
    {
        if (!kinds.find(first, kind))
            return trouble = "there is no weather '" + first + "'", false;
        if (second.empty() || (words.size() > 2 && !number(words, 2, word == "loop" ? 0.0f : -100.0f, word == "loop" ? 4.0f : 200.0f, value)))
            return false;
        Look look = lookOf(kinds, kind) ? *lookOf(kinds, kind) : Look();
        if (word == "strike")
            look.strike = none ? std::string() : second;
        else if (word == "loop" && none)
            look.loops.clear();
        else if (word == "effect" && none)
            look.effects.clear();
        else if ((word == "loop" ? look.loops.size() : look.effects.size()) >= kMostLoops)
            return trouble = "a weather has " + std::to_string(kMostLoops) + " of them at most; openbf2.weather." + word + " " + first + " none takes them away", false;
        else if (word == "effect")
            look.effects.push_back({ second, words.size() > 2 ? value : 0.0f });
        else
        {
            Recording recording;
            const Recording* const named = second.find('/') == std::string::npos && second.find('\\') == std::string::npos ? sound(second) : 0;
            if (named)
                recording = *named;
            else
                recording.files = filesOf(second);
            if (recording.files.find('/') == std::string::npos)
                return trouble = "there is no sound " + second + " with a file in Common/Sound/ModGameSounds.con", false;
            recording.volume *= value;
            look.loops.push_back(recording);
        }
        m_looks[lower(kinds.nameOf(kind))] = look;
    }
    else if (word == "sound")
    {
        bool ours = false;
        for (const char* const* one = kSounds; *one; ++one)
            ours = ours || lower(*one) == lower(first);
        if (!ours)
        {
            trouble = "there is no sound " + first + "; one of";
            for (const char* const* one = kSounds; *one; ++one)
                trouble += std::string(" ") + *one;
            return false;
        }
        Recording recording;
        recording.files = none ? std::string() : filesOf(second);
        if ((recording.files.empty() && !none) || (words.size() > 2 && !number(words, 2, 0.0f, 4.0f, recording.volume)))
            return false;
        if (none)
            recording.volume = 0.0f;
        m_sounds[lower(first)] = recording;
    }
    else if (word == "snowsize" || word == "snowrelief")
    {
        const bool size = word == "snowsize";
        if (!number(words, 0, 0.0f, size ? 64.0f : 4.0f, value))
            return false;
        (size ? m_textures[SnowTexture].metres : m_textures[SnowTexture].strength) = size && value > 0.0f ? std::max(0.25f, value) : value;
    }
    else if (word == "addclimate")
    {
        begin(lower(first));
        m_active = lower(first);
    }
    else if (word == "mapclimate")
    {
        if (second.empty())
            return false;
        m_places.push_back({ lower(first), lower(second) });
    }
    else
    {
        for (int i = 0; i < TextureCount; ++i)
            if (word == kTextures[i])
            {
                if (first.find(',') != std::string::npos)
                    return false;
                m_textures[i].file = lower(first) == "none" ? std::string() : filesOf(first);
            }
        for (const Role& one : kRoles)
            if (word == one.word)
            {
                const std::vector<std::string> names = apart(first);
                if (names.empty())
                    return false;
                m_materials[one.role] = names;
            }
    }
    trouble.clear();
    return true;
}

std::string File::said(const std::string& what, const Kinds& kinds) const
{
    const std::string word = lower(what);
    if (word == "snowsize")
        return shortly(m_textures[SnowTexture].metres);
    if (word == "snowrelief")
        return shortly(m_textures[SnowTexture].strength);
    for (int i = 0; i < TextureCount; ++i)
        if (word == kTextures[i])
            return m_textures[i].file.empty() ? std::string("none") : m_textures[i].file;
    for (const Role& one : kRoles)
        if (word == one.word)
            return material(one.role) ? together(*material(one.role)) : std::string("none");
    if (word != "addkind")
        return "";
    std::string names;
    for (int i = 0; i < kinds.size(); ++i)
        names += (i ? " " : "") + std::string(kinds.nameOf(i));
    return names;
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

const Recording* File::sound(const std::string& name) const
{
    const std::map<std::string, Recording>::const_iterator found = m_sounds.find(lower(name));
    return found == m_sounds.end() ? 0 : &found->second;
}

const std::vector<std::string>* File::material(const std::string& role) const
{
    const std::map<std::string, std::vector<std::string> >::const_iterator found = m_materials.find(role);
    return found == m_materials.end() ? 0 : &found->second;
}

} // namespace weather
} // namespace hfe
} // namespace dice
