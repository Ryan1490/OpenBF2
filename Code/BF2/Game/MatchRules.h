// [CHOSEN, not recovered] The rules that a player chooses on the page of Menu/Modern for a match on his own computer:
// how good the bots of each side are and how many each side has, which vehicles there are, who heals and so on.
// docs/match-rules.md
//
// This half is plain values, without the engine: Code/Tests/match_rules.cpp. MatchRulesEngine.cpp puts them to work.

#ifndef GAME_MATCHRULES_H
#define GAME_MATCHRULES_H

#include "Functions/FunctionBook.h"

#include <map>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace matchrules {

// The order is that of the numbers in a text of before the rules had names: new ones go to the end.
enum Rule
{
    LevelOne, LevelTwo,         // of the bots of a side: 0 to 4; -1: the mod's
    Brain,                      // enum Brains
    Share,                      // percent of the bots that are on side 1
    SpawnTime,                  // seconds
    DownTime, StartDelay,       // seconds; -1: the server's
    Rounds,                     // 0: no end
    HurtSoldiers, HurtVehicles, BlastSoldiers, BlastVehicles, Mines,    // whether they hurt one's own side
    Regen, RegenSpeed,          // enum Healing; percent
    Vehicles, VehicleDelay,     // enum Allowed; percent
    Realistic,                  // no mark on a hit, no view from outside
    Range,                      // percent of what the bots' weapons reach in the mod and in the level
    Weather,                    // enum Weathers, or FirstWeather and one of weather::Kind (Weather/Weather.h)
    Kits,                       // enum Mixing of Kits/KitLists.h: what a player may exchange in his kit
    IdleLeader,                 // seconds until a leader who does nothing may be replaced; 0: never (Squads/SquadRules.h)
    WaitFrom,                   // the wait for the next life begins when he falls (0, retail) or when he is dead (1)
    Unlocks,                    // enum kits::Unlocks of Kits/KitEngine.h: who has what the mod unlocks
    FreeCamera,                 // whether the dead may look around with the free camera; never in a realistic match
    KillerView,                 // seconds that they may look at who has killed them, 0: not at all, UntilBack; never in a realistic match
    DamageNumbers,              // whether who hits somebody is told how much it was (docs/combat.md)
    Waves,                      // seconds between two waves in which dead bots come back, 0: each after his own wait (docs/bot-waves.md)
    Plans,                      // whether a commander can let a plan of several steps run (docs/battle-plan.md)
    LostFlag,                   // whether what stands at a flag that a side has lost still serves it (docs/commander.md)
    CommandRange,               // metres that a commander may go from what stands of his, 0: as far as he likes
    MateCameras,                // enum Watching
    Commander,                  // of the bots, docs/bot-commander.md: 0 none of ours; 1 proposes, 2 fills in, 3 decides beside a player at the post
    KillerPanel,                // whether the dead read who has killed them, with what, from how far and how much life he has left; never in a realistic match
    SquadMarks,                 // seconds that what a man points at is known to his squad, bots as well, 0: he cannot (docs/squads.md)
    MissileWarning,             // whether a crew is told where the missile is that follows it (docs/combat.md)
    BotGuns, BotDrones, BotScans, BotMen,       // seconds between two of these that the commander of the bots uses by himself; -1: none (docs/bot-commander.md)
    // What comes after the weather of the beginning (docs/weather.md, openbf2.weather.then), six in all. How long each of them stays: minutes; below 0: until a side
    // is down to so many percent of its tickets; 0: till the round ends, and none comes after it. The next: AllAnew, or as Weather from FirstWeather on.
    WeatherNext, WeatherWhen,   // the second one, and how long the first one stays
    WeatherStays, WeatherAgain, // not used any more: a match that was saved before has its numbers in this order
    ViewShakes,                 // whether the view shakes by the components of the mod (docs/camera-shake.md)
    Stuns,                      // whether its bombs stun who is close (docs/stun.md)
    HitJolts,                   // whether a hit throws the view and the weapon (docs/stun.md)
    Suppression,                // whether rounds that pass close press (docs/suppression.md)
    WeatherFor2, Weather3, WeatherFor3, Weather4, WeatherFor4, Weather5, WeatherFor5, Weather6,
    Radars,                     // whether the radars are as the mod has set them, or all as in the original game (docs/ability-radar.md)
    // A new one goes here, at the end: a match that was saved before has numbers alone, in this order.
    RuleCount
};
enum Brains { ModBrain, BotBrain, OriginalBots };
enum Healing { ModHealing, NoHealing, HealPlayers, HealEveryone };
enum Allowed { EveryVehicle, NoAircraft, NoArmour, OnFoot };
enum Weathers { MapWeather, ChangingWeather, FirstWeather };
const int AllAnew = 1;              // of the weathers that come later: it all begins again
// Of the weathers of a match, the first one is 0: which it is, and how long it stays. RuleCount: there is none.
Rule weatherAt(int place);
Rule weatherFor(int place);
enum MixedKits { ModKits, ClassKits, ArmyKits, AllKits };
enum Unlocking { NoUnlocks, AllUnlocks, CareerUnlocks };
enum Looking { UntilBack = 99 };
enum Watching { OverTheDish, AlwaysWatching, NeverWatching };      // when the cameras of the mates can be looked through

struct Defaults;

struct Offer
{
    const char* name;                       // of its text on the page, "rule.<name>", and of its values in ModernMenu/contents.con
    int         standard;                   // what counts where nobody says anything
    int         least, most;                // what the game can do with
    const char* line;                       // what the mod has to have a line for, "openbf2.command.plans"; empty: nothing
    const char* file;                       // where that line stands
};
const Offer& offer(Rule rule);
int          ruleNamed(const std::string& name);        // -1: there is none
// A value as ModernMenu/contents.con writes it: a number, or the word for it, "noAircraft". What nobody knows is the standard one.
int          valueOf(Rule rule, const std::string& word);

// What a player has chosen. The rest is as the mod, the level and the server have it: a match does not touch it.
struct Rules
{
    int  value[RuleCount];                  // the standard one of what is not chosen
    bool chosen[RuleCount];
    std::map<std::string, int> own;         // the rules that a mod has added to the page: docs/match-rules.md

    Rules();
    int  operator[](Rule rule) const { return value[rule]; }
    void choose(Rule rule, int to);         // within what the game can do with
    void leave(Rule rule);                  // as the mod has it, again
    bool operator==(const Rules& other) const;
};

// Those of the bots, which are kept for each map; the others are for the match.
bool ofBots(Rule rule);

// "spawnTime=5_regen=2": what is chosen, with its name. What nobody knows here is kept out, and the text of before, numbers alone, is still read:
// in it only what was not the standard value counts as chosen.
std::string textOf(const Rules& rules);
Rules       rulesOf(const std::string& text);

// `kind` is one of mapinfo::kindOf. Boats stay always: a side that begins on a ship has no other way to the land.
bool removes(int allowed, const std::string& kind);

// What a match wants of the functions that the mod has (Game/Functions); what the mod does not have stays away all the same.
struct Wanted { functions::Id id; double value; };
std::vector<Wanted> functionsOf(const Rules& rules);

// Console lines for after the level's own scripts, which else have the last word. `count` below 0: the level's number. `open`:
// others can join, and each who does takes the place of a bot; the player of this computer takes none. `mod`: what the mod and the level
// say; a system of the bots for which they have no line is not turned on.
std::vector<std::string> linesOf(const Rules& rules, bool bots, int count, bool open, const Defaults& mod);
// For before the scripts of the next match: the engine's own values, where a mod may leave them unsaid.
std::vector<std::string> linesToUndo();

// What suits a layout, out of its own scripts.
struct Ground
{
    Ground() : size(16), flags(0), metres(0.0), ranges(false) { held[0] = held[1] = 0; }

    int    size, flags, held[2];            // `held`: the flags of side 1 and side 2 at the start
    double metres;                          // the width of the combat area; 0: not known
    bool   ranges;                          // it sets the ranges of the weapons itself
};
struct Advice { int count, share, level, range; };
Advice adviceFor(const Ground& ground);

// What the scripts of the mod and of the level say where the player has chosen nothing; `scripts` is all of them, in the order in
// which they run.
struct Defaults
{
    Defaults() : bots(-1), brain(OriginalBots) { level[0] = level[1] = -1; }

    int bots;                               // -1: as many as the size of the layout
    int level[2];                           // of each side, 0 to 4; -1: not told
    int brain;                              // BotBrain or OriginalBots
    std::map<std::string, std::string> said;        // "openbf2.command.plans" and the last word for it: each line that a rule can need
    bool has(const std::string& line) const;        // in any case of its letters
};
Defaults defaultsOf(const std::string& scripts);

// Whether there is anything to set there: the mod or the level has the line that the rule needs.
bool isThere(Rule rule, const Defaults& mod);
// What the rule is as long as the player leaves it alone; -1: not told, for the skill of the bots and for the times of the server.
int ofMod(Rule rule, const Defaults& mod);

// For PlayerManager::getTeamToAddPlayer.
void weightsOf(const Rules& rules, float& one, float& two);

} // namespace matchrules
} // namespace hfe
} // namespace dice

#endif // GAME_MATCHRULES_H
