#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#17. Display follower only.
// Hook a named bundle explicitly. Drawing a gun is not deploying a bipod.
#include <cmath>
namespace dice { namespace anim { namespace equipment {
enum Phase : unsigned { Undeployed, Deploy, Deployed, Undeploy };
enum Permission : unsigned { Aim=1, Fire=2, Reload=4 };
struct Policy {
    unsigned postures, actions;
    float speedLimit, yawLimit, minHeight, maxHeight, openSeconds, closeSeconds;
    bool supportRequired;
};
struct Command {
    float fraction, speed, yaw, height;
    unsigned posture;
    bool supported, interrupted;
};
struct EquipmentState {
    Phase phase;
    float fraction;
    unsigned permitted;
    bool supported;
    bool busy() const { return phase==Deploy || phase==Undeploy; }
    void advance(const Policy& p,const Command& c,float dt) {
        if (!(dt>0 && dt<=.25f && p.openSeconds>0 && p.closeSeconds>0 &&
              c.fraction>=0 && c.fraction<=1)) { *this={}; return; }
        supported=c.supported && c.height>=p.minHeight && c.height<=p.maxHeight;
        const bool ok=!c.interrupted && (!p.supportRequired || supported) &&
            c.speed>=0 && c.speed<=p.speedLimit && std::fabs(c.yaw)<=p.yawLimit &&
            c.posture<3 && (p.postures&(1u<<c.posture));
        const float target=ok?c.fraction:0.f;
        if (target>fraction) {
            phase=Deploy;
            fraction+=dt/p.openSeconds;
            if (fraction>=target) fraction=target;
        } else if (target<fraction) {
            phase=Undeploy;
            fraction-=dt/p.closeSeconds;
            if (fraction<=target) fraction=target;
        }
        if (!fraction) phase=Undeployed;
        if (fraction==1) phase=Deployed;
        permitted=phase==Deployed && ok?p.actions:0;
    }
    // A mod may publish the phase through its already running players.
    // The animation's clock is authoritative, including reverse playback.
    void observe(unsigned value,float time,float duration,bool contact) {
        if (value>3 || !(time>=0 && time<=duration && duration>0 && duration<120)) {
            *this={}; return;
        }
        phase=Phase(value);
        fraction=value==Undeployed?0:value==Deployed?1:
                 value==Deploy?time/duration:1-time/duration;
        supported=contact;
        permitted=0; // external state alone never grants an action
    }
};
}}}
