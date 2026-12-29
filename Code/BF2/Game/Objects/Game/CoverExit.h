// [CHOSEN, not recovered] Ryan1490/OpenBF2#22. Transfer a wall stance
// back to the mod's gait, including the first native samples after release.
#pragma once
#include "CoverRig.h"

namespace dice { namespace hfe { namespace coverpose {

struct ExitFoot {
    rig::V3 at{}, previous{}, pole{}, knee{};
    float twist=0;
    bool ready=false, changed=false, havePole=false;

    // The leg can change its bend plane while its foot barely moves.
    // Turn the two intermediate joints around the hip-ankle line. The
    // endpoints and the foot orientation are already solved and stay put.
    void settleKnee(rig::Body& pose,int thigh,int ankle,bool update,float dt,float weight) {
        const auto hip=pose.p[thigh];
        const auto joint=pose.p[thigh+1];
        const auto line=pose.p[ankle]-hip;
        if (update) twist=0;
        if ((update && dt>0 && weight>0) || twist!=0) {
            const auto axis=rig::unit(line,rig::kUp);
            if (update && rig::dot(line,line)>.01f) {
                const auto a=joint-hip, b=knee-hip;
                const auto from=a-axis*rig::dot(a,axis), to=b-axis*rig::dot(b,axis);
                const float r2=rig::dot(from,from), s2=rig::dot(to,to);
                // Ignore an ill-defined bend or a routine small movement.
                const float limit=11.5f*dt;
                if (r2>.0016f && s2>.0016f && rig::dot(from-to,from-to)>limit*limit*.0016f) {
                    const float turn=std::atan2(rig::dot(axis,rig::cross(from,to)),rig::dot(from,to));
                    twist=(turn-rig::held(turn,-limit,limit))*weight;
                }
            }
            if (twist!=0) {
                const auto rot=rig::about(axis,twist);
                for (int j=thigh;j<ankle;++j) {
                    pose.r[j]=rig::over(rot,pose.r[j]);
                    if (j>thigh) pose.p[j]=hip+rig::out(rot,pose.p[j]-hip);
                }
            }
        }
        if (update) knee=pose.p[thigh+1];
    }

    // In character space. Distinguish a discontinuity in the input from
    // distance still to travel after the last correction.
    rig::V3 next(const rig::V3& wanted,float dt,float strength,float release=0) {
        if (ready && !(dt>0)) return at;
        const rig::V3 delta=wanted-at;
        const float distance=rig::length(delta);
        const rig::V3 input=wanted-previous;
        const float free=2.35f*dt;
        changed=ready && strength>0 && distance>free &&
                rig::dot(input,input)<.85f*.85f;
        if (changed) {
            const float extra=distance-free;
            const float lost=extra*extra/(extra+1.6f*dt);
            // Ordinary step: 20 cm reserve. A sudden change of support
            // on exit can reverse both legs in one tick. Follow it over
            // several samples, progressively catching up to the clip.
            const float reserve=.20f+release*rig::held(.88f*(distance-.32f),0.f,.36f);
            const float offset=rig::held(lost,0.f,reserve)*strength;
            at=wanted-delta*(offset/distance);
        } else at=wanted;
        previous=wanted;
        ready=true;
        return at;
    }
};

struct ExitFeet {
    ExitFoot foot[2];
    double time=-1, lastRelease=-1;
    float dt=0, strength=0, release=0, lastWall=0;

    // Only keep evaluating a released soldier while there is a correction
    // to finish, or within two simulation ticks of losing contact.
    bool follows(double now) const {
        if (lastRelease<0 || now<time || now-time>.1 || now-lastRelease>=.24)
            return false;
        return now-lastRelease<=.07 || foot[0].changed || foot[1].changed ||
               foot[0].twist!=0 || foot[1].twist!=0;
    }

    bool begin(double now,float wall,float lean,float arms) {
        if (!std::isfinite(now) || (time>=0 && now<=time)) return false;
        dt=time<0?0.f:static_cast<float>(now-time);
        if (dt>.1f) *this=ExitFeet{};
        if (lastWall>.002f && wall<lastWall) lastRelease=now;
        if (wall>=.97f) lastRelease=-1;
        lastWall=wall;
        time=now;
        const float age=lastRelease<0?1.f:static_cast<float>(now-lastRelease);
        release=rig::smooth((.24f-age)/.15f);
        const float remnant=wall+std::fabs(lean)+arms;
        const float contact=rig::smooth((remnant-.004f)*12.f);
        strength=rig::smooth((1.f-wall)*3.f)*(contact>release?contact:release);
        return true;
    }

    void apply(rig::Body& pose,double now,float wall,float lean,float arms) {
        const bool update=begin(now,wall,lean,arms);
        for (int k=0;k<2;++k) {
            const int thigh=k?rig::RightThigh:rig::LeftThigh;
            const int ankle=k?rig::RightFoot:rig::LeftFoot;
            ExitFoot& f=foot[k];
            const auto step=pose.p[ankle]-f.previous;
            const bool transfer=f.ready && wall<.97f && rig::dot(step,step)<.85f*.85f;
            if (update) f.next(pose.p[ankle],dt,strength,release);
            if (f.changed) {
                const rig::M3 direction=pose.r[ankle];
                // Near full extension the knee can change sides because
                // almost collinear joints provide no stable bend plane.
                if (update) {
                    const rig::V3 raw=rig::bulge(pose,thigh,ankle);
                    const float weight=rig::smooth(rig::length(raw)*16.f);
                    f.pole=f.havePole?rig::mix(f.pole,raw,weight):raw;
                    f.havePole=true;
                }
                rig::reach(pose,thigh,ankle,f.at,f.pole,rig::kKneeAxis);
                rig::face(pose,ankle,direction);
                // The target may be out of reach. Start the next transfer
                // at the solved joint instead of dragging a virtual target.
                if (update) f.at=pose.p[ankle];
            } else if (update) f.havePole=false;
            f.settleKnee(pose,thigh,ankle,update,dt,transfer?release*strength:0.f);
        }
    }
};

}}}
