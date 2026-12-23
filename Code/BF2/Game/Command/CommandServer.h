#pragma once
// [CHOSEN, not recovered] docs/bot-commander.md: the command of a team, server side. See CommandDesk.h. What follows is
// asked by the shipped squad manager, one line each, and answers as the original does unless commanderSystem is Advanced.

#include <set>

#include "CommandDesk.h"

namespace dice {
namespace hfe {
namespace command {

IDesk* desk();
bool serves();                              // commanderSystem is Advanced

// The squad is full and he is a player: a bot gives him his place. False: nobody can, or he is a bot himself.
bool makesRoom(int team, int squad, int player);
// Who leads when the leader has gone: a player before a bot, else `first`.
int leaderAmong(const std::set<int>& members, int first);
// He has just got into that squad: a player does not follow a bot.
void hasJoined(int team, int squad, int player);
// A player asks for the post that a bot holds: it is his at once.
bool takesOver(int team, int player);
// A vote against a bot at the post: whoever starts it gets the post, there is nothing to vote about.
bool endsVote(int caster, int target);

// docs/cameras.md: a satellite dish of that side stands. A map without one has no cameras for a commander.
bool seesCameras(int team);

void received(int connection, const unsigned char* data, unsigned int size);        // a kOrderBlock

} // namespace command
} // namespace hfe
} // namespace dice
