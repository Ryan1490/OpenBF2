#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#11. Client display only.
#include "StrideCycle.h"

namespace locomotion { namespace stride {
struct Sample {
    unsigned gait,axis;
    float weight;
};
struct Plan {
    Sample samples[4]{};
    unsigned count=0;
    float power=0;
    void append(unsigned gait,unsigned axis,float weight) {
        if (weight>0) samples[count++]={gait,axis,weight};
    }
};

// The native secondary time offset is expressed in seconds of the
// lateral clip, even when a mod gives the backward clip another length.
inline float backPhase(float phase,float offset,float side,float back) {
    return wrap(phase+offset*(side/back));
}

// Filter signed weights rather than yaw. This keeps the same support
// foot through a turn, including at the seam behind the soldier. Opposite
// impulses pass through zero overlay, leaving the native turn fade intact.
inline Plan plan(const Mix& m,Clock& clock,const void* key,unsigned serial,float dt) {
    const float keep=clock.continuous(key,serial,dt)?std::exp(-dt/.040f):0.f;
    clock.x=m.x+(clock.x-m.x)*keep;
    clock.z=m.z+(clock.z-m.z)*keep;
    const float total=std::fabs(clock.x)+std::fabs(clock.z);
    Plan p{};
    p.power=smooth(total);
    // Keep advancing the cycle even at the exact zero of a reversal.
    float side=total>.0001f?std::fabs(clock.x)/total:std::fabs(m.x);
    if (side<.0001f) side=0;
    if (side>.9999f) side=1;
    const unsigned lateral=clock.x>0?2u:3u;
    const unsigned longitudinal=clock.z<0?1u:0u;
    const float along=1-side;
    if (m.first) {
        // Sprint has no side or reverse track. Preserve the running
        // component in those directions, also during a sprint exit.
        const float sprint=longitudinal==0?m.t:0.f;
        p.append(1,longitudinal,along*(1-sprint));
        p.append(2,0,along*sprint);
        p.append(1,lateral,side);
    } else {
        p.append(0,longitudinal,along*(1-m.t));
        p.append(1,longitudinal,along*m.t);
        p.append(0,lateral,side*(1-m.t));
        p.append(1,lateral,side*m.t);
    }
    return p;
}
}}
