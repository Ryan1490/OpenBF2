// [CHOSEN, not recovered] #9 and #11. Synthetic locomotion inputs only.
#include "../BF2/Geom/StrideDirection.h"
#include "../BF2/Geom/StrideBlend.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace locomotion::stride;
static const Speeds speeds{1.2f,3.8f,6.6f};

static Plan step(Clock& c,unsigned serial,float x,float z,float speed,float dt) {
    Mix m{};
    assert(select(speeds,speed,x,z,m));
    Plan p=plan(m,c,&c,serial,dt);
    assert(p.count && p.count<=4 && p.power>=0 && p.power<=1.00001f);
    unsigned bits=0;
    float total=0;
    for (unsigned j=0;j<p.count;++j) {
        const auto& s=p.samples[j];
        assert(s.axis<=3 && s.gait<=2 && s.weight>0 && s.weight<=1.00001f);
        if (s.gait==2) assert(s.axis==0 && speed>speeds.run);
        bits|=1u<<s.axis;
        total+=s.weight;
    }
    assert(std::fabs(total-1)<.00001f && (bits&3)!=3 && (bits&12)!=12);
    c.advance(&c,serial,.25f,1.8f,dt);
    return p;
}

static void checkSpace() {
    for (float speed:{1.2f,2.5f,3.8f,5.2f,7.f}) {
        for (int angle=-180;angle<=180;++angle) {
            Clock c{};
            const float a=angle*.01745329252f;
            const auto p=step(c,1,std::sin(a),std::cos(a),speed,.01f);
            assert(p.power>.999f);
            if (std::abs(angle)%90==45 && speed==2.5f) {
                assert(p.count==4);
                for (auto s:p.samples) assert(std::fabs(s.weight-.25f)<.00001f);
            }
            if (std::abs(angle)%90==0 && speed==3.8f) assert(p.count==1);
        }
    }
    assert(std::fabs(backPhase(.75f,.5f,.6f,.8f)-.125f)<1.e-5f);
    assert(std::fabs(backPhase(.75f,0,.4f,.8f)-.75f)<1.e-5f);
}

static void checkTurn(int hz) {
    Clock c{};
    const float dt=1.f/hz;
    float old=0;
    for (int i=0;i<2*hz;++i) {
        const float a=i*3.14159265f/hz;
        const auto p=step(c,i+1,std::sin(a),std::cos(a),2.5f,dt);
        if (i) {
            assert(wrap(c.phase-old)<2.5f*dt);
            assert(p.power>.92f);
        }
        old=c.phase;
    }
    Clock flip{};
    step(flip,1,1,0,3.8f,dt);
    float previous=1;
    for (int i=1;i<=hz;++i) {
        const auto p=step(flip,i+1,-1,0,3.8f,dt);
        assert(p.count==1 && p.samples[0].axis>=2);
        assert(flip.x<=previous && std::fabs(flip.z)<.0001f);
        assert(std::fabs(flip.x-(2*std::exp(-float(i)*dt/.04f)-1))<.00001f);
        if (i*dt>.2f) assert(p.power>.98f && flip.x<-.98f);
        previous=flip.x;
    }
    step(flip,hz+3,0,-1,2.5f,dt);
    assert(flip.age==0 && flip.z==-1 && flip.x==0);
    std::printf("360 degrees and abrupt reversal at %d Hz OK\n",hz);
}

static void checkClearance() {
    using namespace dice::hfe::ground;
    dice::hfe::Mat4 rig[13]{};
    for (auto& m:rig) m.m[0]=m.m[5]=m.m[10]=m.m[15]=1;
    for (int first:{1,6}) {
        const float side=first==1?-1.f:1.f;
        put(rig[first],{side*.1f,.91f,0});
        put(rig[first+1],{side*.08f,.50f,.14f});
        put(rig[first+2],{side*.05f,.28f,.07f});
        put(rig[first+3],{side*.012f,.1f,0});
        put(rig[first+4],{side*.012f,.04f,.16f});
    }
    const auto distance=[&](int a,int b){return length(sub(pos(rig[a]),pos(rig[b])));};
    const float thigh=distance(1,2),shin=distance(2,4),foot=distance(4,5);
    assert(!separate(rig,0));
    const float gain=separate(rig,.82f);
    assert(gain>.03f && gain<.1f && std::fabs(distance(4,9)-.024f-gain)<.00001f);
    assert(std::fabs(thigh-distance(1,2))<.00001f);
    assert(std::fabs(shin-distance(2,4))<.00001f);
    assert(std::fabs(foot-distance(4,5))<.00001f);
    // Hips yaw into a lateral step. A wide separation along the pelvis
    // can still put the boots across one another in soldier space.
    rig[1].m[14]=-.075f;
    rig[6].m[14]=.075f;
    rig[4].m[12]=.105f; rig[9].m[12]=-.105f;
    rig[4].m[14]=-.115f; rig[9].m[14]=.115f;
    const auto crossed=distance(2,4);
    assert(separate(rig,1)>.205f);
    assert(rig[9].m[12]>rig[4].m[12]);
    assert(std::fabs(crossed-distance(2,4))<.00001f);
    rig[1].m[14]=rig[6].m[14]=0;
    rig[4].m[12]=-.02f; rig[9].m[12]=.02f;
    rig[4].m[14]=0;
    rig[9].m[14]=.33f;
    assert(!separate(rig,.82f)); // A real step past the other boot is free.
    rig[9].m[14]=0;
    put(rig[7],pos(rig[6]));
    const V left=pos(rig[4]);
    assert(!separate(rig,.82f) && length(sub(left,pos(rig[4])))==0);
}

int main() {
    checkClearance();
    checkSpace();
    for (int hz:{30,60,144,165}) checkTurn(hz);
    std::puts("1805 headings/speeds, single-axis sprint, backward phase OK");
}
