// [CHOSEN, not recovered] Marks the client's prediction replay (GameClient::handleControlObjectState),
// so visual-only state that the replay does not roll back is not advanced twice for one tick. No
// retail image has this flag. It is set and read on the main thread only.

#ifndef CORE_PREDICTIONREPLAY_H
#define CORE_PREDICTIONREPLAY_H

namespace dice {
namespace hfe {
namespace prediction_replay {

/// True while the client re-simulates acknowledged ticks.
inline bool& active()
{
    static bool value = false;
    return value;
}

/// [TEMP] Ticks re-simulated since the sound log last read it (SoundVelocity.log, test/aix-son only).
inline int& replayedTicks()
{
    static int value = 0;
    return value;
}

} // namespace prediction_replay
} // namespace hfe
} // namespace dice

#endif // CORE_PREDICTIONREPLAY_H
