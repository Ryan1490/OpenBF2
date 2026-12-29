#pragma once
// [CHOSEN, not recovered] docs/bot-commander.md: the commander of a side under aiSettings.commanderSystem Advanced.
//
// He knows what his side has (squads, assets, installations, what has been seen of the enemy), gives each squad a mission,
// follows it to its end and says why he does what he does (Commander.log). A player's word comes before his: that of the
// commander, that of the leader for his squad, and what that leader tells one of his bots. The orders are the shipped
// ones too, so everybody sees them on his map, whatever he plays with.
//
// The post itself is held by a bot of the side when no player wants it: near an installation, in no squad.

#include <string>

#include "BrainContracts.h"
#include "CommandRules.h"

namespace dice {
namespace hfe {
namespace command { class IDesk; }
namespace ai {

class Bot;
class Information;
class BotMain;

namespace brain {

command::IDesk* desk();
bool commands(int side);                    // the layer is on: the shipped strategy leaves the squads alone
void thinkCommanders();                     // once a frame
void forgetCommanders();                    // a new map
void endRound();                            // the game has taken the post from everybody

// What a squad, or one bot, has been told, whoever told it.
struct Told
{
    Mission mission;
    int goal = -1;                          // the objective, -1 for a mere place
    int rank = RankBrain;
};
const Told* toldOf(Bot* bot);               // his own order, else that of his squad; 0 without one
bool isOnHisOwn(Bot* bot);                  // he has an order of his own, or the post: he is not with his squad
bool isPosted(Bot* bot);                    // he is the commander
void cannotReach(Bot* bot);                 // no way leads to where he has been told to go
// The leader is a player who has been dead or gone for a while: his bots go on by themselves until he is back.
bool isLeaderAway(int side, int squad);

// A squad asks for an asset (command::Asset), by the shipped request. True: he takes care of it, also of a refusal.
bool asksCommander(int side, int squad, int asset, const Vec3& at);
int roleOf(Bot* bot);                       // the kit he is to come back with, -1 for his own choice
bool isOrdered(Bot* bot, MissionKind kind); // his squad is to do that, or he is
// The object of the mission is as it was wanted, or cannot be: by whoever works on it.
void works(Bot* bot, bool done, const char* why);

// His leader wants him to keep a place, or to stay with him: he does not go and get into that by himself, unless his leader sits in it. 0: into anything.
bool keepsOff(Bot* bot, Information* vehicle);
// He is to come along with his leader and sits at something that stays where it is, a mortar or a machine gun: he gets up.
// Or he is sent somewhere else.
bool leavesPost(Bot* bot);
// A bot who is to ride with his leader: into a seat beside him, or into something close to him that has room.
bool mountTask(BotMain* bot, Task& task);
unsigned int boardsWhich(Bot* bot);         // the vehicle that his leader has sent him into, by its handle; kNobody: none

// aiSettings.command <player | -side> <words of an order>, see CommandLink.h.
std::string commandLine(int who, const std::string& line);

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
