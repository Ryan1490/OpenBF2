// [CHOSEN, not recovered] The rules that a player chooses on the page of Menu/Modern for a match on his own computer:
// how good the bots of each side are and how many each side has, which vehicles there are, who heals and so on.
// docs/match-rules.md
//
// This half is plain values, without the engine: Code/Tests/match_rules.cpp. MatchRulesEngine.cpp puts them to work.

#ifndef GAME_MATCHRULES_H
#define GAME_MATCHRULES_H

#include "Functions/FunctionBook.h"

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace matchrules {

// The order is that of the text: new ones go to the end.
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
    Commander,                  // of the bots, docs/bot-commander.md: 0 none of ours; 1 proposes, 2 fills in, 3 decides beside a player at the post; -1: as the mod has it
    Jammer,                     // whether a commander has the drone that jams, where no file of the mod speaks of one (docs/command-assets.md)
    Paradrop,                   // likewise the men out of the sky
    RuleCount
};
enum Brains { ModBrain, BotBrain, OriginalBots };
enum Healing { ModHealing, NoHealing, HealPlayers, HealEveryone };
enum Allowed { EveryVehicle, NoAircraft, NoArmour, OnFoot };
enum Weathers { MapWeather, ChangingWeather, FirstWeather };
enum MixedKits { ModKits, ClassKits, ArmyKits, AllKits };
enum Unlocking { NoUnlocks, AllUnlocks, CareerUnlocks };
enum Looking { UntilBack = 99 };
enum Watching { OverTheDish, AlwaysWatching, NeverWatching };      // when the cameras of the mates can be looked through

struct Offer
{
    const char*      name;                  // of its text on the page: "rule.<name>"
    int              standard;
    std::vector<int> values;                // from the lowest
};
const Offer& offer(Rule rule);

// The next value that is offered, `by` places further; the first or the last one at the end.
int stepped(Rule rule, int value, int by);

struct Rules
{
    int value[RuleCount];

    Rules();                                // the standard ones
    int& operator[](Rule rule) { return value[rule]; }
    int  operator[](Rule rule) const { return value[rule]; }
    bool operator==(const Rules& other) const;
};

int viewSeconds(const Rules& rules);        // of KillerView, as openbf2.combat.killerView has them

// Those of the bots, which are kept for each map; the others are for the match.
bool ofBots(Rule rule);

// Digits, '-' and '_' only. What is missing or not offered comes back as the standard value.
std::string textOf(const Rules& rules);
Rules       rulesOf(const std::string& text);

// `kind` is one of mapinfo::kindOf. Boats stay always: a side that begins on a ship has no other way to the land.
bool removes(int allowed, const std::string& kind);

// Console lines for after the level's own scripts, which else have the last word. `count` below 0: the level's number. `open`:
// others can join, and each who does takes the place of a bot; the player of this computer takes none.
// What a match wants of the functions that the mod has (Game/Functions); what the mod does not have stays away all the same.
struct Wanted { functions::Id id; double value; };
std::vector<Wanted> functionsOf(const Rules& rules);

std::vector<std::string> linesOf(const Rules& rules, bool bots, int count, bool open = false);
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
};
Defaults defaultsOf(const std::string& scripts);

// For PlayerManager::getTeamToAddPlayer.
void weightsOf(const Rules& rules, float& one, float& two);

} // namespace matchrules
} // namespace hfe
} // namespace dice

#endif // GAME_MATCHRULES_H
