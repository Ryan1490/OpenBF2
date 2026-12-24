// [CHOSEN, not recovered] Ryan1490/OpenBF2#19.
#include "../BF2/Geom/UnifiedArms.h"
#include "../BF2/Animation/BoneAnimation/RadioPose.h"
#include <cassert>
#include <cstdio>
#include <limits>
using namespace dice::hfe;
using namespace unified;
struct Bone { int m_parentIndex=-1,m_nameId=-1; };
int main() {
    Bone a[70],b[80];
    for (int i=0;i<80;i++) b[i].m_parentIndex=parent(i);
    for (int i=2;i<28;i++) {
        a[i].m_parentIndex=armParent(i);
        a[i+26].m_parentIndex=i==2?1:armParent(i)+26;
    }
    a[7].m_nameId=b[20].m_nameId=2; a[33].m_nameId=b[35].m_nameId=3;
    assert(matches(a,70,b,80) && !matches(a,69,b,80) && !matches(a,70,b,79));
    a[23].m_parentIndex=2; assert(!matches(a,70,b,80));
    Mat4 rig[80]{},arms[70],native[70],body[80];
    for (int i=0;i<80;++i) {
        axes(rig[i],{0,0,0,1});
        rig[i].m[13]=i*.05f; rig[i].m[15]=1;
    }
    std::memcpy(arms,rig,sizeof(arms));
    // Opposite wrist rolls in the two bind poses, with the same
    // anatomical left hand. Keep each knuckle spacing in the receiver.
    rig[24].m[12]=-.025f; rig[21].m[12]=.025f;
    rig[24].m[13]=rig[21].m[13]=1.10f;
    arms[12].m[12]=.024f; arms[16].m[12]=-.024f;
    arms[12].m[13]=arms[16].m[13]=.45f;
    Mat4 palmFrame{};
    assert(palm(arms,7,12,16,palmFrame));
    assert(!palm(arms,7,12,12,palmFrame));
    Mat4 digit=arms[12];
    assert(!alignSegment(digit,{0,1,0},{1,0,0}));
    assert(alignDirections(digit,{0,1,0},{1,0,0}));
    assert(length(sub(axisOf(digit,4),V{1,0,0}))<1.e-6f);
    Layer l{}; l.mask=geom::body::Support; l.weight=1;
    for (int i=14;i<=29;i++) assert(l.add(i,i==15?Q{0,0,.6f,.8f}:Q{0,0,0,1}));
    SupportPose s{};
    for (int hz:{30,60,144,240}) {
        dice::anim::radio::Gesture g{};
        g.start(6,0,1.3f,.2f,.25f);
        for (int tick=0;tick<2*hz;++tick) {
            bool active=g.advance(1.f/hz,false);
            std::memcpy(native,arms,sizeof(arms));
            for (int i=2;i<28;i++) native[i].m[14]=tick*.001f;
            Mat4 original[70]; std::memcpy(original,native,sizeof(native));
            l.weight=g.weight;
            assert(s.solve(native,arms,rig,l)==active);
            std::memcpy(body,rig,sizeof(rig));
            assert(join(body,native,arms,active?&s:nullptr));
            assert(!std::memcmp(original,native,sizeof(native)));
            assert(!std::memcmp(body,rig,14*sizeof(Mat4)));
            assert(length(sub(pos(body[35]),pos(native[33])))<1.e-6f);
            if (!active) {
                assert(length(sub(pos(body[20]),pos(native[7])))<1.e-6f);
                continue;
            }
            // Row vectors: a positive z quaternion sends +Y toward +X.
            // Four .05 m segments, sin(angle)=2*.6*.8, cos(angle)=.28.
            if (g.weight==1) {
                assert(std::fabs(body[20].m[12]-.192f)<1.e-5f);
                assert(std::fabs(body[20].m[13]-.206f)<1.e-5f);
                V along=sub(pos(s.bones[10]),pos(s.bones[14]));
                assert(std::fabs(along.x+.048f*.28f)<1.e-5f);
                assert(std::fabs(along.y-.048f*.96f)<1.e-5f);
            }
            for (int i=3;i<28;++i) {
                const int p=armParent(i);
                assert(std::fabs(length(sub(pos(s.bones[i-2]),pos(s.bones[p-2])))-
                                  length(sub(pos(native[i]),pos(native[p]))))<1.e-5f);
            }
        }
        assert(!g.code);
    }
    l.weight=1; l.mask=Head; assert(!s.solve(arms,arms,rig,l));
    l.mask=geom::body::Support; l.count=6; assert(!s.solve(arms,arms,rig,l));
    l.count=16; l.tracks[4].id=20; assert(!s.solve(arms,arms,rig,l));
    l.tracks[4].id=18; arms[5].m[0]=std::numeric_limits<float>::quiet_NaN();
    assert(!s.solve(arms,arms,rig,l) && !join(body,arms,arms,nullptr));
    std::puts("Unified arms: topology, live grip, 30/60/144/240 Hz, mask and invalid data OK");
}
