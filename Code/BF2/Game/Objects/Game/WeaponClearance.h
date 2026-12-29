// [CHOSEN, not recovered] Ryan1490/OpenBF2#30. Distances in metres.
// The display may ease towards a promising opening. A shot always needs a
// separate check of the actual barrel and projectile at the time of firing.
#ifndef GAME_OBJECTS_GAME_WEAPONCLEARANCE_H
#define GAME_OBJECTS_GAME_WEAPONCLEARANCE_H
#include <cmath>

namespace dice {
namespace hfe {
namespace clearance {

// Forward-most authored effect near the bore. Use the template even in a
// headless game, where the effect itself is never instantiated.
struct Marker
{
    float x = 0.f, y = 0.f, z = 0.f;

    bool valid() const { return z > 0.f; }
    void consider(float u, float v, float w)
    {
        if (w >= .12f && w <= 1.65f && w > z && u*u + v*v <= .0225f) {
            x = u;
            y = v;
            z = w;
        }
    }
};

struct Offset
{
    float side = 0.f, lift = 0.f, tuck = 0.f;
    bool rest() const { return !side && !lift && !tuck; }
};

struct Motion
{
    Offset pose{}, target{};
    float release = 0.f;
};

inline float approach(float start, float target, float part)
{
    const float next = start + (target - start) * part;
    return std::fabs(next - target) < .00025f ? target : next;
}

// Probe the unmodified pose. Return penetration along the bore, zero for
// free space. Prefer raising over a ledge, then use the last clear side.
// A level aim at a solid wall must NEVER be replaced by a firing lane
// computed from the pulled-back weapon.
template<class Probe>
inline void resolve(Motion& motion, Probe& probe, float seconds)
{
    if (!(seconds > 0.f)) return;
    if (seconds > .067f) seconds = .067f;
    const float depth = probe(0.f, 0.f);
    Offset next{};
    if (depth > 0.f) {
        motion.release = .055f;
        const float high = .155f;
        if (probe(0.f, high) == 0.f) {
            float low = 0.f, clear = high;
            for (int i = 0; i != 3; ++i) {
                const float mid = (low + clear) * .5f;
                if (probe(0.f, mid) > 0.f) low = mid;
                else clear = mid;
            }
            // Never assume a higher point is free under a window lintel.
            next.lift = clear;
            if (clear < high && probe(0.f, clear + .012f) == 0.f)
                next.lift += .012f;
        } else {
            const float side = motion.target.side < 0.f ? -.105f : .105f;
            if (probe(side, 0.f) == 0.f) next.side = side;
            else if (probe(-side, 0.f) == 0.f) next.side = -side;
            else next.tuck = depth >= .385f ? 1.f : .3f + depth * 1.8f;
        }
    } else if (motion.release > 0.f) {
        motion.release -= seconds;
        if (motion.release > 0.f) next = motion.target;
    }
    motion.target = next;
    if (next.rest() && motion.pose.rest()) return;
    const float part = 1.f - std::exp(-(next.rest() ? 11.f : 17.f) * seconds);
    motion.pose.lift = approach(motion.pose.lift, next.lift, part);
    motion.pose.side = approach(motion.pose.side, next.side, part);
    motion.pose.tuck = approach(motion.pose.tuck, next.tuck, part);
}

// Running the rules of the next simulation step can temporarily expose
// tick N+1 before a draw at tick N. Never feed an older tick back into
// the filter. Unsigned differences also handle the counter wrapping.
struct History
{
    Motion motion{};
    Offset previous{};
    unsigned stamp=0, prior=0;
    bool sampled=false;

    bool expired(unsigned now) const
    {
        return sampled && now-stamp>10u && stamp-now>2u;
    }

    bool needsSample(unsigned now) const
    {
        return !sampled || stamp-now>2u;
    }

    const Offset& at(unsigned now) const
    {
        return sampled && now!=stamp && now==prior ? previous : motion.pose;
    }

    template<class Probe>
    bool advance(unsigned now, float interval, Probe& probe)
    {
        if (expired(now)) *this=History{};
        if (!needsSample(now)) return false;
        const unsigned steps=sampled ? now-stamp : 1u;
        previous=motion.pose;
        prior=sampled ? stamp : now;
        stamp=now;
        sampled=true;
        resolve(motion,probe,interval*steps);
        return true;
    }
};

inline bool mayFire(const Offset& shown, bool barrelBlocked, bool pathBlocked)
{
    return !barrelBlocked && !pathBlocked && shown.tuck < .035f;
}

} // namespace clearance
} // namespace hfe
} // namespace dice
#endif
