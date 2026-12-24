// Reports a game event that a server refuses because a remote peer sent it where retail would end
// the process or read outside its tables.
// [CHOSEN, not recovered] Retail fix "The server drops game events that a client may not send or
// that name entries outside its tables" (docs/retail-fixes.md).
#ifndef GAME_COMMON_CLIENTEVENTREFUSAL_H
#define GAME_COMMON_CLIENTEVENTREFUSAL_H

#include <cstdio>

namespace dice {
namespace hfe {

// Writes one stderr line the first time a call site refuses an event; later refusals at the same
// site are silent. `reported` is the call site's own flag. The line goes to stderr because Debug
// types other than Log and Info end the process, and BF2Log may not be available.
inline void reportRefusedClientEvent(bool& reported, const char* site, const char* reason,
                                     int connectionId, int value)
{
    if (reported)
        return;
    reported = true;
    std::fprintf(stderr,
                 "[CHOSEN, not recovered] %s: refused from connection %d (%s, value %d); "
                 "further refusals at this site are not reported\n",
                 site, connectionId, reason, value);
    std::fflush(stderr);
}

// Whether a client posts this event into the server's event manager with PostRemoteEvent: the steps of
// joining, of a reset and of rendering light maps, the choice of team, kit and spawn group, giving up
// (ECNetwork, 6), and a squad leader's answer to who wants to join (ECHud, 2). None of them is delayed.
// The other events of these and of all other categories are the server's own, but for the hello of a client of ours
// (OpenBF2Channel.h, MSG_HELLO): without it the server tells it nothing of the damage of vehicles.
// [CHOSEN, not recovered] Retail fix "The server posts only the remote events that a client sends"
// (docs/retail-fixes.md).
inline bool isClientRemoteEvent(int category, unsigned int eventId, float delay)
{
    if (delay > 0.0f)
        return false;
    if (category == 2)
        return eventId == 18 || eventId == 19;
    if (category == 7)
        return eventId == 0;
    if (category != 6)
        return false;
    switch (eventId)
    {
    case 2: case 4: case 5:                      // loaded, has the database, has been reset
    case 6: case 7: case 8:                      // spawn group, team, kit
    case 12:                                     // gives up
    case 14: case 15: case 16:                   // a light map node
        return true;
    default:
        return false;
    }
}

// Whether an event that names a player comes from him. Retail believes whatever name it reads.
// [CHOSEN, not recovered] Retail fix "A client speaks for its own player only" (docs/retail-fixes.md).
inline bool speaksForHimself(bool& reported, const char* site, int connectionId, int playerId)
{
    if (connectionId == playerId)
        return true;
    reportRefusedClientEvent(reported, site, "speaks for another player", connectionId, playerId);
    return false;
}

// Whether what a client sends as a place is one. Every comparison with not-a-number is false, so such a place passes the checks
// that keep a tool, a shell or an object on the map. [CHOSEN, not recovered] Retail fix "A place that a client sends is a number".
inline bool isPlace(float x, float y, float z = 0.0f)
{
    const float limit = 1.0e6f;
    return x > -limit && x < limit && y > -limit && y < limit && z > -limit && z < limit;
}

} // namespace hfe
} // namespace dice

#endif // GAME_COMMON_CLIENTEVENTREFUSAL_H
