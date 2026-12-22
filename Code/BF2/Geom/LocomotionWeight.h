#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#11 and #12. Optional local
// third-person load transfer over one BF2 pose, after contact resolution.
#include "LocomotionProgram.h"
#include "GroundPose.h"

namespace locomotion {
using dice::hfe::Mat4;
namespace ground = dice::hfe::ground;

struct WeightPose {
    ground::V shift{};
    float drop=0;
};

// Metres, seconds and horizontal speed in m/s. The profile describes a
// display offset at each pace, never a request to change the native clip.
struct PacePoint { float speed, lean, flex; };
constexpr PacePoint pace[]={{0,0,0},{1.6f,.006f,.003f},{3.8f,.020f,.010f},{6.f,.042f,.019f}};
inline PacePoint profile(float speed) {
    for (unsigned i=1;i<sizeof(pace)/sizeof(pace[0]);++i) {
        const auto a=pace[i-1], b=pace[i];
        if (speed<=b.speed) {
            const float t=(speed-a.speed)/(b.speed-a.speed);
            return {speed,a.lean+t*(b.lean-a.lean),a.flex+t*(b.flex-a.flex)};
        }
    }
    return pace[3];
}

struct WeightState {
    ground::V origin{}, fast{}, slow{};
    WeightPose pose{};
    double stamp=0;
    unsigned frame=0;
    bool ready=false;

    // Filter in world axes. A turn at speed produces a lateral response
    // without dividing a noisy simulation velocity by a render interval.
    WeightPose advance(const State& gait,unsigned input,const Mat4& root,
                       unsigned next,double now,bool contact=true) {
        using namespace ground;
        const V p=pos(root);
        if (!gait.ready || !(input&local) || gait.pose>1 ||
            !std::isfinite(dot(p,p)) || !std::isfinite(now) ||
            !(std::fabs(root.m[5]-1)<.02f &&
              std::fabs(root.m[8]*root.m[8]+root.m[10]*root.m[10]-1)<.02f &&
              std::fabs(root.m[0]*root.m[10]-root.m[2]*root.m[8]-1)<.02f)) {
            *this={};
            return {};
        }
        if (ready && frame==next) return pose;
        const float dt=float(now-stamp);
        const V move=sub(p,origin);
        const bool continuous=ready && next-frame==1 && dt>0 && dt<=.10f && dot(move,move)<1.44f;
        const float x=float(gait.x), z=float(gait.z);
        const float norm2=x*x+z*z;
        const float speed=gait.gait==Idle || norm2<100 || norm2>280 ? 0.f :
                          float((input>>5)&16383)*.01f;
        const PacePoint target=profile(speed);
        const float scale=speed>0 ? target.speed/std::sqrt(norm2) : 0;
        const V velocity={(x*root.m[0]+z*root.m[8])*scale,0,(x*root.m[2]+z*root.m[10])*scale};
        origin=p; stamp=now; frame=next; ready=true;
        if (!contact) {
            // A lost surface is not a brake. Decay the last display
            // offset during the existing plant release, without a kick.
            if (!continuous) { *this={}; return {}; }
            fast=slow=velocity;
            const float fade=std::exp(-27.f*dt);
            pose.shift=limitChange(pose.shift,mul(pose.shift,fade),1.30f*dt);
            const float decay=pose.drop*(1-fade);
            pose.drop-=decay>.95f*dt ? .95f*dt : decay;
            return pose;
        }
        if (!continuous) {
            fast=slow=velocity;
            pose={};
            return {};
        }
        if (speed==0 && dot(slow,slow)<.00001f && dot(fast,fast)<.00001f &&
            dot(pose.shift,pose.shift)<.00000001f && pose.drop<.0001f) {
            fast=slow={}; pose={};
            return {};
        }
        const float follow=1-std::exp(-27.f*dt);
        fast=add(fast,mul(sub(velocity,fast),follow));
        slow=add(slow,mul(sub(velocity,slow),1-std::exp(-8.f*dt)));
        const V acceleration=sub(fast,slow);
        const float gain=gait.pose==1?.48f:1.f;
        const float weight=target.speed>0 ? target.lean/target.speed : 0;
        // The upper body remains on the original sight line. Moving
        // the hips back leans the torso forward, and vice versa.
        const V offset=mul(add(mul(fast,weight),mul(acceleration,.027f)),-gain);
        const V localShift={dot(offset,{root.m[0],0,root.m[2]}),0,
                            dot(offset,{root.m[8],0,root.m[10]})};
        const V goal=limitChange({},localShift,.078f);
        const float flex=gain*(target.flex+length(acceleration)*
                         (dot(acceleration,slow)<0 ? .025f : .012f));
        const float depth=flex>.080f?.080f:flex;
        pose.shift=limitChange(pose.shift,add(pose.shift,mul(sub(goal,pose.shift),follow)),1.30f*dt);
        const float dy=(depth-pose.drop)*follow, limit=.95f*dt;
        pose.drop+=dy>limit ? limit : dy< -limit ? -limit : dy;
        return pose;
    }
};

// Model-space palette. Work on a private trial and publish only after
// both legs reach the original ankle centres. The authored boots, upper
// spine, head, weapon and previous transition history are never written.
inline bool applyWeight(Mat4* bones,WeightPose weight) {
    using namespace ground;
    const V shift=weight.shift;
    const float d2=dot(shift,shift);
    if (!bones || !(weight.drop>=0 && weight.drop<=.081f && d2<=.079f*.079f) ||
        (weight.drop<.0005f && d2<.00000025f)) return false;
    const V back={-shift.x,0,-shift.z};
    const Contact level{0,0,1,0};
    float drop=weight.drop;
    for (int i : {1,6}) {
        const float need=requiredDrop(bones+i,level,back);
        if (need>drop) drop=need;
    }
    if (!(drop<=.10f)) return false;
    Mat4 trial[13];
    for (int i=0;i<13;++i) {
        trial[i]=bones[i];
        const float w=i==11?.60f:i==12?.24f:1.f;
        put(trial[i],add(pos(bones[i]),mul({shift.x,-drop,shift.z},w)));
    }
    for (int i : {1,6}) {
        if (!solve(trial,i,{drop,0,1,0},back)) return false;
        const V miss=sub(pos(trial[i+3]),pos(bones[i+3]));
        if (!(dot(miss,miss)<.000001f)) return false;
    }
    Rotation bend{};
    if (!bend.set({0,1,0},{-shift.x,.55f,-shift.z})) return false;
    bend.orient(trial[0]);
    bend.orient(trial[11]);
    for (int i : {0,1,2,3,6,7,8,11,12}) bones[i]=trial[i];
    return true;
}
} // namespace locomotion
