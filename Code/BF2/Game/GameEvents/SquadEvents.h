// What the squad and commander events share on the server: the player behind a connection, how often a
// client may ask, and who receives an order. The rules themselves are in SquadRights.h.
// [CHOSEN, not recovered] docs/retail-fixes.md, the entries that SquadRights.h names and "Squad orders
// go to their own team only".
#ifndef GAME_GAMEEVENTS_SQUADEVENTS_H
#define GAME_GAMEEVENTS_SQUADEVENTS_H

#include "SquadRights.h"

namespace dice {
namespace hfe {

class GameEvent;

namespace squadevents {

// The player of a connection, or null: `sender` is filled, then its address returned.
const squadrights::Sender* senderOf(int connectionId, squadrights::Sender& sender);

// Whether an event from a client runs. Only squad and commander requests are counted; call it for
// events off the wire alone, since the server and the bots run the same events themselves.
bool mayRun(int connectionId, int eventType);

// Whether this player is the one the team's command is being offered to.
bool isAskedToCommand(int team, int playerId);

// To the players of a team and to a demo being recorded. Takes over the caller's reference.
void sendToTeam(int team, GameEvent* event);

// The orders and requests of a squad as they stand, to a player who has just joined it; those of
// every squad, to a player who has just taken the team's command.
void sendOrders(int connectionId, int team, int squad);
void sendTeamOrders(int connectionId, int team);

} // namespace squadevents
} // namespace hfe
} // namespace dice

#endif // GAME_GAMEEVENTS_SQUADEVENTS_H
