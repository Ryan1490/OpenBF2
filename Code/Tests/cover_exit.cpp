// [CHOSEN, not recovered] Ryan1490/OpenBF2#22. Exit from cover.
#include "../BF2/Game/Objects/Game/CoverExit.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace dice::hfe::coverpose;
static void checkLegs() {
    using namespace rig;
    Body pose{};
    for (auto& axis : pose.r) axis=kStraight;
    for (int first : {LeftThigh,RightThigh}) {
        const float side=first==LeftThigh?-.16f:.16f;
        pose.p[first]={side,0,0};
        pose.p[first+1]={side,-.36f,.15f};
        pose.p[first+2]={side,-.42f,.15f};
        pose.p[first+3]={side,-.78f,0};
        pose.p[first+4]={side,-.83f,.15f};
    }
    ExitFeet feet{};
    feet.apply(pose,1.,1.f,0.f,.42f);
    const V3 start=pose.p[LeftFoot];
    reach(pose,LeftThigh,LeftFoot,start+V3{0,.10f,.32f},kAhead,kKneeAxis);
    const Body raw=pose;
    feet.apply(pose,1.033,.45f,0.f,.42f);
    assert(length(pose.p[LeftFoot]-start)<length(raw.p[LeftFoot]-start));
    assert(length(pose.p[LeftFoot]-feet.foot[0].at)<.0001f);
    assert(length(pose.r[LeftFoot].z-raw.r[LeftFoot].z)<.0001f);
    for (int i=LeftThigh+1;i<=LeftFoot+1;++i)
        assert(std::fabs(length(pose.p[i]-pose.p[i-1])-length(raw.p[i]-raw.p[i-1]))<.0001f);
    for (int i=RightThigh;i<kBones;++i) assert(length(pose.p[i]-raw.p[i])==0.f);
    Body replay=raw;
    feet.apply(replay,1.033,.45f,0.f,.42f);
    assert(length(replay.p[LeftFoot]-pose.p[LeftFoot])<.00001f);
    feet.apply(replay,1.066,0,0,0);
    assert(!feet.foot[0].changed);
}

int main() {
    checkLegs();
    for (int hz : {20,30,60,90,144,240}) {
        ExitFoot f{};
        const rig::V3 a={0,-.8f,0},b={.03f,-.79f,.35f};
        const float dt=1.f/hz;
        assert(rig::length(f.next(a,0,1)-a)==0);
        const auto first=f.next(b,dt,1);
        assert(first.z>0 && first.z<b.z && first.y>=a.y);
        assert(rig::length(b-first)<=.201f);
        const auto steady=f.next(a,0,1);
        assert(rig::length(steady-first)==0);
        for (int i=0;i<hz/3;++i) f.next(b,dt,1);
        assert(rig::length(f.at-b)<.0002f);
        const auto interrupt=f.next(a,dt,1);
        assert(interrupt.z>0 && interrupt.z<b.z);
        assert(rig::length(f.next(a,dt,0)-a)==0);
        for (int i=1;i<=hz;++i) {
            rig::V3 step={.03f,-.8f,i*dt};
            if (i==1) f=ExitFoot{};
            assert(rig::length(f.next(step,dt,1)-step)<.00001f);
        }
    }
    ExitFeet feet{};
    assert(feet.begin(1.,.8f,.3f,1.f));
    assert(!feet.begin(1.,0,0,0));
    assert(!feet.begin(.96,0,0,0));
    assert(feet.begin(1.033,.3f,.0f,1.f));
    assert(feet.strength>.5f);
    assert(feet.begin(1.066,.0f,.0f,0.f) && feet.strength==0);
    assert(feet.begin(4.,.1f,.2f,1.f) && feet.dt==0);
    std::puts("cover exit OK: 20..240 Hz, step, swing, reversal, replay, gap, handoff");
}
