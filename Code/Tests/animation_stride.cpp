// [CHOSEN, not recovered] #9 and #11. No BF2 runtime or game files.
#include "../BF2/Geom/StrideBlend.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <limits>
using namespace locomotion::stride;
using dice::hfe::Mat4;

int main() {
    const Speeds speeds{1.5f,3.9f,6.3f};
    Mix m{};
    assert(!select({1,1,7},3,0,1,m));
    assert(select(speeds,2,0,-1,m) && m.axis==1);
    assert(select(speeds,2,.707f,.707f,m) && m.strength>.99f);
    assert(select(speeds,2.7f,0,1,m) && m.first==0 && std::fabs(m.t-.5f)<.00001f);
    assert(select(speeds,5.1f,0,1,m) && m.first==1 && std::fabs(m.t-.5f)<.00001f);
    assert(select(speeds,3,1,0,m) && m.axis==2 && !m.first);
    assert(select(speeds,3,-1,0,m) && m.axis==3 && !m.first);
    assert(!select(speeds,3,std::numeric_limits<float>::quiet_NaN(),1,m));
    for (int hz : {30,60,144,165}) {
        Clock clock{};
        float previous=0;
        int wraps=0;
        for (int i=0;i<3*hz;++i) {
            const float ref=wrap(.93f+1.6f*i/hz+(i>=hz?.49f:0.f));
            const float phase=clock.advance(&clock,1+i,ref,1.6f,1.f/hz);
            assert(phase>=0 && phase<1);
            if (i) {
                float delta=wrap(phase-previous);
                assert(delta>0 && delta<2.4f/hz);
                if (phase<previous) ++wraps;
            }
            previous=phase;
        }
        assert(wraps>=4 && wraps<=6);
        assert(clock.advance(&clock,3*hz+2,.25f,1.6f,1.f/hz)==.25f);
        const float turn=clock.advance(&clock,3*hz+3,.7f,1.6f,1.f/hz);
        assert(turn>.25f && turn<.25f+2.4f/hz);
        std::printf("stride %d Hz: %d wraps, no reversal across a 49%% native phase reset OK\n",hz,wraps);
    }
    Mat4 rig[13]{};
    for (int i=0;i<13;++i) {
        auto& a=rig[i].m;
        a[0]=a[5]=a[10]=a[15]=1;
        a[12]=i==0 ? 0.f : i<6 ? -.16f : .16f;
        a[13]=1.f-.2f*(i>5?i-5:i);
    }
    Packet p{};
    p.strength=.8f;
    for (int i=0;i<10;++i)
        p.axis[i][0]=p.axis[i][4]=p.axis[i][8]=1;
    p.axis[0][4]=p.axis[0][8]=std::cos(.16f);
    p.axis[0][5]=std::sin(.16f);
    p.axis[0][7]=-p.axis[0][5];
    Mat4 ref[13]; std::memcpy(ref,rig,sizeof(rig));
    float displacement=0;
    assert(apply(rig,p,displacement) && displacement>.02f && displacement<.13f);
    assert(!std::memcmp(ref,rig,sizeof(Mat4)));
    assert(!std::memcmp(ref+6,rig+6,7*sizeof(Mat4)));
    for (int i=2;i<=5;++i) {
        float dy=rig[i].m[13]-rig[i-1].m[13], dz=rig[i].m[14]-rig[i-1].m[14];
        assert(std::fabs(dy*dy+dz*dz-.04f)<1.e-5f);
    }
    Mailbox box;
    box.publish(ref,17,p);
    Packet got{};
    assert(!box.read(rig,17,got) && !box.read(ref,18,got));
    assert(box.read(ref,17,got) && got.axis[0][5]==p.axis[0][5]);
    p.axis[9][0]=std::numeric_limits<float>::quiet_NaN();
    assert(!apply(ref,p,displacement) && ref[4].m[14]==0);
    std::puts("walk/run/sprint midpoints, sides, fixed lengths, rejected pose, publication OK");
}
