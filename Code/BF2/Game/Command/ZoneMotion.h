// [CHOSEN, not recovered] docs/command-assets.md, "Drones". Where a craft that flies along a way, or with a squad, is between two news of the server: these come twice in a second and
// in whole steps of some metres, and a circle that went from one to the next came by leaps. It goes on as the server says that it goes; from one that does not say so, as fast as it
// has been seen to go. What the news corrects is made up for in a moment, and not at one stroke. No engine in it: Code/Tests/zone_motion.cpp.
#ifndef GAME_COMMAND_ZONEMOTION_H
#define GAME_COMMAND_ZONEMOTION_H

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {
namespace command {
namespace motion {

const double kMakesUp = 0.8;                // seconds: an error is down to a third by then
const double kSilent = 1.1;                 // without news for so long it no longer goes on: it stands there
const double kElsewhere = 90.0;             // metres: that is another place, and no way

struct Track
{
    double at[2] = { 0.0, 0.0 }, speed[2] = { 0.0, 0.0 };       // as reckoned, when the last news came
    double aside[2] = { 0.0, 0.0 };                             // how far from there it was shown then
    double since = -1.0;                                        // when that was; below 0: there has been none
};

// What is shown now.
inline void where(const Track& one, double time, double& x, double& z)
{
    const double gone = (std::max)(0.0, time - one.since), on = (std::min)(gone, kSilent), fades = std::exp(-gone / kMakesUp);
    x = one.at[0] + one.speed[0] * on + one.aside[0] * fades;
    z = one.at[1] + one.speed[1] * on + one.aside[1] * fades;
}

// goes: metres a second to the east and to the north; null: the server does not say.
inline void news(Track& one, double x, double z, const double* goes, double time)
{
    const double told[2] = { x, z }, gone = time - one.since;
    double shown[2] = { x, z };
    if (one.since >= 0.0 && gone >= 0.0)
        where(one, time, shown[0], shown[1]);
    if (one.since < 0.0 || gone < 0.0 || std::hypot(x - shown[0], z - shown[1]) > kElsewhere)
    {
        one = Track();
        for (int i = 0; i < 2; ++i)
        {
            one.at[i] = told[i];
            one.speed[i] = goes ? goes[i] : 0.0;
        }
        one.since = time;
        return;
    }
    if (!goes && gone < 0.05)               // the same news once more
        return;
    const double on = (std::min)(gone, kSilent);
    for (int i = 0; i < 2; ++i)
    {
        const double reckoned = one.at[i] + one.speed[i] * on, off = told[i] - reckoned;
        one.at[i] = goes ? told[i] : reckoned + 0.5 * off;
        one.speed[i] = goes ? goes[i] : one.speed[i] + 0.3 * off / (std::max)(0.35, on);
        one.aside[i] = shown[i] - one.at[i];
    }
    one.since = time;
}

} // namespace motion
} // namespace command
} // namespace hfe
} // namespace dice

#endif
