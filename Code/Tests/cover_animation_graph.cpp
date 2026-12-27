// [CHOSEN, not recovered] Ryan1490/OpenBF2#22. Identical inputs on client and server.
#include "../BF2/Game/Objects/Game/CoverGraph.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace dice::hfe::coverpose;
namespace {
Pose wall(bool right) {
    Pose p;
    p.wall=p.holds=true;
    p.right=right;
    p.angle=3.13f;
    p.metres=.46f;
    return p;
}
void checkRate(int hz) {
    Motion m{};
    Shown s{};
    Pose p=wall(true);
    float peak=0;
    for(int frame=0;frame<=hz*7;++frame) {
        const double t=double(frame)/hz;
        bool low=frame>=hz && frame<2*hz;
        if(frame==2*hz) p={};
        if(frame==3*hz) p.lean=-1;
        if(frame==4*hz) p=wall(false);
        if(frame==5*hz) p=wall(true);
        if(frame==6*hz) p={};
        const auto old=s;
        m.advance(s,p,low,t);
        assert(s.wall.at>=0 && s.wall.at<=1 && std::fabs(s.lean.at)<=1);
        assert(m.weightShift()>=0 && m.weightShift()<=1);
        const float delta=std::fabs(s.wall.at-old.wall.at);
        if(delta>peak) peak=delta;
        const auto once=s;
        m.advance(s,p,low,t);
        assert(s.wall.at==once.wall.at && s.knees.at==once.knees.at);
        if(!frame) assert(s.wall.at==0);
        if(frame==hz-1) assert(s.wall.at>.99f && s.arms.at>.99f && s.right);
        if(frame==2*hz-1) assert(s.knees.at>.99f && s.wall.at>.99f);
        if(frame==2*hz) assert(m.action==Action::Rise);
        if(frame==3*hz-1) assert(s.knees.at<.01f);
        if(frame==4*hz-1) assert(s.lean.at<-.98f);
        if(frame==5*hz-1) assert(!s.right && s.wall.at>.98f);
        if(frame>5*hz && frame<6*hz && s.right!=old.right)
            // The change is made before this frame's time step.
            // At 20 Hz the new shoulder can already be 12% engaged.
            assert(old.wall.at<.008f && old.arms.at<.012f && s.wall.at<.10f && s.arms.at<.14f);
        if(frame==6*hz-1) assert(s.right && s.wall.at>.92f);
    }
    assert(s.none() && peak*hz<5.6f);
    std::printf("cover %d Hz max wall change %.6f\n",hz,peak);
}
}
int main() {
    static_assert(coverProgram.cover && !locomotion::preview.cover,"cover must be explicit");
    for(int hz:{20,30,60,90,144,165,240})checkRate(hz);
    for(int side:{-1,1}) {
        Motion a{},b{};
        Shown x{},y{};
        Pose p=wall(side>0);
        for(int i=0;i<=120;++i) {
            const auto sent=poseFrom(told(17,p));
            a.advance(x,sent,false,i/60.);
            b.advance(y,sent,false,i/60.);
            assert(x.wall.at==y.wall.at && x.arms.at==y.arms.at && x.lean.at==y.lean.at);
            if(i==15) p.angle=-3.13f;
            if(i==41) { p={};p.lean=float(side); }
            if(i==47) p=wall(side>0);
            if(i==57) p.holds=false;
        }
        assert(x.wall.at>.99f && std::fabs(x.arms.at-.42f)<.01f);
        a.advance(x,Pose{},false,8.);
        assert(x.wall.at>.8f);
        a.advance(x,p,false,.1);
        assert(x.wall.at==0);
    }
    constexpr locomotion::Node wrong[]={{Op::LegacyPose},{Op::CoverLayer,0},{Op::CoverLayer,1},{Op::Output,2}};
    assert(locomotion::compile(wrong,4,locomotion::standard).error==locomotion::GraphError::Reference);
    Pose rifle{};
    rifle.right=true;
    assert(!active(told(7,rifle)));
    rifle.holds=true;
    assert(active(told(7,rifle)) && !active(told(7,withoutClips(rifle))));
    rig::Gaze gaze;
    gaze.follow(3.13f,0);
    gaze.dt=.016f;
    gaze.follow(-3.13f,0);
    assert(gaze.yaw>1.39f);
    gaze.dt=.016f;
    gaze.follow(-2.f,-.6f);
    assert(gaze.yaw>1.3f && gaze.pitch>-.065f);
    // GameServer::updateRules temporarily restores the previous tick,
    // GameClient can also replay several acknowledged inputs.
    Motion steady{},replay{};
    Shown one{},two{};
    for(int tick=0;tick<240;++tick) {
        const double now=tick/30.;
        Pose p=tick<90?wall(true):tick<130?Pose{}:wall(false);
        steady.advance(one,p,tick>45,now);
        replay.advance(two,p,tick>45,now);
        if(tick>10) {
            replay.advance(two,Pose{},false,(tick-1)/30.);
            replay.advance(two,Pose{},false,(tick-7)/30.);
            replay.advance(two,p,tick>45,now);
        }
        assert(replay.stamp==steady.stamp && one.wall.at==two.wall.at && one.wall.speed==two.wall.speed);
        assert(one.knees.at==two.knees.at && one.arms.at==two.arms.at && replay.action==steady.action);
    }
    Motion filter{};
    Shown shown{};
    filter.advance(shown,wall(true),false,0.);
    filter.followGround(0,0);
    filter.advance(shown,wall(true),false,.016);
    filter.followGround(.28f,-.2f);
    assert(filter.floor[0].at>0 && filter.floor[0].at<.04f && filter.floor[1].at<0);
    const float h=filter.floor[0].at;
    filter.followGround(.28f,-.2f);
    assert(filter.floor[0].at==h);
    rig::Lead lead;
    assert(lead.left(.45f,.31f,.30f) && lead.left(.46f,.30f,.31f));
    lead.left(1,0,0);
    assert(!lead.left(.94f,.30f,.31f));
    std::puts("cover graph OK: first sample, interruption, rise, side, level reset, ground, feet, wire");
}
