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
// network can join; else the server has a password that nobody knows. The player of this computer needs none.
void choose(const Rules& rules, bool bots, int count, bool open);

// The maps that follow each other, each with its own rules: levelBegins takes those of the map that comes. After choose().
struct Planned
{
    std::string level, mode;
    int         size;
    Rules       rules;
    int         count;                  // of bots; -1: what the map says
    int         minutes, tickets;       // 0: no limit; percent
};
void plan(const std::vector<Planned>& maps);
void serverStarts();                    // just before the server tells the network its password
int  planned();                         // which of them is played, from 0; -1: there is no list
void forget();                          // another match, or somebody else's server
const Rules* chosen();                  // null: none

void levelBegins(bool server);          // before the mod's scripts
void levelScriptsRan();                 // after GamePlayObjects.con: a level can set the number of bots there

void  weightSides(float& one, float& two);                                                     // for the next bot
bool  leavesOut(const std::string& vehicle, const world::IObjectTemplate* objectTemplate);     // not in this match
float rangeShare();                                                                            // of what a bot's weapon reaches
float delayShare(const std::string& vehicle, const world::IObjectTemplate* objectTemplate);    // of the time until it is back

} // namespace matchrules
} // namespace hfe
} // namespace dice

#endif // GAME_MATCHRULESENGINE_H
