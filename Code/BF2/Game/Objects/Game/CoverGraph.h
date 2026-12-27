// [CHOSEN, not recovered] Ryan1490/OpenBF2#22. One instance per bot,
// shared policy on both sides of the existing cover-pose channel.
#pragma once
#include "../../../Geom/LocomotionProgram.h"
#include "CoverPoseRules.h"
#include "CoverRig.h"

namespace dice { namespace hfe { namespace coverpose {

using Op = locomotion::NodeKind;
constexpr locomotion::Node coverNodes[] = {
    {Op::LegacyPose}, {Op::StanceBlend,0}, {Op::TurnBlend,0}, {Op::GaitBlend,0},
    {Op::Priority,1,2}, {Op::Priority,4,3}, {Op::CoverLayer,5}, {Op::Output,6}
};
constexpr auto coverProgram=locomotion::compile(coverNodes,8,locomotion::standard);
static_assert(coverProgram.error==locomotion::GraphError::None && coverProgram.cover,
              "Invalid cover layer");

enum class Action { Free, Enter, Hold, Lower, Rise, ChangeSide, PeekLeft, PeekRight, Return, Leave, Carry };

// Critical damping in closed form. Preserve velocity through interruptions.
// The same constant target gives the same response at 30 and 144 Hz.
inline void follow(Eased& curve,float to,float dt,float rate) {
    if (!(dt>0)) return;
    const float error=curve.at-to, velocity=curve.speed+rate*error;
    const float decay=std::exp(-rate*dt);
    curve.at=to+(error+velocity*dt)*decay;
    curve.speed=(curve.speed-rate*velocity*dt)*decay;
    if ((error>0 && curve.at<to) || (error<0 && curve.at>to) ||
        (std::fabs(curve.at-to)<.00001f && std::fabs(curve.speed)<.0001f))
        curve.put(to);
}

struct Motion {
    double stamp=-1;
    Action action=Action::Free;
    rig::Lead step, crouch;
    rig::Gaze gaze;
    Eased floor[2];
    float residual=0, loading=0, wallRate=10.f, kneeRate=9.f;
    bool grounded=false, low=false, atWall=false;

    // Apply each game's timestamp at most once, even when the palette is
    // also requested for collisions. No last-frame pose from another map.
    void advance(Shown& s,const Pose& p,bool down,double now) {
        if (!std::isfinite(now) || now==stamp) return;
        // updateRules restores the previous tick before updateWorld.
        // Prediction can replay several ticks too. Do not lose a planted
        // foot or start a second transition on those historical samples.
        // Map teardown clears the registry via forgetAll().
        if (now<stamp) {
            if (stamp-now<=1.0) return;
            *this=Motion{};
            s=Shown{};
        }
        const float gap=stamp<0?0.f:static_cast<float>(now-stamp);
        stamp=now;
        const float dt=gap>.10f?.05f:gap;
        residual=dt;
        const bool different=p.wall && (p.right!=s.right ||
            std::fabs(wrappedAngle(p.angle-s.angle))>.6f);
        const bool clear=s.wall.at<.008f && s.arms.at<.012f;
        const bool switching=different && !clear;
        const bool contact=p.wall && !switching;
        const bool returning=contact && (std::fabs(s.lean.at)>.01f ||
            (action==Action::Return && s.wall.at<.97f));
        // Select a transition from the same priority program as the pose.
        // Posture takes precedence over changing sides and contact.
        const bool stance=low!=down && (p.wall || atWall || s.wall.at>.01f);
        const auto edge=coverProgram.select(
            {stance?coverProgram.settings.poseMs[low?1:0][down?1:0]:0u,stance},
            {contact!=atWall?coverProgram.settings.gaitMs[atWall?1:0][contact?1:0]:0u,false},
            {switching?110u:0u,false});
        if (edge.stance) kneeRate=1350.f/float(edge.ms);
        if (contact!=atWall || switching) {
            const unsigned ms=!edge.stance && edge.ms?edge.ms:
                coverProgram.settings.gaitMs[contact?0:1][contact?1:0];
            wallRate=switching?14.f:1200.f/float(ms);
        }
        const bool changingHeight=(action==Action::Lower || action==Action::Rise) &&
            std::fabs(s.knees.at-(down?1.f:0.f))>.02f;
        if (edge.stance || changingHeight) action=down?Action::Lower:Action::Rise;
        else if (switching) action=Action::ChangeSide;
        else if (std::fabs(p.lean)>.001f) action=p.lean<0?Action::PeekLeft:Action::PeekRight;
        else if (returning) action=Action::Return;
        else if (contact) action=s.wall.at<.97f?Action::Enter:Action::Hold;
        else if (s.wall.at>.01f) action=Action::Leave;
        else action=p.holds?Action::Carry:Action::Free;
        if (contact && !atWall && clear) {
            s.right=p.right;
            s.angle=p.angle;
            s.metres=p.metres;
            s.knees.put(down?1.f:0.f);
            grounded=false;
        }
        low=down; atWall=contact;
        if (contact) {
            const float part=1-std::exp(-8.f*dt);
            s.angle+=wrappedAngle(p.angle-s.angle)*part;
            s.metres+=(p.metres-s.metres)*part;
        }
        // Unload the feet first when reversing at a corner. Keep the rifle
        // close during travel, then shoulder it as the eye clears the edge.
        const float target=contact?(p.holds?1.f:.42f):p.holds && !p.wall?1.f:0.f;
        follow(s.wall,contact?1.f:0.f,dt,wallRate);
        follow(s.arms,target,dt,switching?15.f:target>s.arms.at?12.f:13.f);
        follow(s.lean,p.lean,dt,9.f);
        follow(s.knees,down?1.f:0.f,dt,kneeRate);
        if (s.wall.at<=.002f) {
            step.locked=false;
            gaze.ready=false;
        }
        gaze.dt=dt;
        loading=rig::held(.24f*std::fabs(s.wall.speed)+.12f*std::fabs(s.knees.speed)*s.wall.at,0.f,1.f);
    }

    // Speed envelope for the transfer, zero once either pose has settled.
    float weightShift() const {
        return loading;
    }
    void followGround(float left,float right) {
        if (!grounded) {
            floor[0].put(left); floor[1].put(right);
            grounded=true;
        } else {
            follow(floor[0],left,residual,21.f);
            follow(floor[1],right,residual,21.f);
        }
        residual=0;
    }
};
}}}
