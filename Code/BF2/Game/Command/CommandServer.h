#pragma once
// [CHOSEN, not recovered] docs/bot-commander.md: the command of a team, server side. See CommandDesk.h. What follows is
// asked by the shipped squad manager, one line each, and answers as the original does unless commanderSystem is Advanced.

#include <set>

#include "CommandDesk.h"
#include "Reach.h"

#include <string>

namespace dice {
namespace hfe {
namespace command {

IDesk* desk();
bool serves();                              // commanderSystem is Advanced

// The squad is full and he is a player: a bot gives him his place. False: nobody can, or he is a bot himself.
bool makesRoom(int team, int squad, int player);
// Who leads when the leader has gone: a player before a bot, else `first`.
int leaderAmong(const std::set<int>& members, int first);
// He has just got into that squad. A bot whom a leader wanted to keep has another one now.
void hasJoined(int team, int squad, int player);
// A leader who is a player has called this bot: he stays, until that leader sends him away.
void called(int bot);
void pointedAt(int team, int squad, const Vec3& at, int kind);      // docs/squads.md, "Marks"
// A player asks for the post that a bot holds: it is his at once.
bool takesOver(int team, int player);
// A vote against a bot at the post: whoever starts it gets the post, there is nothing to vote about.
bool endsVote(int caster, int target);

// docs/commander.md. Every step of the server, with bots or without: what stands, what is lost, how far away the commander is, and what the players hear of it.
void follow();
void roundBegins();

// How far from what stands of his a commander has everything, and a radio. openbf2.command.range, .linkRange, in metres; 0: no limit, as in the original game.
const ReachRule& reachRule();
// Whether that side may use it now from where its commander is: asked for what a player wants, on the server. enum Asset
bool mayUse(int team, int asset);
// One of what an asset needs ("uav", "satellite", "guns"; empty: nothing) stands and serves that side.
bool postServesFor(int team, const std::string& needs);

// docs/cameras.md: whether a commander looks through the cameras of his side. openbf2.command.cameras 0: as long as a satellite dish of his stands and he is
// at his post (a map without one has none); 1: always; 2: never.
bool seesCameras(int team);
bool squadSees(int team);                       // the same for who waits to come back to his squad, wherever the commander is

bool isInside(const Vec3& at);                  // of where one may fight on this level

void received(int connection, const unsigned char* data, unsigned int size);        // a kOrderBlock

} // namespace command
} // namespace hfe
} // namespace dice
