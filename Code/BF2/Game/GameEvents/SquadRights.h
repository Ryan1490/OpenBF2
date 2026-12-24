// Who may change a squad, which orders exist and how often a client may ask: the rules alone,
// without the engine. SquadEvents.h ties them to it, Code/Tests/squad_rights.cpp tests them.
// [CHOSEN, not recovered] Retail fixes "The server checks who asks for a squad change", "Squad
// orders outside the game's tables are dropped" and "The server limits how often a client asks for
// squad changes" (docs/retail-fixes.md).
#ifndef GAME_GAMEEVENTS_SQUADRIGHTS_H
#define GAME_GAMEEVENTS_SQUADRIGHTS_H

namespace dice {
namespace hfe {
namespace squadrights {

// The player behind a connection, as the server knows him. Rules take a null pointer for a connection
// that has no player.
struct Sender
{
    int  id;
    int  team;
    int  squad;
    bool leads;                                 // that squad
};

// A player leaves by himself, whatever squad the message names; the leader of `squad` removes others.
bool mayRemove(const Sender* sender, int connectionId, int team, int squad, int playerId);

// The leader invites and takes an invitation back; the player who was invited declines.
bool mayInvite(bool senderLeads, int connectionId, int playerId, bool invite);

// A member takes the lead while nobody has it (`leader` -1) or a bot does.
bool mayLead(const Sender* sender, int team, int squad, int leader, bool leaderIsBot);

// The order kinds of IssueSquadOrderEvent.
enum { kSquadOrder = 0, kCommanderOrder = 1, kRequest = 2 };

// Whether the game has this order. `hasTarget`: it names an object, not a place.
bool isKnownOrder(int kind, int orderId, bool hasTarget);

// What one client may still ask for. Refills with time up to kBurst.
class Allowance
{
public:
    enum { kBurst = 80, kPerSecond = 10 };      // a leader who invites a whole team of 64 sends 63 at once

    Allowance() : m_left(kBurst), m_last(0.0), m_started(false) {}
    bool take(double now);                      // seconds

private:
    double m_left;
    double m_last;
    bool   m_started;
};

} // namespace squadrights
} // namespace hfe
} // namespace dice

#endif // GAME_GAMEEVENTS_SQUADRIGHTS_H
