// [CHOSEN, not recovered] docs/bot-soldiers.md, "The pose": what of it needs no engine: how he gets into it and what goes over the
// wire. Tested by Code/Tests/cover_pose_rules.cpp. His bones: CoverRig.h.
#ifndef GAME_OBJECTS_GAME_COVERPOSERULES_H
#define GAME_OBJECTS_GAME_COVERPOSERULES_H

#include <cmath>
#include <vector>

namespace dice {
namespace hfe {
namespace coverpose {

const float kClipWall = 0.31f;              // metres behind the man in our clips to the wall he has his back to
const float kPullsBack = 0.55f;             // metres further off than that he still gets to it: his body, not his feet
const float kLeanEyes = 0.30f;              // metres his eyes go to the side when he leans all the way

// From the middle of him to the near side of his gun, metres towards the edge he looks past: it is at his right shoulder, so there is
// less of it to his left. Below 0: on the other side of him.
inline float gunPast(bool left, bool leans) { return leans ? (left ? 0.08f : 0.18f) : left ? -0.23f : 0.13f; }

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
    void put(float to) { at = to; speed = 0.0f; }
    bool rests(float to) const { return std::fabs(at - to) < 0.004f && std::fabs(speed) < 0.02f; }
};

inline float wrappedAngle(float radians) { return std::remainder(radians, 6.2831853f); }

struct Pose
{
    float lean = 0.0f;                      // -1 to his left .. 1 to his right, past the edge of what hides him
    bool wall = false;                      // he has his back to one,
    bool right = false;                     // and looks along it to his right, not to his left
    bool holds = false;                     // his gun up before his chest: at the wall, and from there to its edge, so that it does not
                                            // sweep through it. Not so at the wall: he works at it, a new magazine
    float angle = 0.0f;                     // where that wall faces, in the world, atan2(z, x)
    float metres = 0.0f;                    // from the middle of him to it
};

// What is left of it on a machine without our clips. His gun comes up before his chest from one of them as well.
inline Pose withoutClips(Pose pose)
{
    pose.wall = pose.holds = false;
    return pose;
}

// ---- what a machine shows of it: eased from one into the other

struct Shown
{
    Eased wall, arms, lean, knees;          // 0..1; `knees`: down instead of upright
    bool right = false;
    float angle = 0.0f, metres = kClipWall;

    // `down`: he is on a knee. Another wall, or its other side: away from this one first.
    void go(const Pose& to, bool down, float seconds)
    {
        const bool other = to.wall && (to.right != right || std::fabs(wrappedAngle(to.angle - angle)) > 0.6f);
        if (to.wall && wall.at < 0.03f)
        {
            right = to.right;
            angle = to.angle;
            metres = to.metres;
            knees.put(down ? 1.0f : 0.0f);
        }
        const bool at = to.wall && (!other || wall.at < 0.03f);
        wall.go(at ? 1.0f : 0.0f, seconds, at ? 8.5f : 11.0f);
        if (at)
        {
            const float part = seconds * 7.0f < 1.0f ? seconds * 7.0f : 1.0f;
            angle += wrappedAngle(to.angle - angle) * part;
            metres += (to.metres - metres) * part;
        }
        arms.go(at ? (to.holds ? 1.0f : 0.42f) : to.holds && !to.wall ? 1.0f : 0.0f, seconds, at ? 8.5f : 12.0f);
        lean.go(to.lean, seconds, 9.0f);
        knees.go(down ? 1.0f : 0.0f, seconds, 7.0f);
    }
    bool none() const { return wall.rests(0.0f) && arms.rests(0.0f) && lean.rests(0.0f); }
    // How far his body goes to the wall behind him; his feet, for the game, stay where they are.
    float back() const { const float far = metres - kClipWall; return far < -0.12f ? -0.12f : far > kPullsBack ? kPullsBack : far; }
};

// ---- on the wire: a version, a count, then five bytes for each

const unsigned char kPoseVersion = 2;
const unsigned int kPosesAtOnce = 10;       // what the 52 bytes of an event hold
const unsigned int kPoseBytes = 5;

struct Told
{
    unsigned char player, bits, angle, metres;
    signed char lean;
    bool same(const Told& other) const
    {
        return bits == other.bits && lean == other.lean && (!(bits & 1) || (angle == other.angle && metres == other.metres));
    }
};

// [CHOSEN, not recovered] #22. Rifle-up travel can start before wall
// contact. A late peer needs it too. The side bit alone is not a pose.
inline bool active(const Told& pose) { return (pose.bits & 5) != 0 || pose.lean != 0; }

inline Told told(int player, const Pose& pose)
{
    const float lean = pose.lean < -1.0f ? -1.0f : pose.lean > 1.0f ? 1.0f : pose.lean;
    const float turns = wrappedAngle(pose.angle) / 6.2831853f;
    const float metres = pose.metres < 0.0f ? 0.0f : pose.metres > 2.54f ? 2.54f : pose.metres;
    Told one;
    one.player = static_cast<unsigned char>(player);
    one.bits = static_cast<unsigned char>((pose.wall ? 1 : 0) | (pose.right ? 2 : 0) | (pose.holds ? 4 : 0));
    one.angle = static_cast<unsigned char>(static_cast<int>(std::floor((turns + 1.0f) * 256.0f + 0.5f)) & 255);
    one.metres = static_cast<unsigned char>(metres * 100.0f + 0.5f);
    one.lean = static_cast<signed char>(lean * 100.0f + (lean < 0.0f ? -0.5f : 0.5f));
    return one;
}

inline Pose poseFrom(const Told& one)
{
    Pose pose;
    pose.lean = one.lean < -100 ? -1.0f : one.lean > 100 ? 1.0f : one.lean * 0.01f;
    pose.wall = (one.bits & 1) != 0;
    pose.right = (one.bits & 2) != 0;
    pose.holds = (one.bits & 4) != 0;
    pose.angle = wrappedAngle(one.angle * (6.2831853f / 256.0f));
    pose.metres = one.metres * 0.01f;
    return pose;
}

inline unsigned int writePoses(const std::vector<Told>& all, std::size_t from, unsigned char* out)
{
    unsigned int count = 0;
    out[0] = kPoseVersion;
    for (std::size_t i = from; i < all.size() && count < kPosesAtOnce; ++i, ++count)
    {
        unsigned char* const one = out + 2 + count * kPoseBytes;
        one[0] = all[i].player;
        one[1] = all[i].bits;
        one[2] = all[i].angle;
        one[3] = all[i].metres;
        one[4] = static_cast<unsigned char>(all[i].lean);
    }
    out[1] = static_cast<unsigned char>(count);
    return 2 + count * kPoseBytes;
}

inline bool readPoses(const unsigned char* in, std::vector<Told>& all)
{
    if (in[0] != kPoseVersion || in[1] > kPosesAtOnce)
        return false;
    for (unsigned int i = 0; i < in[1]; ++i)
    {
        const unsigned char* const one = in + 2 + i * kPoseBytes;
        const Told each = {one[0], one[1], one[2], one[3], static_cast<signed char>(one[4])};
        all.push_back(each);
    }
    return true;
}

} // namespace coverpose
} // namespace hfe
} // namespace dice

#endif
