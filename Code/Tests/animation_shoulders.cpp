// [CHOSEN, not recovered] Ryan1490/OpenBF2#19. No assets.
#include "../BF2/Geom/ShoulderPose.h"
#include "../BF2/Game/Objects/Game/FirstPersonShoulders.h"
#include <cassert>
#include <cstdio>
#include <limits>
using namespace dice::hfe;
using namespace shoulders1p;
namespace profile=dice::hfe::world::shoulders;

struct Joint { int m_parentIndex=-1,m_nameId=-1; };
static void policy() {
    int a=0,b=0;
    profile::Profiles p;
    assert(profile::amount(p.get(&a),true,true)==.5f);
    assert(profile::amount(-1,true,false)==0 && !profile::amount(100,false,true));
    p.set(&a,100); p.set(&b,25); p.set(nullptr,67);
    assert(profile::amount(p.get(&a),true,true)==1);
    p.set(&a,101); assert(!p.get(&a));
    p.set(&a,-1);
    assert(p.get(&a)==-1 && p.get(&b)==25 && p.entries.size()==1);
    p.set(&b,-1); assert(p.entries.empty());
    Joint a1[70],b3[80];
    for (int i=2;i<=7;++i) {
        a1[i].m_parentIndex=i-1;
        a1[i+26].m_parentIndex=i==2?1:i+25;
    }
    for (int i=14;i<=20;++i) b3[i].m_parentIndex=i-1;
    for (int i=30;i<=35;++i) b3[i].m_parentIndex=i==30?13:i-1;
    a1[7].m_nameId=b3[20].m_nameId=35;
    a1[33].m_nameId=b3[35].m_nameId=22;
    assert(compatible(a1,70,b3,80));
    assert(!compatible(a1,69,b3,80) && !compatible(a1,70,b3,81));
    a1[5].m_parentIndex=1; assert(!compatible(a1,70,b3,80));
    a1[5].m_parentIndex=4; b3[20].m_nameId=22;
    assert(!compatible(a1,70,b3,80));
}
static void reset(Mat4* m) {
    for (int i=0;i<80;++i) {
        for(auto& x:m[i].m) x=0;
        m[i].m[0]=m[i].m[5]=m[i].m[10]=m[i].m[15]=1;
        m[i].m[13]=.1f*i;
    }
}
int main() {
    policy();
    Mat4 base[80],body[80],arms[80],rest[80],copy[80];
    reset(base); reset(arms);
    put(arms[3],{-.15f,1,0}); put(arms[29],{.15f,1,0});
    std::memcpy(rest,arms,sizeof rest);
    Follow f{};
    int actor=0,cam=0;
    std::memcpy(body,base,sizeof body);
    assert(f.apply(body,rest,arms,&actor,&cam,1,.01f,false));
    assert(!std::memcmp(body,base,sizeof body));
    put(arms[29],{-.15f,1.3f,0});
    std::memcpy(copy,arms,sizeof copy);
    for (int hz:{30,60,144,240}) {
        for (int i=0;i<hz;++i) {
            std::memcpy(body,base,sizeof body);
            assert(f.apply(body,rest,arms,&actor,&cam,1,1.f/hz,i!=0));
            assert(length(f.swing)<=.208f);
        }
        assert(std::fabs(f.swing.z-.20791169f)<.00001f);
        assert(body[14].m[12]<-.02f && std::fabs(length(sub(pos(body[14]),pos(body[13])))-.1f)<.00001f);
        // All clearance terms must be identical to the hybrid pose.
        for (int k:{0,12,13}) assert(!std::memcmp(body[k].m+12,base[k].m+12,3*sizeof(float)));
        assert(body[13].m[1]>.2f);
        for (int i=0;i<80;++i) if(i<13 || i>72)
            assert(!std::memcmp(body+i,base+i,sizeof(Mat4)));
        assert(!std::memcmp(arms,copy,sizeof arms));
        assert(f.apply(body,rest,rest,&actor,&actor,1,.01f,true) && !length(f.swing));
        assert(!f.apply(body,rest,arms,&actor,&cam,1,.3f,true));
    }
    std::memcpy(body,base,sizeof body);
    assert(!f.apply(body,rest,arms,&actor,&cam,0,.01f,true));
    assert(!f.apply(body,nullptr,arms,&actor,&cam,1,.01f,true));
    arms[3].m[12]=std::numeric_limits<float>::quiet_NaN();
    assert(!f.apply(body,rest,arms,&actor,&cam,1,.01f,true));
    assert(!std::memcmp(body,base,sizeof body));
    std::puts("OK shoulders: rig, mod profile, 30/60/144/240 Hz, 12 deg, grip, reset, invalid data");
}
