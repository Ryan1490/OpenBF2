// [CHOSEN, not recovered] docs/bot-soldiers.md, "The pose": what of it needs no engine. Tested by
// Code/Tests/cover_pose_rules.cpp.
#ifndef GAME_OBJECTS_GAME_COVERPOSERULES_H
#define GAME_OBJECTS_GAME_COVERPOSERULES_H

#include <cmath>
#include <vector>

namespace dice {
namespace hfe {
namespace coverpose {

const float kLeanDegrees = 21.0f;           // of the shoulders, over three bones of the spine
const float kGunUp = 52.0f, kGunDown = 34.0f;
const float kHipDegrees = 58.0f;
const float kHipShift = 0.07f;              // metres the hips go with it

// A spring without a swing: where it is after `seconds`, `quick` the rate at which it gets there.
struct Eased
{
    float at = 0.0f, speed = 0.0f;

    void go(float to, float seconds, float quick)
    {
        while (seconds > 0.0f)
        {
            const float step = seconds < 0.02f ? seconds : 0.02f;
            speed += (quick * quick * (to - at) - 2.0f * quick * speed) * step;
            at += speed * step;
            seconds -= step;
        }
    }
    bool rests(float to) const { return std::fabs(at - to) < 0.004f && std::fabs(speed) < 0.02f; }
};

// ---- on the wire: a version, a count, then four bytes for each

const unsigned char kPoseVersion = 1;
const unsigned int kPosesAtOnce = 12;       // what the 52 bytes of an event hold

struct Told { unsigned char player; signed char lean, gun, hips; };

inline signed char packed(float value)
{
    value = value < -1.0f ? -1.0f : value > 1.0f ? 1.0f : value;
    return static_cast<signed char>(value * 100.0f + (value < 0.0f ? -0.5f : 0.5f));
}
inline float unpacked(signed char value) { return value < -100 ? -1.0f : value > 100 ? 1.0f : value * 0.01f; }

inline unsigned int writePoses(const std::vector<Told>& all, std::size_t from, unsigned char* out)
{
    unsigned int count = 0;
    out[0] = kPoseVersion;
    for (std::size_t i = from; i < all.size() && count < kPosesAtOnce; ++i, ++count)
    {
        unsigned char* const one = out + 2 + count * 4;
        one[0] = all[i].player;
        one[1] = static_cast<unsigned char>(all[i].lean);
        one[2] = static_cast<unsigned char>(all[i].gun);
        one[3] = static_cast<unsigned char>(all[i].hips);
    }
    out[1] = static_cast<unsigned char>(count);
    return 2 + count * 4;
}

inline bool readPoses(const unsigned char* in, std::vector<Told>& all)
{
    if (in[0] != kPoseVersion || in[1] > kPosesAtOnce)
        return false;
    for (unsigned int i = 0; i < in[1]; ++i)
    {
        const unsigned char* const one = in + 2 + i * 4;
        const Told told = {one[0], static_cast<signed char>(one[1]), static_cast<signed char>(one[2]), static_cast<signed char>(one[3])};
        all.push_back(told);
    }
    return true;
}

} // namespace coverpose
} // namespace hfe
} // namespace dice

#endif
