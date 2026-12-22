// [CHOSEN, not recovered] docs/bot-brain.md

#include "BrainSettings.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <map>

#include "BrainLog.h"
#include "../Main/AISettings.h"
#include "../Main/CommonSingletonServer.h"
#include "../../../AIInterface/BFKnowledge/BFGameEffector.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../../Core/GameLogs.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

struct Entry { const char* name; float Tuning::* value; float low, high; };

const Entry entries[] = {
#define X(group, name, value, low, high) {#group "." #name, &Tuning::group##_##name, static_cast<float>(low), static_cast<float>(high)},
    BRAIN_TUNING(X)
#undef X
};

std::string lower(std::string text)
{
    for (std::size_t i = 0; i < text.size(); ++i)
        if (text[i] >= 'A' && text[i] <= 'Z')
            text[i] = static_cast<char>(text[i] - 'A' + 'a');
    return text;
}

bool same(const std::string& a, const char* b) { return lower(a) == lower(b); }

struct Choice
{
    Tuning tuning;
    Difficulty levels[kDifficulties];
    Personality people[kPersonalities];
    float share[kPersonalities];            // how often a personality is drawn
    std::vector<VehicleSkill> skills;
    Choice()
    {
        for (int i = 0; i < kDifficulties; ++i)
            levels[i] = standardDifficulties()[i];
        for (int i = 0; i < kPersonalities; ++i)
        {
            people[i] = standardPersonalities()[i];
            share[i] = 1.0f;
        }
    }
};

Choice& choice()
{
    static Choice instance;
    return instance;
}

float chosenLevel[3] = {-1.0f, -1.0f, -1.0f};       // per side; < 0 = follows setBotSkill

bool number(const std::string& text, float& value)
{
    char* end = 0;
    value = static_cast<float>(std::strtod(text.c_str(), &end));
    return end != text.c_str() && *end == 0 && value == value;
}

float within(float value, float low, float high) { return value < low ? low : value > high ? high : value; }

unsigned int mediaOf(const std::string& text)
{
    static const struct { const char* name; unsigned int bit; } media[] = {
        {"Wheels", MediumWheels}, {"Tracks", MediumTracks}, {"Water", MediumWater}, {"Helicopter", MediumHelicopter},
        {"Plane", MediumPlane}, {"Ground", MediumWheels | MediumTracks}, {"Air", MediumHelicopter | MediumPlane},
        {"All", 31}};
    unsigned int bits = 0;
    std::size_t from = 0;
    while (from <= text.size())
    {
        const std::size_t to = text.find('/', from) == std::string::npos ? text.size() : text.find('/', from);
        for (std::size_t i = 0; i < sizeof(media) / sizeof(media[0]); ++i)
            if (same(text.substr(from, to - from), media[i].name))
                bits |= media[i].bit;
        from = to + 1;
    }
    return bits;
}

// Skill.<name>.<field> <value>; the first field given declares the skill.
bool setSkill(const std::string& name, const std::string& field, const std::string& text, std::string& why)
{
    std::vector<VehicleSkill>& skills = choice().skills;
    VehicleSkill* skill = 0;
    for (std::size_t i = 0; i < skills.size(); ++i)
        if (lower(skills[i].name) == lower(name))
            skill = &skills[i];
    if (!skill)
    {
        skills.push_back(VehicleSkill());
        skill = &skills.back();
        skill->name = name;
    }
    if (same(field, "media"))
    {
        skill->media = mediaOf(text);
        why = "no such medium (Wheels, Tracks, Water, Helicopter, Plane, Ground, Air, All, joined by /)";
        return skill->media != 0;
    }
    if (same(field, "level"))
    {
        for (int i = 0; i < kLevels; ++i)
            if (same(text, levelName(i)))
            {
                skill->level = static_cast<Level>(i);
                return true;
            }
        why = "no such level (survive, task, opportunity, rest)";
        return false;
    }
    float value = 0.0f;
    if (!number(text, value))
    {
        why = "a number is needed";
        return false;
    }
    if (same(field, "enabled")) skill->enabled = value != 0.0f;
    else if (same(field, "score")) skill->score = clamp01(value);
    else if (same(field, "minCrew")) skill->minCrew = within(value, 0.0f, 16.0f);
    else if (same(field, "minHealth")) skill->minHealth = clamp01(value);
    else if (same(field, "maxHealth")) skill->maxHealth = clamp01(value);
    else if (same(field, "minThreat")) skill->minThreat = within(value, 0.0f, 10000.0f);
    else if (same(field, "maxThreat")) skill->maxThreat = within(value, 0.0f, 10000.0f);
    else if (same(field, "longest")) skill->longest = within(value, 0.5f, 600.0f);
    else
    {
        why = "no such field";
        return false;
    }
    return true;
}

bool setNamed(const std::string& group, const std::string& name, const std::string& field, const std::string& text,
              std::string& why)
{
    if (same(group, "Skill"))
        return setSkill(name, field, text, why);
    float value = 0.0f;
    if (!number(text, value))
    {
        why = "a number is needed";
        return false;
    }
    if (same(group, "Difficulty"))
        for (int i = 0; i < kDifficulties; ++i)
        {
            Difficulty& level = choice().levels[i];
            if (!same(name, level.name))
                continue;
            if (same(field, "reaction")) level.reaction = within(value, 0.0f, 5.0f);
            else if (same(field, "accuracy")) level.accuracy = clamp01(value);
            else if (same(field, "perception")) level.perception = clamp01(value);
            else if (same(field, "judgement")) level.judgement = clamp01(value);
            else if (same(field, "coordination")) level.coordination = clamp01(value);
            else break;
            return true;
        }
    if (same(group, "Personality"))
        for (int i = 0; i < kPersonalities; ++i)
        {
            Personality& person = choice().people[i];
            if (!same(name, person.name))
                continue;
            if (same(field, "courage")) person.courage = clamp01(value);
            else if (same(field, "patience")) person.patience = clamp01(value);
            else if (same(field, "drive")) person.drive = clamp01(value);
            else if (same(field, "discipline")) person.discipline = clamp01(value);
            else if (same(field, "share")) choice().share[i] = within(value, 0.0f, 100.0f);
            else break;
            return true;
        }
    why = "no such name or field";
    return false;
}

} // namespace

Tuning& tuning() { return choice().tuning; }

bool& advanced(Layer layer)
{
    static bool on[kLayers] = {false, false, false};
    return on[layer];
}

bool parseSystem(const std::string& name, bool& isAdvanced)
{
    const std::string text = lower(name);
    if (text != "legacy" && text != "advanced" && text != "0" && text != "1")
        return false;
    isAdvanced = text == "advanced" || text == "1";
    return true;
}

const Personality& personalityOf(unsigned int bot)
{
    const Choice& all = choice();
    float total = 0.0f;
    for (int i = 0; i < kPersonalities; ++i)
        total += all.share[i];
    if (!(total > 0.0f))
        return all.people[0];
    // The same bot is the same person all round long.
    unsigned int seed = bot * 2654435761u;
    seed ^= seed >> 15;
    float place = (seed % 1000u) / 1000.0f * total;
    for (int i = 0; i < kPersonalities; ++i)
    {
        if (place < all.share[i])
            return all.people[i];
        place -= all.share[i];
    }
    return all.people[0];
}

bool difficultyChosen(int side) { return side >= 1 && side <= 2 && chosenLevel[side] >= 0.0f; }

const Difficulty& difficultyOf(int side)
{
    static Difficulty mix[3];
    side = side == 2 ? 2 : 1;
    float place = chosenLevel[side];
    if (place < 0.0f)
    {
        IAISettings* const settings = static_cast<IAISettings*>(CommonSingletonServer::m_iaiSettings);
        place = placeOfAccuracy(choice().levels, accuracyOfSkill(settings ? settings->getBotSkill() : 0.5f));
    }
    mix[side] = difficultyAt(choice().levels, place);
    return mix[side];
}

bool setDifficulty(const std::string& level, int side)
{
    float place = -1.0f;
    if (!number(level, place))
    {
        for (int i = 0; i < kDifficulties; ++i)
            if (same(level, choice().levels[i].name))
                place = static_cast<float>(i);
        if (place < 0.0f)
        {
            say(LogBot, "settings: no difficulty %s", level.c_str());
            return false;
        }
    }
    place = place < 0.0f ? -1.0f : within(place, 0.0f, kDifficulties - 1.0f);
    for (int i = 1; i <= 2; ++i)
        if (side == 0 || side == i)
            chosenLevel[i] = place;
    if (place >= 0.0f)
        say(LogBot, "settings: %s told to play at %s", side == 0 ? "both teams" : side == 1 ? "team 1" : "team 2",
            difficultyOf(side == 2 ? 2 : 1).name);
    applyAim();
    return true;
}

void applyAim()
{
    IAIGameEffector* const effector = static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector);
    for (int side = 1; effector && side <= 2; ++side)
        effector->setBotsAimByLevel(side, advanced(LayerBot) && difficultyChosen(side));
}

std::vector<VehicleSkill>& vehicleSkills() { return choice().skills; }

bool set(const std::string& name, const std::vector<std::string>& values)
{
    std::string why = "unknown name";
    if (values.empty())
        why = "no value";
    else
    {
        const std::string key = lower(name);
        for (std::size_t i = 0; i < sizeof(entries) / sizeof(entries[0]); ++i)
        {
            if (key != lower(entries[i].name))
                continue;
            float value = 0.0f;
            if (!number(values[0], value))
            {
                why = "a number is needed";
                break;
            }
            tuning().*entries[i].value = within(value, entries[i].low, entries[i].high);
            return true;
        }
        const std::size_t first = name.find('.');
        const std::size_t last = name.rfind('.');
        if (first != std::string::npos && last > first
            && setNamed(name.substr(0, first), name.substr(first + 1, last - first - 1), name.substr(last + 1),
                        values[0], why))
            return true;
    }
    say(LogBot, "settings: %s ignored: %s", name.c_str(), why.c_str());
    return false;
}

void resetSettings() { choice() = Choice(); }

void reload()
{
    resetSettings();
    IAIGameEffector* const effector = static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector);
    const int files = effector ? effector->runBrainFiles() : 0;
    if (std::getenv("BF2_BOT_STATS"))
        tuning().Observer_active = 1.0f;    // a game to measure, without a line in the mod
    applyAim();
    const bool used = advanced(LayerBot) || advanced(LayerSquad) || advanced(LayerCommander);
    if (used)
        say(LogBot, "settings: %d files of ai\\Brain read", files);
    if (used || tuning().Observer_active > 0.0f)
        logSettings();
}

void logSettings()
{
    const Tuning standard;
    std::string changed;
    for (std::size_t i = 0; i < sizeof(entries) / sizeof(entries[0]); ++i)
    {
        const float value = tuning().*entries[i].value;
        if (value == standard.*entries[i].value)
            continue;
        char text[96];
        std::snprintf(text, sizeof(text), " %s=%g", entries[i].name, value);
        changed += text;
    }
    say(LogBot, "settings: bot %s, squad %s, commander %s; changed:%s", advanced(LayerBot) ? "Advanced" : "Legacy",
        advanced(LayerSquad) ? "Advanced" : "Legacy", advanced(LayerCommander) ? "Advanced" : "Legacy",
        changed.empty() ? " nothing" : changed.c_str());
    for (int side = 1; side <= 2; ++side)
    {
        const Difficulty& level = difficultyOf(side);
        say(LogBot, "settings: team %d plays at %s%s: reaction %.2f s, accuracy %.2f, perception %.2f, judgement %.2f, "
                    "coordination %.2f", side, level.name, difficultyChosen(side) ? "" : " (from setBotSkill)",
            level.reaction, level.accuracy, level.perception, level.judgement, level.coordination);
    }
    for (std::size_t i = 0; i < vehicleSkills().size(); ++i)
    {
        const VehicleSkill& skill = vehicleSkills()[i];
        say(LogVehicle, "skill %s: media %u, %s, score %.2f, %s", skill.name.c_str(), skill.media,
            levelName(skill.level), skill.score, skill.enabled ? "declared, no pilot runs it yet" : "disabled");
    }
}

// ---- logs

namespace {

const long kLogBytes = 48L << 20;           // a file does not grow beyond this

// The library is loaded again for each map: the files start anew with the game, the later maps go to their end.
bool isFirstLoad()
{
    static const char* const name = "OPENBF2_BRAIN_LOG";
    if (std::getenv(name))
        return false;
#if defined(_WIN32)
    _putenv_s(name, "1");
#else
    setenv(name, "1", 1);
#endif
    return true;
}

struct Logs
{
    std::FILE* files[kLogs];
    bool opened[kLogs];
    const bool first;
    Logs() : first(isFirstLoad())
    {
        for (int i = 0; i < kLogs; ++i)
        {
            files[i] = 0;
            opened[i] = false;
        }
    }
    ~Logs()
    {
        for (int i = 0; i < kLogs; ++i)
            if (files[i])
                std::fclose(files[i]);
    }
};

} // namespace

void say(LogFile file, const char* format, ...)
{
    static const char* const names[kLogs] = {"BotBrain.log", "Squad.log", "Commander.log", "Vehicle.log", "BotStats.log"};
    static Logs logs;
    std::FILE*& out = logs.files[file];
    if (!logs.opened[file])
    {
        logs.opened[file] = true;
        out = writesGameLogs() ? std::fopen(names[file], logs.first ? "w" : "a") : 0;
        if (out && !logs.first)
            std::fputs("==== next map or round\n", out);
    }
    if (!out)
        return;
    const IBFTimer* const timer = static_cast<const IBFTimer*>(CommonSingletonServer::m_iBFTimer);
    std::fprintf(out, "[%8.2f] ", timer ? timer->getGameTime() : 0.0);
    va_list args;
    va_start(args, format);
    std::vfprintf(out, format, args);
    va_end(args);
    std::fputc('\n', out);
    std::fflush(out);
    if (std::ftell(out) > kLogBytes)
    {
        std::fputs("==== this file is full\n", out);
        std::fclose(out);
        out = 0;
    }
}

bool sayDue(unsigned int key, double period)
{
    static std::map<unsigned int, double> last;
    const IBFTimer* const timer = static_cast<const IBFTimer*>(CommonSingletonServer::m_iBFTimer);
    const double now = timer ? timer->getGameTime() : 0.0;
    const std::map<unsigned int, double>::iterator it = last.find(key);
    if (it != last.end() && now >= it->second && now - it->second < period)
        return false;
    last[key] = now;
    return true;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
