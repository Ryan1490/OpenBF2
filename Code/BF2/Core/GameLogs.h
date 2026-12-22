// [CHOSEN, not recovered] docs/navmesh.md.
#pragma once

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

} // namespace hfe
} // namespace dice
