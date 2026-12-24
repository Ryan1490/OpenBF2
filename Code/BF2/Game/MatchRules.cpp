// [CHOSEN, not recovered] docs/match-rules.md
#include "MatchRules.h"

#include "Weather/Weather.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace dice {
namespace hfe {
namespace matchrules {

const Offer& offer(Rule rule)
{
    static const std::vector<int> levels = { -1, 0, 1, 2, 3, 4 }, yes = { 0, 1 };
    static const Offer offers[RuleCount] = {
        { "level1", -1, levels },
        { "level2", -1, levels },
        { "brain", ModBrain, { ModBrain, BotBrain, OriginalBots } },
        { "share", 50, { 10, 15, 20, 25, 30, 35, 40, 45, 50, 55, 60, 65, 70, 75, 80, 85, 90 } },
        { "spawnTime", 15, { 0, 5, 10, 15, 20, 30, 45, 60 } },
        { "downTime", -1, { -1, 5, 10, 15, 20, 30, 45, 60 } },
        { "startDelay", -1, { -1, 0, 5, 10, 15, 30, 60 } },
        { "rounds", 0, { 0, 1, 2, 3, 5, 10 } },
        { "hurtSoldiers", 0, yes },
        { "hurtVehicles", 0, yes },
        { "blastSoldiers", 0, yes },
        { "blastVehicles", 0, yes },
        { "mines", 0, yes },
        { "regen", ModHealing, { ModHealing, NoHealing, HealPlayers, HealEveryone } },
        { "regenSpeed", 100, { 50, 100, 150, 200, 300 } },
        { "vehicles", EveryVehicle, { EveryVehicle, NoAircraft, NoArmour, OnFoot } },
        { "vehicleDelay", 100, { 25, 50, 100, 200, 300 } },
        { "realistic", 0, yes },
        { "range", 100, { 50, 60, 70, 80, 90, 100, 110, 120, 130, 140, 150, 160, 170, 180, 190, 200, 250, 300 } },
        // The clear one is the sky that the map was made with, whatever it says about a weather.
        { "weather", MapWeather, { MapWeather, FirstWeather + weather::Clear, ChangingWeather, FirstWeather + weather::Cloudy, FirstWeather + weather::Overcast,
                                   FirstWeather + weather::Fog, FirstWeather + weather::Sandstorm,
                                   FirstWeather + weather::LightRain, FirstWeather + weather::Rain, FirstWeather + weather::Storm,
                                   FirstWeather + weather::LightSnow, FirstWeather + weather::Snow, FirstWeather + weather::Blizzard } },
        { "kits", ModKits, { ModKits, ClassKits, ArmyKits, AllKits } },
        { "idleLeader", 180, { 0, 60, 120, 180, 300, 600 } },
        { "waitFrom", 0, yes },
        { "unlocks", AllUnlocks, { NoUnlocks, AllUnlocks, CareerUnlocks } },
        { "freeCamera", 1, yes },
        { "killerView", 5, { 0, 3, 5, 10, UntilBack } },
        { "damageNumbers", 1, yes },
        { "waves", 0, { 0, 10, 15, 20, 30, 45, 60 } },
        { "plans", 1, yes },
        { "lostFlag", 0, yes },
        { "commandRange", 0, { 0, 60, 120, 200, 300 } },
        { "mateCameras", OverTheDish, { OverTheDish, AlwaysWatching, NeverWatching } },
        { "commander", -1, { -1, 0, 1, 2, 3 } },
        { "jammer", 1, yes },
        { "paradrop", 1, yes } };
    return offers[rule];
}

int viewSeconds(const Rules& rules) { return rules[Realistic] ? 0 : rules[KillerView] == UntilBack ? -1 : rules[KillerView]; }

int stepped(Rule rule, int value, int by)
{
    const std::vector<int>& values = offer(rule).values;
    // One that is not offered lies between two of a scale. The weathers are none: they stand in the order that one looks for them.
    std::vector<int>::const_iterator at = std::find(values.begin(), values.end(), value);
    const bool offered = at != values.end();
    if (!offered)
        at = std::find_if(values.begin(), values.end(), [value](int one) { return one > value; });
    const int place = static_cast<int>(at - values.begin()) + (offered || by <= 0 ? by : by - 1);
    return values[(std::max)(0, (std::min)(static_cast<int>(values.size()) - 1, place))];
}

bool ofBots(Rule rule)
{
    return rule == LevelOne || rule == LevelTwo || rule == Brain || rule == Share || rule == Range;
}

Rules::Rules()
{
    for (int i = 0; i < RuleCount; ++i)
        value[i] = offer(static_cast<Rule>(i)).standard;
}

bool Rules::operator==(const Rules& other) const
{
    return std::equal(value, value + RuleCount, other.value);
}

std::string textOf(const Rules& rules)
{
    std::string text;
    for (int i = 0; i < RuleCount; ++i)
        text += (i ? "_" : "") + std::to_string(rules.value[i]);
    return text;
}

Rules rulesOf(const std::string& text)
{
    Rules rules;
    std::istringstream parts(text);
    std::string part;
    for (int i = 0; i < RuleCount && std::getline(parts, part, '_'); ++i)
    {
        const std::vector<int>& values = offer(static_cast<Rule>(i)).values;
        char* end = 0;
        const long value = std::strtol(part.c_str(), &end, 10);
        if (!part.empty() && !*end && std::find(values.begin(), values.end(), static_cast<int>(value)) != values.end())
            rules.value[i] = static_cast<int>(value);
    }
    return rules;
}

bool removes(int allowed, const std::string& kind)
{
    const bool aircraft = kind == "jet" || kind == "helicopter" || kind == "attackHelicopter";
    const bool armour = kind == "tank" || kind == "apc";
    // Without armour there are still aircraft, and so the guns against them.
    return allowed == NoAircraft ? aircraft : allowed == NoArmour ? armour
         : allowed == OnFoot && (aircraft || armour || kind == "antiair" || kind == "jeep");
}

static std::string line(const char* what, double value)
{
    std::ostringstream text;
    text << what << ' ' << value;
    return text.str();
}

std::vector<Wanted> functionsOf(const Rules& rules)
{
    using namespace functions;
    std::vector<Wanted> all = {
        { CombatDamageNumbers, static_cast<double>(rules[DamageNumbers]) }, { CombatKillerView, static_cast<double>(viewSeconds(rules)) },
        { CommandPlans, static_cast<double>(rules[Plans]) }, { KitsWaitAfterDown, static_cast<double>(rules[WaitFrom]) }, { KitsUnlocks, static_cast<double>(rules[Unlocks]) },
        { SquadsIdleLeader, static_cast<double>(rules[IdleLeader]) }, { CommandPostsNeedFlag, rules[LostFlag] ? 0.0 : 1.0 }, { functions::CommandRange, static_cast<double>(rules[matchrules::CommandRange]) },
        { CommandCameras, rules[MateCameras] == NeverWatching ? 0.0 : rules[MateCameras] == AlwaysWatching ? 2.0 : 1.0 } };
    if (rules[MateCameras] == NeverWatching)
        all.push_back({ SquadsCameras, 0.0 });
    if (rules[Kits] != ModKits)
        all.push_back({ KitsMixing, static_cast<double>(rules[Kits]) });
    return all;
}

std::vector<std::string> linesOf(const Rules& rules, bool bots, int count, bool open)
{
    std::vector<std::string> lines;
    if (bots)
    {
        if (count >= 0)
        {
            lines.push_back(line("aiSettings.maxBotsIncludeHumans", open ? 1 : 0));
            lines.push_back(line("aiSettings.setMaxNBots", count + (open ? 1 : 0)));
        }
        const std::string system = rules[Brain] == BotBrain ? " Advanced" : " Legacy";
        if (rules[Brain] != ModBrain)
        {
            lines.push_back("aiSettings.botSystem" + system);
            lines.push_back("aiSettings.squadSystem" + system);
        }
        if (rules[Brain] == OriginalBots)       // ours has no commander that is meant for everybody yet: the mod says
            lines.push_back("aiSettings.commanderSystem" + system);
        if (rules[Commander] == 0 && rules[Brain] != OriginalBots)
            lines.push_back("aiSettings.commanderSystem Legacy");
        else if (rules[Commander] > 0 && rules[Brain] != OriginalBots)
        {
            for (const char* const one : { "navigationSystem", "squadSystem", "botSystem", "commanderSystem" })     // he gives his orders to bots of ours
                lines.push_back(std::string("aiSettings.") + one + " Advanced");
            lines.push_back(line("aiSettings.setBrain Command.assist", rules[Commander]));
        }
        if (rules[Waves] > 0)
            lines.push_back(line("aiSettings.spawnWaves", rules[Waves]));
        int known = 0, sum = 0;
        for (int side = 1; side <= 2; ++side)
        {
            const int level = rules[side == 1 ? LevelOne : LevelTwo];
            if (level < 0)
                continue;
            lines.push_back(line("aiSettings.botDifficulty", level) + " " + std::to_string(side));
            ++known;
            sum += level;
        }
        if (known)                              // the original bots have one skill, 0 to 1, for both sides
            lines.push_back(line("aiSettings.setBotSkill", sum / (4.0 * known)));
    }
    if (rules[Regen] != ModHealing)
    {
        lines.push_back(line("gameLogic.regenEnabled", rules[Regen] != NoHealing));
        if (rules[Regen] != NoHealing)
        {
            lines.push_back("gameLogic.regenSoldierDefault 1");
            lines.push_back(line("gameLogic.regenAIEnabled", rules[Regen] == HealEveryone));
            lines.push_back(line("gameLogic.regenAIDefault", rules[Regen] == HealEveryone));
        }
    }
    if (rules[Regen] != NoHealing && rules[RegenSpeed] != 100)
        lines.push_back(line("gameLogic.regenRateMultiplier", rules[RegenSpeed] / 100.0));
    // What a level's script says of the weather ends with the level by itself: nothing to undo.
    if (rules[Weather] == ChangingWeather)
        lines.push_back("openbf2.weather.mode dynamic");
    else if (rules[Weather] == FirstWeather + weather::Clear)
        lines.push_back("openbf2.weather.mode original");
    else if (rules[Weather] >= FirstWeather)
    {
        lines.push_back(std::string("openbf2.weather.kind ") + weather::nameOf(static_cast<weather::Kind>(rules[Weather] - FirstWeather)));
        lines.push_back("openbf2.weather.mode fixed");
    }
    return lines;
}

std::vector<std::string> linesToUndo()
{
    return { "aiSettings.botSystem Legacy", "aiSettings.squadSystem Legacy", "aiSettings.commanderSystem Legacy",
             "aiSettings.botDifficulty -1", "gameLogic.regenEnabled 1", "gameLogic.regenSoldierDefault 0",
             "gameLogic.regenAIEnabled 1", "gameLogic.regenAIDefault 0", "gameLogic.regenRateMultiplier 1",
             "aiSettings.navigationSystem Legacy", "aiSettings.setBrain Command.assist 2" };
}

static int rounded(double value) { return static_cast<int>(std::floor(value + 0.5)); }

// AIX, whose levels of 64 players let weapons reach 1.4 times and those of 32 players 1.2 times as far as on 16: about
// 2050, 1500 and 900 metres on Dalian. Its numbers of bots there come to seven for a flag.
Advice adviceFor(const Ground& ground)
{
    Advice advice;
    const int wanted = ground.flags > 0 ? 4 * rounded(7.0 * ground.flags / 4.0) : ground.size;
    advice.count = (std::max)(12, (std::min)(63, wanted));
    // Who holds fewer flags attacks, and needs more men for it.
    advice.share = ground.flags > 0 ? 50 + 5 * rounded(2.0 * (ground.held[1] - ground.held[0]) / ground.flags) : 50;
    advice.level = 2;
    const double metres = ground.metres > 0.0 ? ground.metres : ground.size > 32 ? 2050.0 : ground.size > 16 ? 1475.0 : 900.0;
    advice.range = ground.ranges ? 100 : 100 + 10 * (std::max)(0, (std::min)(5, rounded((metres - 900.0) / 1150.0 * 4.0)));
    return advice;
}

Defaults defaultsOf(const std::string& scripts)
{
    Defaults told;
    bool over = false;                      // else the number is that of the menu
    int most = -1;
    double skill = -1.0;
    std::istringstream lines(scripts);
    for (std::string line; std::getline(lines, line);)
    {
        std::istringstream words(line);
        std::string what, value, side;
        words >> what >> value >> side;
        for (std::string* const word : { &what, &value })
            for (char& letter : *word)
                letter = letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
        if (what == "aisettings.overridemenusettings")
            over = value == "1";
        else if (what == "aisettings.setmaxnbots")
            most = std::atoi(value.c_str());
        else if (what == "aisettings.setbotskill")
            skill = std::atof(value.c_str());
        else if (what == "aisettings.botsystem")
            told.brain = value == "advanced" ? BotBrain : OriginalBots;
        else if (what == "aisettings.botdifficulty")
        {
            static const char* const kNames[] = { "debutant", "normal", "veteran", "elite", "impitoyable" };
            int level = value.size() == 1 && value[0] >= '0' && value[0] <= '4' ? value[0] - '0' : -1;
            for (int i = 0; i < 5; ++i)
                level = value == kNames[i] ? i : level;
            for (int i = 0; i < 2; ++i)
                if (side.empty() || side == (i ? "2" : "1"))
                    told.level[i] = level;
        }
    }
    if (over && most > 0)
        told.bots = (std::min)(most, 63);   // a player has the last place
    if (told.brain == OriginalBots)         // they know a skill alone, 0 to 1
        told.level[0] = told.level[1] = skill < 0.0 ? -1 : (std::max)(0, (std::min)(4, rounded(4.0 * skill)));
    return told;
}

void weightsOf(const Rules& rules, float& one, float& two)
{
    one = static_cast<float>(rules[Share]);
    two = static_cast<float>(100 - rules[Share]);
}

} // namespace matchrules
} // namespace hfe
} // namespace dice
