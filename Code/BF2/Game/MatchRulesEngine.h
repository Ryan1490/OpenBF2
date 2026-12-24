// [CHOSEN, not recovered] docs/match-rules.md. The chosen rules in the engine; without any, nothing here does a thing.

#ifndef GAME_MATCHRULESENGINE_H
#define GAME_MATCHRULESENGINE_H

#include "MatchRules.h"

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace world { class IObjectTemplate; }
namespace matchrules {

// For the match that the player has just asked for, and those that follow it on the same server. `open`: other computers of the
// network see it and can join.
void choose(const Rules& rules, bool bots, int count, bool open);
// This computer alone: the server listens to 127.0.0.1, answers no search for servers, and has a password that nobody knows.
bool closed();

// The maps that follow each other, each with its own rules: levelBegins takes those of the map that comes. After choose().
struct Planned
{
    std::string level, mode;
    int         size;
    Rules       rules;
    int         count;                  // of bots; -1: what the map says
    int         minutes, tickets;       // 0: no limit; percent
    bool        bots;
    std::string drops;                  // the vehicles of the commanders, write() of Command/DropList.h; empty: as the map has them
    std::string without;                // what the commanders do not have in it, "drone,jammercontrolobject"
    Defaults    mod;                    // what the mod and the level have a line for
};
void plan(const std::vector<Planned>& maps);
void serverStarts();                    // just before the server tells the network its password
int  planned();                         // which of them is played, from 0; -1: there is no list
void forget();                          // another match, or somebody else's server
const Rules* chosen();                  // null: none

void mapBegins();                       // before the server asks whether the map has bots
void levelBegins(bool server);          // before the mod's scripts
void levelScriptsRan();                 // after GamePlayObjects.con: a level can set the number of bots there

int   serverStandard(Rule rule);        // seconds of DownTime or StartDelay in the server's own file; -1: another rule
void  weightSides(float& one, float& two);                                                     // for the next bot
bool  leavesOut(const std::string& vehicle, const world::IObjectTemplate* objectTemplate);     // not in this match
std::string kindOfRide(const std::string& vehicle, const world::IObjectTemplate* objectTemplate);              // mapinfo::kindOf, by its name and by its files
bool  removesRide(const std::string& vehicle, const world::IObjectTemplate* objectTemplate);   // likewise, for what a commander lets fall
std::string dropsOfMatch();             // Planned::drops of the map that is being loaded
std::string withoutOfMatch();           // and Planned::without
// What the console is told for a rule that a mod has added to the page, "run scripts/night.con #"; by the pages, which have contents.con.
void setOwnLines(std::string (*lineOf)(const std::string& rule));
float rangeShare();                                                                            // of what a bot's weapon reaches
float delayShare(const std::string& vehicle, const world::IObjectTemplate* objectTemplate);    // of the time until it is back

} // namespace matchrules
} // namespace hfe
} // namespace dice

#endif // GAME_MATCHRULESENGINE_H
