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
    float side = 0.f, lift = 0.f, tuck = 0.f, pull = 0.f, pitch = 0.f;
    bool rest() const { return !side && !lift && !tuck && !pull && !pitch; }
};

struct Motion
{
    Offset pose{}, target{}, velocity{};
    float release = 0.f;
};

// Closed form critically damped response. A ledge becoming a solid
// wall changes acceleration, never the pose or its velocity in one go.
inline void approach(float& position, float& speed, float target, float dt, float rate, float decay)
{
    const float delta=position-target;
    const float slope=speed+rate*delta;
    position=target+(delta+slope*dt)*decay;
    speed=(speed-rate*slope*dt)*decay;
    if (std::fabs(position-target)<.00025f && std::fabs(speed)<.004f) {
        position=target;
        speed=0.f;
    }
}

// Probe the unmodified pose. Return penetration along the bore, zero for
// free space. Prefer raising over a ledge, then use the last clear side.
// A level aim at a solid wall must NEVER be replaced by a firing lane
// computed from the pulled-back weapon.
template<class Probe>
inline void resolve(Motion& motion, Probe& probe, float seconds, bool descending=false,
                    float braceLimit=0.f)
{
    if (!(seconds > 0.f)) return;
    if (seconds > .067f) seconds = .067f;
    const float depth = probe(0.f, 0.f);
    Offset next{};
    if (depth > 0.f) {
        motion.release = .055f;
        // A shouldered 3P gun has little travel relative to the collar.
        // Further clearance comes from the torso, with both hands attached.
        const bool braced=braceLimit>0.f;
        const float high = braced ? .036f : .155f;
        if (probe(0.f, high) == 0.f) {
            float low = 0.f, clear = high;
            for (int i = 0; i != 3; ++i) {
                const float mid = (low + clear) * .5f;
                if (probe(0.f, mid) > 0.f) low = mid;
                else clear = mid;
            }
            // Never assume a higher point is free under a window lintel.
            next.lift = clear;
            if (clear < high && (!braced || clear+.012f<=high) && probe(0.f, clear + .012f) == 0.f)
                next.lift += .012f;
        } else if (braced && probe(0.f,high,0.f,braceLimit)==0.f) {
            float low=0.f, clear=braceLimit;
            for (int i=0;i<5;++i) {
                const float mid=(low+clear)*.5f;
                if (probe(0.f,high,0.f,mid)>0.f) low=mid;
                else clear=mid;
            }
            next.lift=high;
            next.pitch=clear;
        } else if (!braced && probe(0.f,high,.225f)==0.f) {
            // Pull a downward pointing rifle back above the sill.
            // The trigger remains blocked until it comes forward again.
            next.lift=high;
            next.pull=.225f;
        } else if (!braced && probe(0.f,high,.15f,.72f)==0.f) {
            // A downward-facing rifle can still strike a tall sill after
            // retraction. Pivot about the grip instead of driving it lower.
            float low=0.f, clear=.72f;
            for (int i=0;i<3;++i) {
                const float mid=(low+clear)*.5f;
                if (probe(0.f,high,.15f,mid)>0.f) low=mid;
                else clear=mid;
            }
            next.lift=high;
            next.pull=.15f;
            next.pitch=clear;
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
    if (next.rest() && motion.pose.rest() && motion.velocity.rest()) return;
    // Close the gap faster only on the way into a descending contact.
    // The release, low ready and lateral response keep their base rate.
    const bool closing=descending && next.lift>0.f &&
                       (next.lift>motion.pose.lift || next.pitch>motion.pose.pitch);
    const float rate=closing ? 24.f : 16.f;
    const float decay=std::exp(-rate*seconds);
    approach(motion.pose.lift,motion.velocity.lift,next.lift,seconds,rate,decay);
    approach(motion.pose.side,motion.velocity.side,next.side,seconds,rate,decay);
    approach(motion.pose.tuck,motion.velocity.tuck,next.tuck,seconds,rate,decay);
    approach(motion.pose.pull,motion.velocity.pull,next.pull,seconds,rate,decay);
    approach(motion.pose.pitch,motion.velocity.pitch,next.pitch,seconds,rate,decay);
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
    float lastHeight=0.f, lead=0.f;
    bool tracking=false;

    // Sample the UNMODIFIED tip relative to its owner, once per tick.
    // The base filter lags a ramp by about 2/rate seconds. Cover that
    // lag plus a small allowance for the joint solve only while actively
    // lifting. Never use this for projectile tests.
    float feeler(unsigned now, float dt, float height, float forwardY, bool released)
    {
        const float drop=lastHeight-height;
        const bool follow=tracking && sampled && now-stamp==1u && dt>0.f && dt<=.067f &&
                          !released && forwardY<-.10f && std::fabs(drop)<.20f;
        lastHeight=height;
        tracking=!released;
        if (!follow) {
            lead=0.f;
            return 0.f;
        }
        const float prediction=drop*.125f/dt;
        lead=lead>.95f*dt ? lead-.95f*dt : 0.f;
        if (prediction>lead && prediction>.008f) lead=prediction>.12f ? .12f : prediction;
        return motion.target.lift>0.f ? lead+.035f : lead;
    }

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

    Offset picture(unsigned now, float part) const
    {
        if (stamp!=now || stamp-prior!=1u || !(part>=0.f && part<1.f)) return at(now);
        const auto& p=motion.pose;
        return {previous.side+(p.side-previous.side)*part,
                previous.lift+(p.lift-previous.lift)*part,
                previous.tuck+(p.tuck-previous.tuck)*part,
                previous.pull+(p.pull-previous.pull)*part,
                previous.pitch+(p.pitch-previous.pitch)*part};
    }

    template<class Probe>
    bool advance(unsigned now, float interval, Probe& probe, float braceLimit=0.f)
    {
        if (expired(now)) *this=History{};
        if (!needsSample(now)) return false;
        const unsigned steps=sampled ? now-stamp : 1u;
        previous=motion.pose;
        prior=sampled ? stamp : now;
        stamp=now;
        sampled=true;
        resolve(motion,probe,interval*steps,lead>0.f,braceLimit);
        return true;
    }
};

inline bool mayFire(const Offset& shown, bool barrelBlocked, bool pathBlocked)
{
    return !barrelBlocked && !pathBlocked && shown.tuck < .035f && shown.pull < .01f &&
           shown.pitch < .01f;
}

} // namespace clearance
} // namespace hfe
} // namespace dice
#endif
