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
    auto predicted=feet;
    assert(predicted.begin(1.033,.45f,0.f,.42f));
    const V3 target=predicted.foot[0].next(raw.p[LeftFoot],predicted.dt,predicted.strength,predicted.release);
    feet.apply(pose,1.033,.45f,0.f,.42f);
    assert(length(pose.p[LeftFoot]-start)<length(raw.p[LeftFoot]-start));
    assert(length(pose.p[LeftFoot]-target)<.0001f);
    assert(length(pose.r[LeftFoot].z-raw.r[LeftFoot].z)<.0001f);
    for (int i=LeftThigh+1;i<=LeftFoot+1;++i)
        assert(std::fabs(length(pose.p[i]-pose.p[i-1])-length(raw.p[i]-raw.p[i-1]))<.0001f);
    for (int i=RightThigh;i<kBones;++i) assert(length(pose.p[i]-raw.p[i])==0.f);
    Body replay=raw;
    feet.apply(replay,1.033,.45f,0.f,.42f);
    assert(length(replay.p[LeftFoot]-pose.p[LeftFoot])<.00001f);
    feet.apply(replay,1.066,0,0,0);
    assert(feet.follows(1.066));
    for (int i=1;i<=9;++i) {
        replay=raw;
        feet.apply(replay,1.066+i/30.,0,0,0);
    }
    assert(!feet.foot[0].changed && !feet.follows(1.366));
    assert(length(replay.p[LeftFoot]-raw.p[LeftFoot])<.00001f);
}

// Two successive direction changes near the very end of a wall exit.
// Ankle positions in metres, sampled at 30 Hz before the leg solve.
static void checkRelease() {
    const rig::V3 path[]={
        {-.16102f,-.82437f,.11245f},{.06696f,-.80127f,-.43221f},
        {.06020f,-.76558f,-.60046f},{.05705f,-.76745f,-.61774f},
        {.05563f,-.79850f,-.59786f},{.07652f,-.95716f,-.03592f},
        {.07757f,-.89829f,.26729f}
    };
    const float weight[]={.01484f,.01084f,.00790f,.00574f,.00417f,.00302f,.00218f};
    ExitFeet feet{};
    rig::V3 previous=path[0];
    float largest=0;
    for (int i=0;i<16;++i) {
        const float wall=i<7?weight[i]:0.f;
        assert(feet.begin(1.+i/30.,wall,0,0));
        const auto next=feet.foot[0].next(path[i<7?i:6],feet.dt,feet.strength,feet.release);
        const float step=rig::length(next-previous);
        largest=step>largest?step:largest;
        previous=next;
    }
    std::printf("double reversal: largest step %.2f cm\n",largest*100.f);
    assert(largest<.21f);
    assert(rig::length(previous-path[6])<.0001f);
}

// A planted foot with a fast change of the knee plane on wall release.
static bool checkPivot(int hz) {
    using namespace rig;
    Body source{};
    for (auto& axis:source.r) axis=kStraight;
    source.p[LeftThigh]={0,0,0};
    source.p[LeftThigh+1]={0,-.27f,.32f};
    source.p[LeftThigh+2]={0,-.33f,.32f};
    source.p[LeftFoot]={0,-.60f,0};
    source.p[LeftFoot+1]={0,-.65f,.14f};
    ExitFeet feet{};
    feet.apply(source,1.,.34f,0,.1f);
    Body target=source;
    turn(target,LeftThigh,about(kUp,2.25f));
    face(target,LeftFoot,kStraight);
    auto last=source.p[LeftThigh+1];
    float largest=0;
    for (int i=1;i<=hz/2;++i) {
        const double now=1.+double(i)/hz;
        const float wall=i==1?.24f:i==2?.18f:0;
        Body pose=target;
        feet.apply(pose,now,wall,0,0);
        const float step=length(pose.p[LeftThigh+1]-last);
        if (step>largest) largest=step;
        last=pose.p[LeftThigh+1];
        Body again=target;
        feet.apply(again,now,wall,0,0);
        for (int j=LeftThigh;j<=LeftFoot+1;++j) {
            assert(length(pose.p[j]-again.p[j])<.00001f);
            assert(length(pose.r[j].x-again.r[j].x)<.00001f);
            if (j>=LeftFoot) assert(length(pose.p[j]-target.p[j])<.00001f);
            if (j>LeftThigh)
                assert(std::fabs(length(pose.p[j]-pose.p[j-1])-length(source.p[j]-source.p[j-1]))<.00001f);
        }
    }
    std::printf("Planted knee %d Hz: peak %.2f cm\n",hz,100*largest);
    return largest<.21f && length(last-target.p[LeftThigh+1])<.00001f && !feet.follows(1.5);
}

int main() {
    for(int hz : {20,30,60,90,144,240}) if (!checkPivot(hz)) return 8;
    checkRelease();
    checkLegs();
    for (int hz : {20,30,60,90,144,240}) {
        ExitFeet release{};
        const rig::V3 home={.1f,-.79f,-.33f},turned={.1f,-.79f,.26f};
        assert(release.begin(1.,.006f,0,0));
        release.foot[0].next(home,0,0);
        auto last=home;
        for (int i=1;i<=hz/2;++i) {
            const double now=1.+double(i)/hz;
            assert(release.begin(now,0,0,0));
            const auto pose=release.foot[0].next(turned,release.dt,release.strength,release.release);
            assert(pose.z>=last.z && pose.z<=turned.z);
            assert(rig::length(pose-last)<.21f);
            if (!release.follows(now)) assert(rig::length(pose-turned)<.00001f);
            last=pose;
        }
        assert(!release.follows(1.5));
        assert(release.foot[0].next(home+rig::V3{2,0,0},1.f/hz,1,1).x>2.f);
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
    assert(feet.begin(1.066,.0f,.0f,0.f) && feet.strength>.99f);
    assert(feet.follows(1.1));
    assert(!feet.follows(1.4));
    assert(feet.begin(4.,.1f,.2f,1.f) && feet.dt==0);
    std::puts("cover exit OK: 20..240 Hz, step, swing, reversal, replay, gap, handoff");
}
