// The rules a player chose for his own match (Game/MatchRules.h, Menu/Modern/ModernMenuSetup.h).
// cl /std:c++14 /EHsc match_rules.cpp ..\BF2\Game\MatchRules.cpp ..\BF2\Game\Weather\Weather.cpp && match_rules
#include "../BF2/Game/MatchRules.h"
#include "../BF2/Game/Weather/Weather.h"
#include "../BF2/Menu/Modern/ModernMenuSetup.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

using namespace dice::hfe::matchrules;

static int s_failed = 0;
static void check(bool good, const char* what)
{
    if (!good)
    {
        ++s_failed;
        std::printf("FAILED: %s\n", what);
    }
}

static bool has(const std::vector<std::string>& lines, const std::string& line)
{
    return std::find(lines.begin(), lines.end(), line) != lines.end();
}

static bool tells(const std::vector<std::string>& lines, const std::string& part)
{
    for (const std::string& line : lines)
        if (line.find(part) != std::string::npos)
            return true;
    return false;
}

// A mod that has a line for everything that a rule can need, each of them off.
static const Defaults& everything()
{
    static const Defaults mod = defaultsOf("aiSettings.navigationSystem Legacy\naiSettings.squadSystem Legacy\naiSettings.botSystem Legacy\naiSettings.commanderSystem Legacy\n"
        "aiSettings.spawnWaves 0\ngameLogic.regenEnabled 1\nopenbf2.weather.mode original\nopenbf2.kits.mixing 0\nopenbf2.squads.idleLeader 0\nopenbf2.kits.waitAfterDown 0\n"
        "openbf2.kits.unlocks 0\nopenbf2.combat.killerPanel 0\nopenbf2.combat.killerView 0\nopenbf2.combat.damageNumbers 0\nopenbf2.command.plans 0\nopenbf2.command.postsNeedFlag 0\nopenbf2.command.range 0\n"
        "openbf2.command.cameras 0\nopenbf2.squads.marks 0\nopenbf2.combat.missiles 0\nopenbf2.feel.shake 0\nopenbf2.feel.stun 0\nopenbf2.feel.hits 0\nopenbf2.feel.suppression 0\nopenbf2.radar.system Legacy\n");
    return mod;
}
static std::vector<std::string> linesOf(const Rules& rules, bool bots, int count, bool open = false) { return linesOf(rules, bots, count, open, everything()); }

int main()
{
    // ---- the values ----
    Rules plain;
    for (int i = 0; i < RuleCount; ++i)
    {
        const Offer& one = offer(static_cast<Rule>(i));
        check(one.standard >= one.least && one.standard <= one.most && ruleNamed(one.name) == i, "a standard value that the game can do with, and one name for each");
        check(plain[static_cast<Rule>(i)] == one.standard && !plain.chosen[i], "rules begin as the mod has them");
        check(!*one.line == !*one.file && isThere(static_cast<Rule>(i), everything()), "what it needs, and where that stands");
        check(isThere(static_cast<Rule>(i), Defaults()) == !*one.line, "a mod without that line does not have it");
    }
    Rules far;
    far.choose(SpawnTime, 100000);
    far.choose(LevelOne, -9);
    check(far[SpawnTime] == 300 && far[LevelOne] == -1, "never more than the game can do with");

    check(valueOf(Vehicles, "noArmour") == NoArmour && valueOf(Brain, "original") == OriginalBots && valueOf(Weather, "storm") == FirstWeather + dice::hfe::weather::Storm
          && valueOf(Weather, "map") == MapWeather && valueOf(KillerView, "untilBack") == UntilBack && valueOf(Commander, "decides") == 3, "the words for values");
    check(valueOf(SpawnTime, "45") == 45 && valueOf(SpawnTime, "9999") == 300 && valueOf(Kits, "nothing") == ModKits, "a number, and what nobody knows");

    // ---- as text ----
    Rules chosen;
    chosen.choose(LevelOne, 1);
    chosen.choose(LevelTwo, 4);
    chosen.choose(Vehicles, OnFoot);
    chosen.choose(Realistic, 1);
    chosen.choose(FreeCamera, 0);
    check(rulesOf(textOf(chosen)) == chosen, "rules come back out of their text");
    check(rulesOf("") == plain && rulesOf("nonsense") == plain, "no rules in the text");
    check(rulesOf("3")[LevelOne] == 3 && rulesOf("3")[LevelTwo] == -1, "an older, shorter text");
    check(rulesOf("99_-7")[LevelOne] == -1 && rulesOf("99_-7")[LevelTwo] == -1, "values that are not offered");
    check(rulesOf(textOf(chosen) + "_later=5_6") == chosen, "a newer text, with a rule that is not known here");
    check(textOf(plain) == "none" && textOf(far) == "level1=-1_spawnTime=300", "what is chosen has its name, the rest is not there");
    check(rulesOf("-1_-1_0_50_15") == plain && rulesOf("-1_-1_0_50_30")[SpawnTime] == 30 && !rulesOf("-1_-1_0_50_30").chosen[Share], "of the numbers of before, what was not the standard value");
    Rules mine;
    mine.own["nightFight"] = 2;
    check(rulesOf(textOf(mine)) == mine && !(mine == plain) && textOf(mine) == "own.nightFight=2", "a rule of the mod's own");
    for (const char letter : textOf(chosen) + textOf(mine))
        check(std::isalnum(static_cast<unsigned char>(letter)) || letter == '-' || letter == '_' || letter == '=' || letter == '.', "the text fits the file of settings");

    // ---- which vehicles ----
    check(!removes(EveryVehicle, "tank") && !removes(NoAircraft, "tank") && removes(NoArmour, "tank") && removes(OnFoot, "tank"), "tanks");
    check(removes(NoAircraft, "jet") && removes(NoAircraft, "helicopter") && removes(NoAircraft, "attackHelicopter") && !removes(NoArmour, "jet"), "aircraft");
    check(!removes(NoArmour, "antiair") && removes(OnFoot, "antiair") && removes(OnFoot, "jeep"), "the rest");
    check(!removes(OnFoot, "boat"), "a side that begins on a ship keeps its boats");
    check(!removes(OnFoot, "") && !removes(OnFoot, "artillery"), "what nobody drives stays");

    // ---- for the bots ----
    std::vector<std::string> lines = linesOf(plain, true, 48);
    check(has(lines, "aiSettings.setMaxNBots 48") && has(lines, "aiSettings.maxBotsIncludeHumans 0"), "the number of bots");
    check(!tells(lines, "botDifficulty") && !tells(lines, "botSystem") && !tells(lines, "setBotSkill") && !tells(lines, "regen"), "the rest is the mod's");
    check(!tells(linesOf(chosen, false, 48), "aiSettings"), "no bots, nothing about them");
    check(has(linesOf(plain, true, 40, true), "aiSettings.maxBotsIncludeHumans 1") && has(linesOf(plain, true, 40, true), "aiSettings.setMaxNBots 41")
          && has(linesOf(plain, true, 40), "aiSettings.maxBotsIncludeHumans 0"), "one who joins takes the place of a bot, the host does not");
    lines = linesOf(chosen, true, 10);
    check(has(lines, "aiSettings.botDifficulty 1 1") && has(lines, "aiSettings.botDifficulty 4 2"), "a level for each side");
    check(has(lines, "aiSettings.setBotSkill 0.625"), "the skill for bots that know no levels: the middle of both");
    chosen.choose(LevelTwo, -1);
    lines = linesOf(chosen, true, 10);
    check(has(lines, "aiSettings.botDifficulty 1 1") && !tells(lines, "botDifficulty -1") && has(lines, "aiSettings.setBotSkill 0.25"), "one side only");
    chosen.choose(Brain, OriginalBots);
    lines = linesOf(chosen, true, 10);
    check(has(lines, "aiSettings.botSystem Legacy") && has(lines, "aiSettings.squadSystem Legacy") && has(lines, "aiSettings.commanderSystem Legacy"), "the original bots");
    chosen.choose(Brain, BotBrain);
    lines = linesOf(chosen, true, 10);
    check(has(lines, "aiSettings.botSystem Advanced") && has(lines, "aiSettings.squadSystem Advanced") && has(lines, "aiSettings.navigationSystem Advanced") && !tells(lines, "commanderSystem")
          && !tells(lines, "flightSystem"), "our bots, with their own ways, and nothing that the mod has no line for");
    Defaults half = defaultsOf("aiSettings.botSystem Legacy\n"), none;
    check(tells(linesOf(chosen, true, 10, false, half), "botSystem Advanced") && !tells(linesOf(chosen, true, 10, false, half), "squadSystem")
          && !tells(linesOf(chosen, true, 10, false, none), "System"), "a mod that has one of them, or none");

    // ---- healing ----
    Rules heal;
    heal.choose(Regen, NoHealing);
    check(has(linesOf(heal, true, 1), "gameLogic.regenEnabled 0"), "nobody heals");
    heal.choose(Regen, HealPlayers);
    lines = linesOf(heal, false, 0);
    check(has(lines, "gameLogic.regenEnabled 1") && has(lines, "gameLogic.regenSoldierDefault 1") && has(lines, "gameLogic.regenAIEnabled 0"), "players heal");
    heal.choose(Regen, HealEveryone);
    heal.choose(RegenSpeed, 200);
    lines = linesOf(heal, false, 0);
    check(has(lines, "gameLogic.regenAIEnabled 1") && has(lines, "gameLogic.regenAIDefault 1") && has(lines, "gameLogic.regenRateMultiplier 2"), "bots too, twice as fast");
    check(has(linesToUndo(), "aiSettings.botDifficulty -1") && has(linesToUndo(), "gameLogic.regenSoldierDefault 0"), "the next match begins without them");

    // ---- which side the next bot takes ----
    float one = 0.0f, two = 0.0f;
    weightsOf(plain, one, two);
    check(one == two && one > 0.0f, "half and half is the engine's own balance");
    plain.choose(Share, 30);
    weightsOf(plain, one, two);
    check(one * 7.0f == two * 3.0f, "three in ten for the first side");

    // ---- what it is where the player chooses nothing ----
    const char kAix[] = "aiSettings.overrideMenuSettings 1\r\naiSettings.setMaxNBots 90\r\nrem aiSettings.setBotSkill 0.8\r\naiSettings.botSystem Advanced\r\n"
                        "aiSettings.botDifficulty Veteran\r\n";
    check(defaultsOf(kAix).bots == 63 && defaultsOf(kAix).brain == BotBrain && defaultsOf(kAix).level[0] == 2 && defaultsOf(kAix).level[1] == 2,
          "what the mod says: never more bots than places beside the player");
    check(defaultsOf(std::string(kAix) + "aiSettings.setMaxNBots 32\naiSettings.botDifficulty 4 2\n").bots == 32
          && defaultsOf(std::string(kAix) + "aiSettings.botDifficulty 4 2\n").level[0] == 2 && defaultsOf(std::string(kAix) + "aiSettings.botDifficulty 4 2\n").level[1] == 4,
          "the level has the last word");
    check(defaultsOf("aiSettings.setMaxNBots 40\naiSettings.setBotSkill 0.5\n").bots == -1 && defaultsOf("aiSettings.setBotSkill 0.5\n").level[1] == 2
          && defaultsOf("aiSettings.setBotSkill 0.5\n").brain == OriginalBots && defaultsOf("").level[0] == -1, "the number of the menu, unless a script takes it over");

    // ---- a match as text ----
    using modernmenu::GameSetup;
    GameSetup setup, back;
    setup.map = "Dalian_plant";
    setup.mode = "gpm_coop";
    setup.size = 64;
    setup.botCount = 48;
    setup.minutes = 40;
    setup.tickets = 135;
    setup.rules = chosen;
    check(modernmenu::setupOf(modernmenu::textOf(setup), back) && back == setup, "a match comes back out of its text");
    check(modernmenu::setupOf("Dalian_plant:gpm_coop:64:1:48:50:0:300:1", back) && back.tickets == 300 && back.rules[HurtSoldiers] == 1
          && back.rules[BlastVehicles] == 1 && back.rules[LevelOne] == -1, "one of before there were rules");
    check(!back.open && modernmenu::setupOf("Dalian_plant:gpm_cq:64:0:-1:0:0:100:0:1_2", back) && !back.bots && back.open, "a match without bots is one of Multiplayer");
    check(modernmenu::setupOf("Dalian_plant:gpm_cq:64:1:48:0:0:100:0:1_2:0", back) && back.mode == "gpm_coop" && back.bots && !back.open
          && modernmenu::setupOf("Dalian_plant:gpm_coop:64:0:48:0:0:100:0:1_2:0", back) && back.bots, "bots make it co-operative, also in an older file");
    check(modernmenu::setupOf("Dalian_plant:sp1:16:0:-1:0:0:100:0:1_2:1", back) && back.mode == "sp1" && back.bots && !back.open,
          "a layout for one player has bots, and nobody else");
    back.open = true;
    modernmenu::chooseMode(back, "gpm_cq");
    check(!back.bots && back.open, "conquest is for people");
    modernmenu::chooseMode(back, "gpm_coop");
    check(back.bots && back.open, "co-operative has bots, and the match stays where it was: Solo or Multiplayer");
    modernmenu::chooseMode(back, "sp3");
    check(back.bots && !modernmenu::ofSolo("sp4") && !modernmenu::ofSolo("gpm_cq"), "so have those of Solo");
    setup.open = true;
    check(modernmenu::setupOf(modernmenu::textOf(setup), back) && back.bots && back.open, "bots, and others of the network");
    setup.open = false;
    check(!modernmenu::setupOf("", back) && !modernmenu::setupOf("-", back) && !modernmenu::setupOf("a:b:c", back), "no match in the text");
    check(modernmenu::plainName("  Infanterie 64 : \xC3\x89lite\t") == "Infanterie 64 \xC3\x89lite", "a name that the file can keep");
    check(modernmenu::plainName("\xC3\x89\xC3\x89\xC3\x89\xC3\x89\xC3\x89\xC3\x89\xC3\x89\xC3\x89\xC3\x89\xC3\x89\xC3\x89\xC3\x89\xC3\x89\xC3\x89\xC3\x89\xC3\x89\xC3\x89\xC3\x89").size() == 32,
          "a long name ends with a whole letter");
    check(modernmenu::plainName(" :: ").empty(), "no name at all");
    setup.map = "Infanterie 64 \xC3\x89lite";
    check(modernmenu::setupOf(modernmenu::textOf(setup), back) && back.map == setup.map && modernmenu::textOf(setup).find(' ') == std::string::npos, "a saved match has its name there");

    // ---- the reach of the bots' weapons ----
    check(offer(Range).standard == 100, "how far the bots' weapons reach");
    check(rulesOf("3_4_1").value[Range] == 100, "a text of before there was a reach");
    check(linesOf(Rules(), true, -1).empty(), "nothing chosen: the scripts of the level have it all");
    Rules farther;
    farther.choose(Range, 140);
    check(linesOf(farther, true, -1).empty(), "the reach is not a line: a level would have to name each weapon");

    // ---- the weather ----
    Rules sky;
    check(!tells(linesOf(sky, false, 0), "weather"), "the map keeps its own");
    sky.choose(Weather, ChangingWeather);
    check(has(linesOf(sky, false, 0), "openbf2.weather.mode dynamic"), "one after the other");
    sky.choose(Weather, FirstWeather + dice::hfe::weather::Clear);
    check(linesOf(sky, false, 0) == std::vector<std::string>({ "openbf2.weather.mode original", "openbf2.weather.then none" }), "none, whatever the map has for itself");
    for (int value = MapWeather; value <= offer(Weather).most; ++value)
    {
        sky.choose(Weather, value);
        dice::hfe::weather::Kind kind = dice::hfe::weather::Clear;
        const std::vector<std::string> said = linesOf(sky, false, 0);
        check(value <= FirstWeather || (said.size() == 3 && said[1] == "openbf2.weather.mode fixed" && said[2] == "openbf2.weather.then none" && said[0].compare(0, 21, "openbf2.weather.kind ") == 0
                                       && dice::hfe::weather::kindOf(said[0].substr(21), kind) && kind == value - FirstWeather), "one all the time");
    }
    check(rulesOf(textOf(farther)).value[Weather] == MapWeather, "a match of before there was a weather");
    {
        Rules snow;
        snow.choose(WeatherNext, valueOf(WeatherNext, "blizzard"));
        check(linesOf(snow, false, 0).empty(), "what the map has in mind is left alone");
        snow.choose(Weather, valueOf(Weather, "clear"));
        check(linesOf(snow, false, 0).back() == "openbf2.weather.then none", "the first one stays till the end");
        snow.choose(WeatherWhen, valueOf(WeatherWhen, "10"));
        check(linesOf(snow, false, 0).back() == "openbf2.weather.then blizzard +10", "a storm after ten minutes");
        snow.choose(WeatherFor2, valueOf(WeatherFor2, "50%"));
        check(snow[WeatherFor2] == -50 && linesOf(snow, false, 0).back() == "openbf2.weather.then blizzard +10", "nothing comes after it yet");
        snow.choose(Weather3, valueOf(Weather3, "rain"));
        check(linesOf(snow, false, 0).back() == "openbf2.weather.then rain 50%", "at half of the tickets");
        snow.choose(WeatherFor3, 5);
        snow.choose(Weather4, valueOf(Weather4, "again"));
        check(snow[Weather4] == AllAnew && linesOf(snow, false, 0).back() == "openbf2.weather.then again +5" && linesOf(snow, false, 0).size() == 5, "and from the beginning");
        snow.choose(WeatherWhen, 0);
        check(linesOf(snow, false, 0).back() == "openbf2.weather.then none", "what stays till the end has nothing after it");
        check(rulesOf(textOf(snow)) == snow && valueOf(WeatherWhen, "20") == 20, "it is kept with the match");
        const Defaults sayings = defaultsOf("aiSettings.commanderSystem Advanced\naiSettings.setBrain Command.guns 60\naiSettings.setBrain Command.scan -1\n");
        check(ofMod(BotGuns, sayings) == 60 && ofMod(BotScans, sayings) == -1 && ofMod(BotDrones, sayings) == 0, "what the mod says of its commander is what the page shows");
    }

    Rules mixed;
    check(mixed[Kits] == ModKits && linesOf(mixed, false, 0).empty(), "kits: those of the mod, and nothing is said");
    mixed.choose(Kits, ArmyKits);
    namespace functions = dice::hfe::functions;
    const auto wanted = [](const Rules& rules, functions::Id id) {
        for (const Wanted& one : functionsOf(rules))
            if (one.id == id)
                return one.value;
        return -99.0;
    };
    check(wanted(Rules(), functions::KitsMixing) == -99.0 && wanted(mixed, functions::KitsMixing) == 2.0 && linesOf(mixed, false, 0).empty() && rulesOf(textOf(mixed)) == mixed && !ofBots(Kits),
          "kits: things of the same army");
    Rules quiet;
    check(quiet[IdleLeader] == 180 && linesOf(quiet, false, 0).empty(), "a quiet leader: three minutes, and nothing is said");
    quiet.choose(IdleLeader, 0);
    check(wanted(quiet, functions::SquadsIdleLeader) == 0.0 && wanted(Rules(), functions::SquadsIdleLeader) == -99.0 && rulesOf(textOf(quiet)) == quiet && !ofBots(IdleLeader), "he may stay as long as he likes");

    Rules lying;
    check(lying[WaitFrom] == 0 && lying[Unlocks] == AllUnlocks && linesOf(lying, false, 0).empty(), "the wait is that of the original game, everything is open; the server is told without a line");
    lying.choose(WaitFrom, 1);
    lying.choose(Unlocks, CareerUnlocks);
    check(rulesOf(textOf(lying)) == lying && !ofBots(WaitFrom) && !ofBots(Unlocks), "both are kept with the match");
    Rules flying;
    check(flying[FreeCamera] == 1 && linesOf(flying, false, 0).empty(), "the dead may fly about; the server is told without a line");
    flying.choose(FreeCamera, 0);
    check(rulesOf(textOf(flying)) == flying && !ofBots(FreeCamera), "or not, and that is kept with the match");
    Rules looking;
    check(functionsOf(looking).empty() && linesOf(looking, false, 0).empty(), "who has killed him may be looked at as the mod has it");
    looking.choose(KillerView, UntilBack);
    check(wanted(looking, functions::CombatKillerView) == -1.0 && rulesOf(textOf(looking)) == looking && !ofBots(KillerView) && !ofBots(DamageNumbers), "or until he is back, and that is kept with the match");
    looking.choose(Realistic, 1);
    check(functionsOf(looking).back().id == functions::CombatKillerView && functionsOf(looking).back().value == 0.0 && wanted(looking, functions::CombatKillerPanel) == 0.0
          && wanted(looking, functions::CombatDamageNumbers) == 0.0, "never in a realistic match");
    Rules pointing;
    check(functionsOf(pointing).empty() && !ofBots(SquadMarks) && !ofBots(MissileWarning), "marks and the warning of a missile are as the mod has them");
    pointing.choose(SquadMarks, 0);
    pointing.choose(MissileWarning, 0);
    check(wanted(pointing, functions::SquadsMarks) == 0.0 && wanted(pointing, functions::CombatMissiles) == 0.0 && rulesOf(textOf(pointing)) == pointing, "or off, and that is kept with the match");
    pointing.choose(SquadMarks, 500);
    check(wanted(pointing, functions::SquadsMarks) == 60.0, "a minute at the most");
    Rules looked;                               // the radars: as the mod has set them, or all as in the original game
    check(functionsOf(looked).empty() && !ofBots(Radars) && ofMod(Radars, everything()) == 0 && ofMod(Radars, defaultsOf("openbf2.radar.system Advanced\n")) == 1
          && ofMod(Radars, defaultsOf("openbf2.radar.system 1\n")) == 1, "the page shows what the mod says of its radars, by a word or by a number");
    check(!isThere(Radars, defaultsOf("openbf2.feel.shake 1\n")) && isThere(Radars, defaultsOf("openbf2.radar.system Legacy\n")), "and it is grey where the mod says nothing");
    looked.choose(Radars, 0);
    check(wanted(looked, functions::RadarSystem) == 0.0 && rulesOf(textOf(looked)) == looked && linesOf(looked, false, 0).empty(), "off for a match, and that is kept with it");
    Rules post;                                 // of the commander
    check(!post[LostFlag] && !post[CommandRange] && !post[MateCameras] && linesOf(post, false, 0).empty(), "a commander has what the mod gives him, and nothing is said");
    post.choose(LostFlag, 1);
    post.choose(CommandRange, 120);
    post.choose(MateCameras, 2);
    const auto wants = [&post](functions::Id id) {
        for (const Wanted& one : functionsOf(post))
            if (one.id == id)
                return one.value;
        return -99.0;
    };
    check(linesOf(post, false, 0).empty() && wants(functions::CommandPostsNeedFlag) == 0.0 && wants(functions::CommandRange) == 120.0 && wants(functions::CommandCameras) == 0.0
              && wants(functions::SquadsCameras) == 0.0 && rulesOf(textOf(post)) == post && !ofBots(LostFlag) && !ofBots(CommandRange) && !ofBots(MateCameras),
          "or he stays near his guns, and that is kept with the match");
    post = Rules();
    check(functionsOf(post).empty(), "as it is when nobody touches it");
    for (const char* const line : { "aiSettings.navigationSystem Legacy", "gameLogic.regenEnabled 1" })
    {
        const std::vector<std::string> again = linesToUndo();
        check(std::count(again.begin(), again.end(), std::string(line)) == 1, "the next match begins as the mod has it");
    }
    Rules led;                                  // by a bot
    check(!led.chosen[Commander] && linesOf(led, true, -1) == linesOf(Rules(), true, -1) && !ofBots(Commander), "who commands the bots is what the mod or the level says");
    led.choose(Commander, 0);
    std::vector<std::string> orders = linesOf(led, true, -1);
    check(std::count(orders.begin(), orders.end(), std::string("aiSettings.commanderSystem Legacy")) == 1 && linesOf(led, false, 0).empty(), "nobody of ours, in a match with bots");
    led.choose(Commander, 3);
    orders = linesOf(led, true, -1);
    const std::vector<std::string> ours = { "aiSettings.navigationSystem Advanced", "aiSettings.squadSystem Advanced", "aiSettings.botSystem Advanced", "aiSettings.commanderSystem Advanced",
                                            "aiSettings.setBrain Command.assist 3" };
    check(std::search(orders.begin(), orders.end(), ours.begin(), ours.end()) != orders.end() && rulesOf(textOf(led)) == led, "or ours, who needs the rest of our bots");
    led.choose(Brain, OriginalBots);
    orders = linesOf(led, true, -1);
    check(std::count(orders.begin(), orders.end(), std::string("aiSettings.commanderSystem Advanced")) == 0 && std::count(orders.begin(), orders.end(), std::string("aiSettings.commanderSystem Legacy")) == 1,
          "the original bots have the original commander");
    Rules waves;
    waves.choose(Waves, 20);
    const std::vector<std::string> said = linesOf(waves, true, -1);
    check(std::count(said.begin(), said.end(), std::string("aiSettings.spawnWaves 20")) == 1 && linesOf(waves, false, 0).empty() && rulesOf(textOf(waves)) == waves, "waves are for a match with bots");
    check(!tells(linesOf(waves, true, -1, false, none), "spawnWaves"), "and for a mod that has them");
    check(rulesOf("-1_-1_0_50_15_-1_-1_0_0_0_0_0_0_0_100_0_100_0_100_0_0_180_0_1_1_5_1_0_1_0_0_0_-1") == Rules(), "a match of before, in which nothing was chosen");
    check(rulesOf("-1_-1_1_50_15_-1_-1_0_0_0_0_0_0_0_100_0_100_0_100_0_0_180_0_1_1_5_1_0_1_0_0_0_2_1_1")[Commander] == 2, "and one with a commander, a jammer and men out of the sky");

    // ---- what the mod says of a rule that nobody has touched ----
    const Defaults ofThisMod = defaultsOf("openbf2.combat.killerView -1\nOpenBF2.command.cameras 2\nopenbf2.command.postsNeedFlag 1\naiSettings.commanderSystem Advanced\n"
                                     "aiSettings.setBrain Command.assist 3\nopenbf2.squads.idleLeader 240\nbeginrem\nopenbf2.command.plans 1\nendrem\n");
    check(ofMod(KillerView, ofThisMod) == UntilBack && ofMod(MateCameras, ofThisMod) == AlwaysWatching && ofMod(LostFlag, ofThisMod) == 0 && ofMod(Commander, ofThisMod) == 3 && ofMod(IdleLeader, ofThisMod) == 240,
          "as the mod has it");
    check(isThere(KillerView, ofThisMod) && !isThere(Plans, ofThisMod) && !isThere(Brain, ofThisMod) && isThere(Rounds, ofThisMod), "and what it has no line for");
    check(ofMod(KillerView, none) == 0 && ofMod(MateCameras, none) == NeverWatching && ofMod(LostFlag, none) == 1 && ofMod(Commander, none) == 0 && ofMod(SpawnTime, none) == 15, "nothing said");

    // ---- the name of a player, in his file ----
    const std::string profile = "LocalProfile.setName \"Old\"\r\nLocalProfile.setNick \"Old\"\r\nLocalProfile.setGamespyNick \"\"\r\nLocalProfile.setNumTimesLoggedIn 4";
    check(modernmenu::renamed(profile, "New") == "LocalProfile.setName \"New\"\r\nLocalProfile.setNick \"New\"\r\nLocalProfile.setGamespyNick \"\"\r\nLocalProfile.setNumTimesLoggedIn 4",
          "another name, and nothing else");
    check(modernmenu::renamed(profile, "a\"b").empty() && modernmenu::renamed("rem empty", "New").empty() && modernmenu::renamed("", "New").empty(), "a name or a file that will not do");

    // ---- what suits a map ----
    Ground ground;
    ground.size = 64;
    ground.flags = 9;
    ground.held[0] = 8;
    ground.held[1] = 1;
    ground.metres = 2048.0;
    Advice advice = adviceFor(ground);
    check(advice.count == 63 && advice.share == 40 && advice.level == 2 && advice.range == 140, "Dalian for 64: many bots, more of them attack, far shots");
    ground.ranges = true;
    check(adviceFor(ground).range == 100, "not twice where the level does it itself");
    ground = Ground();
    ground.flags = 4;
    ground.held[0] = ground.held[1] = 1;
    ground.metres = 900.0;
    advice = adviceFor(ground);
    check(advice.count == 28 && advice.share == 50 && advice.range == 100, "Dalian for 16");
    ground.metres = 8000.0;
    ground.flags = 1;
    check(adviceFor(ground).range == 150 && adviceFor(ground).count == 12, "never more than half as much again, never fewer than twelve");
    check(adviceFor(Ground()).count == 16 && adviceFor(Ground()).range == 100, "a map that tells nothing");
    for (int flags = 0; flags < 40; ++flags)
        for (int held = 0; held <= flags; ++held)
        {
            ground = Ground();
            ground.flags = flags;
            ground.held[0] = held;
            ground.metres = flags * 250.0;
            advice = adviceFor(ground);
            check(advice.share >= 10 && advice.share <= 90 && advice.share % 5 == 0 && advice.range % 10 == 0 && advice.level >= 0 && advice.level <= 4, "only what the page offers");
        }

    // ---- the bots of each map ----
    using modernmenu::Matches;
    Matches matches;
    GameSetup karkand, dalian;
    karkand.map = "Strike_at_Karkand";
    karkand.mode = "gpm_coop";
    karkand.size = 32;
    dalian = karkand;
    dalian.map = "Dalian_plant";
    dalian.size = 64;
    dalian.botCount = 48;
    dalian.rules.choose(LevelTwo, 4);
    dalian.rules.choose(Vehicles, NoAircraft);
    modernmenu::keepBots(matches, dalian, dalian.map);
    check(matches.maps.size() == 1 && matches.maps[0].rules[Vehicles] == EveryVehicle, "only the bots are of the map");
    modernmenu::keepBots(matches, karkand, karkand.map);
    check(matches.maps.size() == 1, "a map without anything of its own takes no line");
    modernmenu::recallBots(matches, dalian = [&] { GameSetup fresh = dalian; fresh.botCount = 3; fresh.rules.choose(LevelTwo, 0); return fresh; }());
    check(dalian.botCount == 48 && dalian.rules[LevelTwo] == 4 && dalian.rules[Vehicles] == NoAircraft, "they come back with the map, the rest stays");
    modernmenu::recallBots(matches, karkand);
    check(karkand.botCount == -1 && !modernmenu::ownBots(karkand), "another map has the mod's");
    GameSetup smaller = dalian;
    smaller.size = 16;
    modernmenu::recallBots(matches, smaller);
    check(smaller.botCount == -1 && smaller.rules[LevelTwo] == 4, "another size of the map: the same bots, not the same number");
    modernmenu::keepBots(matches, dalian, "*");
    modernmenu::recallBots(matches, karkand);
    check(karkand.botCount == 48 && karkand.rules[LevelTwo] == 4, "for every map");
    karkand.botCount = -1;
    karkand.rules = Rules();
    modernmenu::keepBots(matches, karkand, karkand.map);
    karkand.botCount = 5;
    modernmenu::recallBots(matches, karkand);
    check(karkand.botCount == -1 && !modernmenu::ownBots(karkand), "the mod's bots again on this one");

    modernmenu::keepMatch(matches, dalian, "Infanterie 64 \xC3\x89lite");
    dalian.tickets = 200;
    modernmenu::keepMatch(matches, dalian, "Infanterie 64 \xC3\x89lite");
    modernmenu::keepMatch(matches, karkand, "Deux");
    matches.last = dalian;
    check(matches.saved.size() == 2 && matches.saved[0].tickets == 200, "one name, one match");
    const Matches read = modernmenu::matchesOf(modernmenu::textOf(matches));
    check(read.last == matches.last && read.maps.size() == matches.maps.size() && read.saved.size() == 2 && read.saved[0] == matches.saved[0]
          && read.maps.back() == matches.maps.back(), "the file comes back whole");
    check(modernmenu::matchesOf("last\r\nmap x\nsaved ::\n\nfoo a:b:1:1:1:0:0:100:0\n").maps.empty(), "a damaged file is empty lines");
    {
        // the configuration that he works with
        Matches with = matches;
        check(modernmenu::configured(with, dalian) == modernmenu::plainOf(dalian) && modernmenu::plainOf(dalian).tickets == 100 && modernmenu::plainOf(dalian).map == dalian.map,
              "without one it is that of the mod, on his map");
        with.config = "Infanterie 64 \xC3\x89lite";
        const Matches again = modernmenu::matchesOf(modernmenu::textOf(with));
        check(again.config == with.config && again.saved.size() == 2, "its name is in the file");
        modernmenu::GameSetup now = modernmenu::configured(with, karkand);
        check(now.tickets == 200 && now.map == karkand.map, "what was saved, on another map");
        modernmenu::dropMatch(with, "Deux");
        check(with.config == again.config, "another one goes: he keeps his");
        modernmenu::dropMatch(with, with.config);
        check(with.config.empty() && with.saved.empty(), "his own goes: that of the mod again");
        with.config = "nobody";
        check(modernmenu::configured(with, dalian) == modernmenu::plainOf(dalian), "one that is not there is that of the mod");
    }
    {
        Matches told;
        modernmenu::addToTally(told, "Dalian_plant", true, 40);
        modernmenu::addToTally(told, "Dalian_plant", false, 64);
        modernmenu::addToTally(told, "Dalian_plant", true, 12);
        modernmenu::addToTally(told, "GreatWall", false, -3);
        modernmenu::addToTally(told, "", true, 99);
        told = modernmenu::matchesOf(modernmenu::textOf(told) + "tally 1 2 3 Kubra\ntally x\ntally 4 1 9\n");
        const modernmenu::Tally* const dalianTally = modernmenu::tallyOf(told, "Dalian_plant"), * const wall = modernmenu::tallyOf(told, "GreatWall");
        check(told.tallies.size() == 2 && dalianTally && dalianTally->played == 3 && dalianTally->won == 2 && dalianTally->best == 64, "rounds, wins and the best score of a map");
        check(wall && wall->played == 1 && wall->won == 0 && wall->best == -3 && !modernmenu::tallyOf(told, "Kubra"), "a first round, and lines that cannot be");
    }
    {
        Matches both;
        GameSetup alone = dalian, together = dalian;
        alone.size = 16;
        modernmenu::chooseMode(alone, "sp1");
        together.open = true;
        modernmenu::turnTo(both, false);
        modernmenu::addToList(both, alone);
        modernmenu::turnTo(both, true);
        check(both.list.empty() && both.aside.size() == 1, "Solo and Multiplayer have a list each");
        modernmenu::addToList(both, together);
        modernmenu::addToList(both, together);
        modernmenu::played(both, alone);
        modernmenu::played(both, together);
        modernmenu::played(both, together);
        check(modernmenu::lastOf(both, true) == together && modernmenu::lastOf(both, false) == alone, "and a last match each");
        Matches again = modernmenu::matchesOf(modernmenu::textOf(both));
        modernmenu::turnTo(again, false);
        check(again.list.size() == 1 && again.list[0].mode == "sp1" && again.aside.size() == 2 && again.last == together && modernmenu::lastOf(again, false) == alone,
              "also out of the file");
        const GameSetup never = modernmenu::lastOf(Matches(), true);
        check(never.map.empty() && never.open, "nothing was played there yet");
        together.tickets = 300;
        const GameSetup here = modernmenu::recalled(together, alone), there = modernmenu::recalled(together, both.last);
        check(here.tickets == 300 && here.mode == "sp1" && here.size == 16 && here.bots && !here.open && here.map == alone.map, "saved rules serve on both sides");
        check(there.mode == "gpm_coop" && there.size == together.size && there.open, "with the mode where they were saved");
    }
    {
        Matches list;
        GameSetup now = dalian;
        now.open = true;
        now.rules.choose(Rounds, 0);
        now.tickets = 100;
        const int bots = now.botCount;
        check(modernmenu::addToList(list, now) && list.list[0].rules[Rounds] == 2 && now.rules[Rounds] == 0 && list.edited == -1,
              "a list goes on after two rounds, and the page keeps rules of its own");
        now.minutes = 5;
        check(!modernmenu::editList(list, now) && list.list[0].minutes == dalian.minutes, "which no longer reach the entry");
        now.minutes = dalian.minutes;
        list.edited = 0;
        now.map = "GreatWall";
        check(!modernmenu::editList(list, now) && list.edited == -1 && list.list[0].map == dalian.map, "another map is not that entry");
        modernmenu::chooseMode(now, "gpm_cq");
        now.size = 16;
        now.botCount = 5;
        now.tickets = 250;
        now.rules.choose(Rounds, 1);
        check(modernmenu::addToList(list, now) && list.list[1].rules[Rounds] == 1, "a number of rounds stays");
        now.map = "Daqing_Dawn";
        check(modernmenu::addToList(list, now) && list.list.size() == 3, "a third one");
        list.edited = 2;                        // its rules are opened
        now.minutes = 20;
        now.rules.choose(Vehicles, OnFoot);
        now.botCount = 33;
        check(modernmenu::editList(list, now) && !modernmenu::editList(list, now), "what the page changes, once");
        check(list.list[2].minutes == 20 && list.list[2].rules[Vehicles] == OnFoot && list.list[1].minutes == dalian.minutes
                  && list.list[1].rules[Vehicles] == dalian.rules[Vehicles], "and in that entry alone");
        modernmenu::moveInList(list, 2, -1);
        check(list.edited == 1, "the shown entry is followed");
        modernmenu::moveInList(list, 0, -1);
        modernmenu::moveInList(list, 2, 1);
        modernmenu::moveInList(list, 7, 1);
        check(list.list.size() == 3 && list.list[1].map == "Daqing_Dawn" && list.list[2].map == "GreatWall", "moved, and not over an end");
        std::vector<GameSetup> all = modernmenu::matchesOfList(list, now, 1);
        check(all[0].open && all[1].open && all[2].open && all[0].bots && !all[2].bots, "one server: open for each of its maps, and bots on those that have them");
        check(all.size() == 3 && all[0].map == dalian.map && all[0].botCount == bots && all[0].tickets == 100 && all[1].botCount == 33
                  && all[1].minutes == 20 && all[2].tickets == 250 && all[2].botCount == 5, "each match has all of its own");
        list.shuffled = list.listWasLast = true;
        bool other = false, whole = true;
        for (unsigned chance = 0; chance < 20; ++chance)
        {
            all = modernmenu::matchesOfList(list, now, chance);
            other = other || all[0].map != dalian.map;
            int seen = 0;
            for (const GameSetup& match : all)
                seen += match.map == dalian.map ? 1 : match.map == "GreatWall" ? 10 : 100;
            whole = whole && seen == 111;
        }
        check(other && whole, "another order, and every map of it once");
        const Matches again = modernmenu::matchesOf(modernmenu::textOf(list));
        check(again.shuffled && again.listWasLast && again.list == list.list && again.edited == -1, "the list comes back out of the file");
        check(modernmenu::placeInList(again, now) == 1 && modernmenu::placeInList(again, GameSetup()) == -1, "found again");
        check(!modernmenu::matchesOf("shuffled 0\nlist x\n").shuffled, "and a damaged one does no harm");
        now.rules.choose(Rounds, 0);
        modernmenu::rulesForList(list, now);
        check(list.list[0].bots && !list.list[2].bots, "with bots where they were");
        check(list.list[0].minutes == 20 && list.list[0].botCount == bots && list.list[2].rules[Vehicles] == OnFoot && list.list[2].botCount == 5
                  && list.list[2].map == "GreatWall" && list.list[2].rules[Rounds] == 2, "the same rules for all, and the bots of each");
        modernmenu::dropFromList(list, 0);
        check(list.edited == 0, "still the shown one");
        modernmenu::dropFromList(list, 0);
        modernmenu::dropFromList(list, 9);
        check(list.edited == -1 && list.list.size() == 1 && list.list[0].map == "GreatWall", "taken out of the list");
        for (int i = 0; i < 100; ++i)
            modernmenu::addToList(list, now);
        check(list.list.size() == modernmenu::kLongestList, "a list has an end");
    }
    modernmenu::dropMatch(matches, "Deux");
    check(matches.saved.size() == 1, "one saved match less");

    if (!s_failed)
        std::printf("match rules: all checks passed\n");
    return s_failed ? 1 : 0;
}
