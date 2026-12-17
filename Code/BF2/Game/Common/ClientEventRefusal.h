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

} // namespace hfe
} // namespace dice

#endif // GAME_COMMON_CLIENTEVENTREFUSAL_H
