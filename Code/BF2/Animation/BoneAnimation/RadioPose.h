#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#17. Time belongs to this
// display request. No message dispatch, native player or weapon override.
#include <cmath>
namespace dice { namespace anim { namespace radio {
struct Gesture {
    unsigned code, variant;
    float time, duration, attack, release, weight;
    bool interrupted;
    void start(unsigned id,unsigned choice,float length,float in,float out,float triggerIn=0) {
        *this={};
        if (!(length>.05f && length<15 && in>=0 && in<15 && out>=0 && out<15 &&
              triggerIn>=0 && triggerIn<15)) return;
        code=id; variant=choice; duration=length;
        if (triggerIn>in) in=triggerIn;
        attack=in<.06f?.06f:in;
        release=out<.095f?.095f:out;
    }
    static float ease(float x) { return x>=1?1:x<=0?0:x*x*(3-2*x); }
    bool advance(float dt,bool cancel) {
        if (!code || !(dt>0 && dt<=.125f)) { *this={}; return false; }
        interrupted|=cancel;
        if (interrupted) {
            // Return to the live grip, not a stored weapon pose.
            weight-=dt/.105f;
            if (!(weight>0)) { *this={}; return false; }
        } else {
            time+=dt;
            if (!(time<duration)) { *this={}; return false; }
            weight=ease(time/attack)*ease((duration-time)/release);
        }
        return weight>0;
    }
};
}}}
