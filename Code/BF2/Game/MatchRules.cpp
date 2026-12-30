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

// What the pages offer of it is in ModernMenu/contents.con; here is what the game can do with, and what the mod has to have a line for.
const Offer& offer(Rule rule)
{
    static const char kMod[] = "OpenBF2/openbf2.con", kBots[] = "OpenBF2/Bots.ai", kGame[] = "OpenBF2/GameLogic.con";
    static const Offer offers[RuleCount] = {
        { "level1", -1, -1, 4, "", "" },
        { "level2", -1, -1, 4, "", "" },
        { "brain", ModBrain, ModBrain, OriginalBots, "aiSettings.botSystem", kBots },
        { "share", 50, 0, 100, "", "" },
        { "spawnTime", 15, 0, 300, "", "" },
        { "downTime", -1, -1, 300, "", "" },
        { "startDelay", -1, -1, 600, "", "" },
        { "rounds", 0, 0, 99, "", "" },
        { "hurtSoldiers", 0, 0, 1, "", "" },
        { "hurtVehicles", 0, 0, 1, "", "" },
        { "blastSoldiers", 0, 0, 1, "", "" },
        { "blastVehicles", 0, 0, 1, "", "" },
        { "mines", 0, 0, 1, "", "" },
        { "regen", ModHealing, ModHealing, HealEveryone, "gameLogic.regenEnabled", kGame },
        { "regenSpeed", 100, 1, 1000, "gameLogic.regenEnabled", kGame },
        { "vehicles", EveryVehicle, EveryVehicle, OnFoot, "", "" },
        { "vehicleDelay", 100, 1, 1000, "", "" },
        { "realistic", 0, 0, 1, "", "" },
        { "range", 100, 1, 1000, "", "" },
        { "weather", MapWeather, MapWeather, FirstWeather + weather::KindCount - 1, "openbf2.weather.mode", kMod },
        { "kits", ModKits, ModKits, AllKits, "openbf2.kits.mixing", kMod },
        { "idleLeader", 180, 0, 3600, "openbf2.squads.idleLeader", kMod },
        { "waitFrom", 0, 0, 1, "openbf2.kits.waitAfterDown", kMod },
        { "unlocks", AllUnlocks, NoUnlocks, CareerUnlocks, "openbf2.kits.unlocks", kMod },
        { "freeCamera", 1, 0, 1, "", "" },
        { "killerView", 5, 0, UntilBack, "openbf2.combat.killerView", kMod },
        { "damageNumbers", 1, 0, 1, "openbf2.combat.damageNumbers", kMod },
        { "waves", 0, 0, 600, "aiSettings.spawnWaves", kBots },
        { "plans", 1, 0, 1, "openbf2.command.plans", kMod },
        { "lostFlag", 0, 0, 1, "openbf2.command.postsNeedFlag", kMod },
        { "commandRange", 0, 0, 5000, "openbf2.command.range", kMod },
        { "mateCameras", OverTheDish, OverTheDish, NeverWatching, "openbf2.command.cameras", kMod },
        { "commander", -1, -1, 3, "aiSettings.commanderSystem", kBots },
        { "killerPanel", 1, 0, 1, "openbf2.combat.killerPanel", kMod },
        { "marks", 12, 0, 60, "openbf2.squads.marks", kMod },
        { "missiles", 1, 0, 1, "openbf2.combat.missiles", kMod },
        { "botGuns", 100, -1, 600, "aiSettings.commanderSystem", kBots },
        { "botDrones", 0, -1, 600, "aiSettings.commanderSystem", kBots },
        { "botScans", 45, -1, 600, "aiSettings.commanderSystem", kBots },
        { "botMen", 0, -1, 600, "aiSettings.commanderSystem", kBots },
        { "weatherNext", 0, 0, FirstWeather + weather::KindCount - 1, "openbf2.weather.mode", kMod },
        { "weatherWhen", 0, -99, 1440, "openbf2.weather.mode", kMod },
        { "weatherStays", 5, 0, 1440, "openbf2.weather.mode", kMod },
        { "weatherAgain", 0, 0, 1, "openbf2.weather.mode", kMod },
        { "shakes", 1, 0, 1, "openbf2.feel.shake", kMod },
        { "stuns", 1, 0, 1, "openbf2.feel.stun", kMod },
        { "hitJolts", 1, 0, 1, "openbf2.feel.hits", kMod },
        { "suppression", 1, 0, 1, "openbf2.feel.suppression", kMod },
        { "weatherFor2", 0, -99, 1440, "openbf2.weather.mode", kMod }, { "weatherNext3", 0, 0, FirstWeather + weather::KindCount - 1, "openbf2.weather.mode", kMod },
        { "weatherFor3", 0, -99, 1440, "openbf2.weather.mode", kMod }, { "weatherNext4", 0, 0, FirstWeather + weather::KindCount - 1, "openbf2.weather.mode", kMod },
        { "weatherFor4", 0, -99, 1440, "openbf2.weather.mode", kMod }, { "weatherNext5", 0, 0, FirstWeather + weather::KindCount - 1, "openbf2.weather.mode", kMod },
        { "weatherFor5", 0, -99, 1440, "openbf2.weather.mode", kMod }, { "weatherNext6", 0, 0, FirstWeather + weather::KindCount - 1, "openbf2.weather.mode", kMod },
        { "radars", 1, 0, 1, "openbf2.radar.system", kMod } };
    return offers[rule];
}

int ruleNamed(const std::string& name)
{
    for (int i = 0; i < RuleCount; ++i)
        if (name == offer(static_cast<Rule>(i)).name)
            return i;
    return -1;
}

Rule weatherAt(int place)
{
    static const Rule kAll[] = { Weather, WeatherNext, Weather3, Weather4, Weather5, Weather6 };
    return place >= 0 && place < 6 ? kAll[place] : RuleCount;
}

Rule weatherFor(int place)
{
    static const Rule kAll[] = { WeatherWhen, WeatherFor2, WeatherFor3, WeatherFor4, WeatherFor5 };
    return place >= 0 && place < 5 ? kAll[place] : RuleCount;
}

static int weatherPlace(Rule rule, Rule (*of)(int))
{
    for (int i = 0; i < 6; ++i)
        if (of(i) == rule && rule != RuleCount)
            return i;
    return -1;
}

int valueOf(Rule rule, const std::string& word)
{
    char* end = 0;
    const long number = std::strtol(word.c_str(), &end, 10);
    if (!word.empty() && !*end)
        return (std::max)(offer(rule).least, (std::min)(offer(rule).most, static_cast<int>(number)));
    if (rule == KillerView && word == "untilBack")
        return UntilBack;
    if (weatherPlace(rule, &weatherFor) >= 0 && word.size() > 1 && word.back() == '%')
        return (std::max)(offer(rule).least, -std::atoi(word.c_str()));
    if (weatherPlace(rule, &weatherAt) > 0 && (word == "none" || word == "again"))
        return word == "again" ? AllAnew : 0;
    if (weatherPlace(rule, &weatherAt) >= 0)
        for (int kind = 0; kind < weather::KindCount; ++kind)
            if (word == weather::nameOf(static_cast<weather::Kind>(kind)))
                return FirstWeather + kind;
    static const struct { Rule rule; const char* words; } kWords[] = {          // from 0
        { Brain, "mod ours original" }, { Regen, "mod nobody players everybody" }, { Vehicles, "all noAircraft noArmour onFoot" }, { Weather, "map changing" },
        { Kits, "mod class army all" }, { Unlocks, "closed open career" }, { MateCameras, "dish always never" }, { Commander, "none proposes helps decides" } };
    for (const auto& one : kWords)
    {
        std::istringstream words(one.words);
        int value = 0;
        for (std::string each; one.rule == rule && words >> each; ++value)
            if (each == word)
                return value;
    }
    return offer(rule).standard;
}

static std::string lowered(std::string text)
{
    for (char& letter : text)
        letter = letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
    return text;
}

bool Defaults::has(const std::string& line) const { return said.count(lowered(line)) != 0; }

bool isThere(Rule rule, const Defaults& mod) { return !*offer(rule).line || mod.has(offer(rule).line); }

// What the commander of the bots reads for it (BrainSettings.h).
static const char* brainOf(Rule rule)
{
    return rule == BotGuns ? "Command.guns" : rule == BotDrones ? "Command.drones" : rule == BotScans ? "Command.scan" : "Command.men";
}

int ofMod(Rule rule, const Defaults& mod)
{
    const Offer& one = offer(rule);
    const auto said = [&mod](const char* line, double otherwise) {
        const std::map<std::string, std::string>::const_iterator at = mod.said.find(lowered(line));
        return at == mod.said.end() ? otherwise : std::atof(at->second.c_str());
    };
    switch (rule)
    {
    case LevelOne: case LevelTwo: return mod.level[rule == LevelTwo];
    case Brain: return mod.brain;
    case Commander:
        return !mod.has(one.line) || mod.said.find(lowered(one.line))->second != "advanced" ? 0 : static_cast<int>(said("aiSettings.setBrain Command.assist", 2.0));
    case KillerView: return said(one.line, 0.0) < 0.0 ? UntilBack : static_cast<int>(said(one.line, 0.0));
    case LostFlag: return said(one.line, 0.0) != 0.0 ? 0 : 1;
    case MateCameras: return said(one.line, 0.0) == 0.0 ? NeverWatching : said(one.line, 0.0) == 2.0 ? AlwaysWatching : OverTheDish;
    case BotGuns: case BotDrones: case BotScans: case BotMen:
        return static_cast<int>(said((std::string("aiSettings.setBrain ") + brainOf(rule)).c_str(), one.standard));
    case Radars: return mod.has(one.line) && (mod.said.find(lowered(one.line))->second == "advanced" || said(one.line, 0.0) != 0.0) ? 1 : 0;
    case Kits: case IdleLeader: case WaitFrom: case Unlocks: case KillerPanel: case DamageNumbers: case Waves: case Plans: case CommandRange:
    case SquadMarks: case MissileWarning: case ViewShakes: case Stuns: case HitJolts: case Suppression:
        return static_cast<int>(said(one.line, 0.0));
    default: return one.standard;
    }
}

bool ofBots(Rule rule)
{
    return rule == LevelOne || rule == LevelTwo || rule == Brain || rule == Share || rule == Range;
}

Rules::Rules()
{
    for (int i = 0; i < RuleCount; ++i)
        leave(static_cast<Rule>(i));
}

void Rules::choose(Rule rule, int to)
{
    value[rule] = (std::max)(offer(rule).least, (std::min)(offer(rule).most, to));
    chosen[rule] = true;
}

void Rules::leave(Rule rule)
{
    value[rule] = offer(rule).standard;
    chosen[rule] = false;
}

bool Rules::operator==(const Rules& other) const
{
    return std::equal(value, value + RuleCount, other.value) && std::equal(chosen, chosen + RuleCount, other.chosen) && own == other.own;
}

std::string textOf(const Rules& rules)
{
    std::string text;
    const auto add = [&text](const std::string& name, int value) { text += (text.empty() ? "" : "_") + name + "=" + std::to_string(value); };
    for (int i = 0; i < RuleCount; ++i)
        if (rules.chosen[i])
            add(offer(static_cast<Rule>(i)).name, rules.value[i]);
    for (const std::pair<const std::string, int>& one : rules.own)
        add("own." + one.first, one.second);
    return text.empty() ? "none" : text;
}

Rules rulesOf(const std::string& text)
{
    Rules rules;
    std::istringstream parts(text);
    std::string part;
    const bool old = text.find('=') == std::string::npos;       // numbers alone, in the order of Rule
    for (int i = 0; std::getline(parts, part, '_'); ++i)
    {
        const std::string::size_type mark = part.find('=');
        const std::string name = mark == std::string::npos ? std::string() : part.substr(0, mark), number = mark == std::string::npos ? part : part.substr(mark + 1);
        char* end = 0;
        const long value = std::strtol(number.c_str(), &end, 10);
        if (number.empty() || *end || value < -1000000 || value > 1000000)
            continue;
        if (name.compare(0, 4, "own.") == 0 && name.size() > 4)
        {
            rules.own[name.substr(4)] = static_cast<int>(value);
            continue;
        }
        const int rule = !name.empty() ? ruleNamed(name) : old && i < RuleCount ? i : -1;
        if (rule < 0 || value < offer(static_cast<Rule>(rule)).least || value > offer(static_cast<Rule>(rule)).most
            || (name.empty() && value == offer(static_cast<Rule>(rule)).standard))
            continue;
        rules.choose(static_cast<Rule>(rule), static_cast<int>(value));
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
    std::vector<Wanted> all;
    const auto add = [&](Rule rule, Id id, double value) {
        if (rules.chosen[rule])
            all.push_back({ id, value });
    };
    add(DamageNumbers, CombatDamageNumbers, rules[DamageNumbers]);
    add(KillerPanel, CombatKillerPanel, rules[KillerPanel]);
    add(KillerView, CombatKillerView, rules[KillerView] == UntilBack ? -1.0 : rules[KillerView]);
    add(Plans, CommandPlans, rules[Plans]);
    add(WaitFrom, KitsWaitAfterDown, rules[WaitFrom]);
    add(matchrules::Unlocks, KitsUnlocks, rules[matchrules::Unlocks]);
    add(IdleLeader, SquadsIdleLeader, rules[IdleLeader]);
    add(LostFlag, CommandPostsNeedFlag, rules[LostFlag] ? 0.0 : 1.0);
    add(matchrules::CommandRange, functions::CommandRange, rules[matchrules::CommandRange]);
    add(MateCameras, CommandCameras, rules[MateCameras] == NeverWatching ? 0.0 : rules[MateCameras] == AlwaysWatching ? 2.0 : 1.0);
    add(Kits, KitsMixing, rules[Kits]);
    add(SquadMarks, SquadsMarks, rules[SquadMarks]);
    add(MissileWarning, CombatMissiles, rules[MissileWarning]);
    add(ViewShakes, FeelShake, rules[ViewShakes]);
    add(Stuns, FeelStun, rules[Stuns]);
    add(HitJolts, FeelHits, rules[HitJolts]);
    add(Suppression, FeelSuppression, rules[Suppression]);
    add(Radars, RadarSystem, rules[Radars]);
    if (rules.chosen[MateCameras] && rules[MateCameras] == NeverWatching)
        all.push_back({ SquadsCameras, 0.0 });
    if (rules[Realistic])                       // no mark on a hit, no look at anybody
    {
        all.push_back({ CombatDamageNumbers, 0.0 });
        all.push_back({ CombatKillerPanel, 0.0 });
        all.push_back({ CombatKillerView, 0.0 });
    }
    return all;
}

std::vector<std::string> linesOf(const Rules& rules, bool bots, int count, bool open, const Defaults& mod)
{
    std::vector<std::string> lines;
    const auto turn = [&](const char* system, bool advanced) {
        const std::string line = std::string("aiSettings.") + system;
        if (mod.has(line))                      // what the mod does not have is not turned on here
            lines.push_back(line + (advanced ? " Advanced" : " Legacy"));
    };
    if (bots)
    {
        if (count >= 0)
        {
            lines.push_back(line("aiSettings.maxBotsIncludeHumans", open ? 1 : 0));
            lines.push_back(line("aiSettings.setMaxNBots", count + (open ? 1 : 0)));
        }
        const bool original = rules.chosen[Brain] && rules[Brain] == OriginalBots;
        if (rules.chosen[Brain] && rules[Brain] != ModBrain)
            for (const char* const system : { "navigationSystem", "squadSystem", "botSystem", "flightSystem", "vehicleSystem" })
                turn(system, !original);
        if (original || (rules.chosen[Commander] && rules[Commander] == 0))
            turn("commanderSystem", false);
        else if (rules.chosen[Commander] && rules[Commander] > 0 && mod.has("aiSettings.commanderSystem"))
        {
            for (const char* const system : { "navigationSystem", "squadSystem", "botSystem", "commanderSystem" })     // he gives his orders to bots of ours
                turn(system, true);
            lines.push_back(line("aiSettings.setBrain Command.assist", rules[Commander]));
        }
        for (const Rule one : { BotGuns, BotDrones, BotScans, BotMen })
            if (rules.chosen[one] && mod.has(offer(one).line))
                lines.push_back(line((std::string("aiSettings.setBrain ") + brainOf(one)).c_str(), rules[one]));
        if (rules.chosen[Waves] && mod.has(offer(Waves).line))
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
    if (!mod.has(offer(Regen).line))
        ;                                       // nobody heals by himself in this mod
    else if (rules[Regen] != ModHealing)
    {
        lines.push_back(line("gameLogic.regenEnabled", rules[Regen] != NoHealing));
        if (rules[Regen] != NoHealing)
        {
            lines.push_back("gameLogic.regenSoldierDefault 1");
            lines.push_back(line("gameLogic.regenAIEnabled", rules[Regen] == HealEveryone));
            lines.push_back(line("gameLogic.regenAIDefault", rules[Regen] == HealEveryone));
        }
    }
    if (mod.has(offer(Regen).line) && rules[Regen] != NoHealing && rules[RegenSpeed] != 100)
        lines.push_back(line("gameLogic.regenRateMultiplier", rules[RegenSpeed] / 100.0));
    // What a level's script says of the weather ends with the level by itself: nothing to undo.
    if (!mod.has(offer(Weather).line))
        ;
    else if (rules[Weather] == ChangingWeather)
        lines.push_back("openbf2.weather.mode dynamic");
    else if (rules[Weather] == FirstWeather + weather::Clear)
        lines.push_back("openbf2.weather.mode original");
    else if (rules[Weather] >= FirstWeather)
    {
        lines.push_back(std::string("openbf2.weather.kind ") + weather::nameOf(static_cast<weather::Kind>(rules[Weather] - FirstWeather)));
        lines.push_back("openbf2.weather.mode fixed");
    }
    // One is enough for a match. What the map has in mind itself stays, unless something is chosen here.
    if (!mod.has(offer(WeatherNext).line) || !rules.chosen[Weather] || rules[Weather] == MapWeather)
        return lines;
    lines.push_back("openbf2.weather.then none");
    for (int i = 0; rules[Weather] >= FirstWeather && weatherFor(i) != RuleCount; ++i)
    {
        const int stays = rules[weatherFor(i)], next = rules[weatherAt(i + 1)];
        if (!stays || (next == AllAnew ? stays < 0 : next < FirstWeather))
            break;
        lines.push_back(std::string("openbf2.weather.then ") + (next == AllAnew ? "again" : weather::nameOf(static_cast<weather::Kind>(next - FirstWeather))) + " "
                        + (stays < 0 ? std::to_string(-stays) + "%" : "+" + std::to_string(stays)));
        if (next == AllAnew)
            break;
    }
    return lines;
}

std::vector<std::string> linesToUndo()
{
    return { "aiSettings.botSystem Legacy", "aiSettings.squadSystem Legacy", "aiSettings.commanderSystem Legacy",
             "aiSettings.botDifficulty -1", "gameLogic.regenEnabled 1", "gameLogic.regenSoldierDefault 0",
             "gameLogic.regenAIEnabled 1", "gameLogic.regenAIDefault 0", "gameLogic.regenRateMultiplier 1",
             "aiSettings.navigationSystem Legacy", "aiSettings.setBrain Command.assist 2", "aiSettings.setBrain Command.guns 100", "aiSettings.setBrain Command.drones 0",
             "aiSettings.setBrain Command.scan 45", "aiSettings.setBrain Command.men 0" };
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
    bool out = false;                       // between beginrem and endrem
    for (std::string line; std::getline(lines, line);)
    {
        std::istringstream words(line);
        std::string what, value, side;
        words >> what >> value >> side;
        what = lowered(what);
        value = lowered(value);
        out = what == "beginrem" || (out && what != "endrem");
        if (out)
            continue;
        if (what == "aisettings.overridemenusettings")
            over = value == "1";
        else if (what == "aisettings.setmaxnbots")
            most = std::atoi(value.c_str());
        else if (what == "aisettings.setbotskill")
            skill = std::atof(value.c_str());
        if (what.compare(0, 8, "openbf2.") == 0 || what.compare(0, 15, "gamelogic.regen") == 0
            || (what.compare(0, 11, "aisettings.") == 0 && (what.find("system") != std::string::npos || what == "aisettings.spawnwaves")))
            told.said[what] = value;            // an empty word as well: the line is there
        else if (what == "aisettings.setbrain" && value.compare(0, 8, "command.") == 0)
            told.said[what + " " + value] = side;
        if (what == "aisettings.botsystem")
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
