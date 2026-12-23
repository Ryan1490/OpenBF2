#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#9 and #11. One display cycle.
// Normalized time is independent of the frame counts of either source.
#include <cmath>
#include <cstdint>
#include <atomic>

namespace locomotion { namespace stride {
struct Speeds { float walk, run, sprint; };
struct Mix { unsigned first, axis; float t, strength, x, z; };
// A mod may append equipment or remove unused upper-body bones. Only
// the pelvis and two five-joint chains have an ordinal contract here.
template<class Bone>
inline bool compatible(const Bone* bones,int count) {
    if (!bones || count<13 || count>256 || bones[0].m_parentIndex>=0) return false;
    for (int i=1;i<=10;++i)
        if (bones[i].m_parentIndex!=(i==6?0:i-1)) return false;
    return true;
}
inline float smooth(float x) {
    return x<=0 ? 0.f : x>=1 ? 1.f : x*x*(3-2*x);
}
inline bool select(Speeds s,float speed,float x,float z,Mix& out) {
    const float norm=x*x+z*z;
    if (!(s.walk>.1f && s.walk<s.run && s.run<s.sprint && s.sprint<30 &&
          speed>.25f && speed<30 && norm>.80f && norm<1.20f)) return false;
    // Signed squared direction cosines sum to one in absolute value.
    // Flat derivatives at the cardinal axes suppress quantization noise.
    const float side=x*std::fabs(x)/norm, along=z*std::fabs(z)/norm;
    const unsigned axis=std::fabs(x)>std::fabs(z)?(x>0?2u:3u):(z<0?1u:0u);
    const unsigned fast=speed>s.run;
    const float a=fast?s.run:s.walk, b=fast?s.sprint:s.run;
    out={fast,axis,smooth((speed-a)/(b-a)),smooth((speed-.25f)/.90f),side,along};
    return true;
}
inline float wrap(float f) { return f-std::floor(f); }
struct Clock {
    const void* owner=nullptr;
    unsigned serial=0;
    float phase=0,age=0,x=0,z=0;
    bool continuous(const void* key,unsigned next,float dt) const {
        return key && key==owner && serial+1==next && dt>0 && dt<=.10f;
    }
    float advance(const void* key,unsigned next,float reference,
                  float cyclesPerSecond,float dt) {
        if (!continuous(key,next,dt)) {
            age=0;
            phase=wrap(reference);
        } else {
            // Stay on the shortest arc to the native clock. At a bundle
            // restart, correct at most 35% of this step, never rewind.
            const float distance=dt*cyclesPerSecond;
            const float predicted=phase+distance;
            const float error=wrap(reference-predicted+.5f)-.5f;
            const float bound=.35f*distance;
            const float adjust=error*(1-std::exp(-10.f*dt));
            phase=wrap(predicted+(adjust>bound?bound:adjust< -bound?-bound:adjust));
            if (age<1) age+=dt;
        }
        owner=key; serial=next;
        return phase;
    }
};

// Only the ten leg rotations cross the private opt-in module boundary.
// The renderer never gets a player, decoder or simulation pointer to follow.
struct Packet {
    float axis[10][9];
    float strength,phase,blend;
    unsigned pair,direction;
};
struct Mailbox {
    std::atomic<unsigned> generation{0};
    std::atomic<const void*> owner{nullptr};
    std::atomic<std::uint64_t> publication{0};
    std::atomic<float> axes[10][9]{},strength{0},phase{0},blend{0};
    std::atomic<unsigned> pair{0},direction{0};
    // One writer. A reader racing a publication drops this preview. The
    // fences bracket the relaxed payload, including on 32-bit clients.
    void publish(const void* key,std::uint64_t stamp,const Packet& p) {
        generation.fetch_add(1,std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_release);
        owner.store(key,std::memory_order_relaxed);
        publication.store(stamp,std::memory_order_relaxed);
        for (int i=0;i<10;++i) for (int j=0;j<9;++j)
            axes[i][j].store(p.axis[i][j],std::memory_order_relaxed);
        strength.store(p.strength,std::memory_order_relaxed);
        phase.store(p.phase,std::memory_order_relaxed);
        blend.store(p.blend,std::memory_order_relaxed);
        pair.store(p.pair,std::memory_order_relaxed);
        direction.store(p.direction,std::memory_order_relaxed);
        generation.fetch_add(1,std::memory_order_release);
    }
    bool read(const void* key,std::uint64_t stamp,Packet& p) const {
        const unsigned before=generation.load(std::memory_order_acquire);
        if (!key || !stamp || (before&1) || key!=owner.load(std::memory_order_relaxed) ||
            stamp!=publication.load(std::memory_order_relaxed)) return false;
        for (int i=0;i<10;++i) for (int j=0;j<9;++j)
            p.axis[i][j]=axes[i][j].load(std::memory_order_relaxed);
        p.strength=strength.load(std::memory_order_relaxed);
        p.phase=phase.load(std::memory_order_relaxed);
        p.blend=blend.load(std::memory_order_relaxed);
        p.pair=pair.load(std::memory_order_relaxed);
        p.direction=direction.load(std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_acquire);
        return before==generation.load(std::memory_order_relaxed);
    }
};
}}
