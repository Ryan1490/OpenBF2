// [CHOSEN, not recovered] Report line for the AIDLL crash guards. Retail uses these values unchecked.
// A guard that skips silently would hide the root cause, so each guard that fires writes one
// "[guard]" line to stderr: the guard site, what was missing, the bot when known, a value (a handle
// or an index, or -1), a world position when the site has one (pos=x/y/z), the hit count and the
// callers (from=, Windows only). Each site reports its first 5 hits, then every 100th.
// docs/retail-fixes.md: "The AI library survives missing objects and out-of-range lookups".

#ifndef AI_AIDLL_AI_MAIN_AIGUARDLOG_H
#define AI_AIDLL_AI_MAIN_AIGUARDLOG_H

#include <cstdio>
#include <cstring>
#include <string>

#include "../AIBot/BotMain.h"

namespace dice {
namespace hfe {

namespace Math {
struct Vec3;
} // namespace Math

namespace ai {
namespace guardlog {

// Counts the hit; true when this hit is reported (the first 5, then every 100th).
inline bool count(unsigned int& hits)
{
    ++hits;
    return hits <= 5 || hits % 100 == 0;
}

// Writes one report line. `bot` and `position` may be 0. On Windows the line ends with up to 8
// callers of the guard function (from=), as "name+0xoff" when symbols load, else "module+0xoff".
// Only reported hits pay for it. AIGuardLog.cpp.
void report(const char* site, const char* what, Bot* bot, long long value, unsigned int hits,
            const ::dice::hfe::Math::Vec3* position = 0);

} // namespace guardlog
} // namespace ai
} // namespace hfe
} // namespace dice

// One counter per guard site. `bot` may be 0; `value` is a handle, an index or -1.
#define BF2_AI_GUARD(site, what, bot, value)                                                       \
    do                                                                                             \
    {                                                                                              \
        static unsigned int bf2AiGuardHits = 0;                                                    \
        if (::dice::hfe::ai::guardlog::count(bf2AiGuardHits))                                      \
            ::dice::hfe::ai::guardlog::report(site, what, bot,                                     \
                                              static_cast<long long>(value), bf2AiGuardHits);      \
    }                                                                                              \
    while (false)

// BF2_AI_GUARD with the world position of the failed lookup.
#define BF2_AI_GUARD_AT(site, what, bot, value, position)                                          \
    do                                                                                             \
    {                                                                                              \
        static unsigned int bf2AiGuardHits = 0;                                                    \
        if (::dice::hfe::ai::guardlog::count(bf2AiGuardHits))                                      \
            ::dice::hfe::ai::guardlog::report(site, what, bot, static_cast<long long>(value),      \
                                              bf2AiGuardHits, &(position));                        \
    }                                                                                              \
    while (false)

#endif // AI_AIDLL_AI_MAIN_AIGUARDLOG_H
