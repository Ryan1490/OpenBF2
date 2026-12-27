// [CHOSEN, not recovered] Ryan1490/OpenBF2#22. Short hand-off from the
// wall clips to the mod's moving legs. No correction to eyes or weapon.
#pragma once
#include "CoverRig.h"

namespace dice { namespace hfe { namespace coverpose {

struct ExitFoot {
    rig::V3 at{};
    bool ready=false, changed=false;

    rig::V3 next(const rig::V3& wanted,float dt,float strength) {
        if (ready && !(dt>0)) return at;
        const rig::V3 delta=wanted-at;
        const float distance=rig::length(delta);
        // Keep normal steps unchanged. Absorb only the fast part of a
        // change, never holding the ankle more than 20 cm from the clip.
        const float free=2.35f*dt;
        changed=ready && strength>0 && distance>free && distance<.85f;
        if (changed) {
            const float extra=distance-free;
            const float lost=extra*extra/(extra+1.6f*dt);
            const float offset=rig::held(lost,0.f,.20f)*strength;
            at=wanted-delta*(offset/distance);
        } else at=wanted;
        ready=true;
        return at;
    }
};

struct ExitFeet {
    ExitFoot foot[2];
    double time=-1;
    float dt=0, strength=0;
    bool begin(double now,float wall,float lean,float arms) {
        if (time>=0 && now<=time) return false;
        dt=time<0?0.f:static_cast<float>(now-time);
        if (dt>.1f) { foot[0]=foot[1]=ExitFoot{}; dt=0; }
        time=now;
        // Zero at full contact and before the native animation takes over.
        // Lean and rifle-up travel can each continue beyond wall contact.
        const float remnant=wall+std::fabs(lean)+arms;
        strength=rig::smooth((1.f-wall)*3.f)*rig::smooth((remnant-.004f)*12.f);
        return true;
    }

    void apply(rig::Body& pose,double now,float wall,float lean,float arms) {
        const bool update=begin(now,wall,lean,arms);
        for (int k=0;k<2;++k) {
            const int thigh=k?rig::RightThigh:rig::LeftThigh;
            const int ankle=k?rig::RightFoot:rig::LeftFoot;
            ExitFoot& f=foot[k];
            if (update) f.next(pose.p[ankle],dt,strength);
            if (!f.changed) continue;
            const rig::M3 direction=pose.r[ankle];
            const rig::V3 knee=rig::bulge(pose,thigh,ankle);
            rig::reach(pose,thigh,ankle,f.at,knee,rig::kKneeAxis);
            rig::face(pose,ankle,direction);
        }
    }
};

}}}
