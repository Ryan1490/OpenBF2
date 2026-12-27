// [CHOSEN, not recovered] docs/navmesh.md. The logs that this engine writes beside those of the original.
#pragma once

#include <cstdio>
#include <cstdlib>

namespace dice {
namespace hfe {

// Whether this process writes the logs of a game. One that only makes navigation meshes leaves those of the player's last game alone, or of
// the one that is being played meanwhile.
inline bool writesGameLogs()
{
    static const bool writes = !std::getenv("OPENBF2_NO_GAME_LOGS");
    return writes;
}

// No log grows beyond this: a server runs for weeks, and the busiest of them would fill 600 MB a day.
const long kMostOfLog = 48L << 20;

// Whether one more line may go into it.
inline bool logHasRoom(std::FILE* file)
{
    return file && std::ftell(file) < kMostOfLog;
}

// Behind each line. The last one says why there are no more.
inline void endLogLine(std::FILE* file)
{
    std::fputc('\n', file);
    if (!logHasRoom(file))
        std::fputs("==== this file is full\n", file);
    std::fflush(file);
}

} // namespace hfe
} // namespace dice
