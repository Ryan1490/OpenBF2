// [CHOSEN, not recovered] Ryan1490/OpenBF2#19.
#include "../BF2/Geom/UnifiedArms.h"
#include "../BF2/Animation/BoneAnimation/RadioPose.h"
#include "../BF2/Geom/FullBodyPose.h"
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
    for (int i=54;i<70;++i) a[i].m_parentIndex=1;
    assert(FullPose::compatibleWith(a,70,b,80));
    a[69].m_parentIndex=45;
    assert(!FullPose::compatibleWith(a,70,b,80));
    a[69].m_parentIndex=1;
    bool covered[120]{};
    for (int i=0;i<70;++i) covered[i]=true;
    int shared=0;
    for (int i=0;i<80;++i) {
        const int j=FullPose::bodySlot(i);
        assert(j>=0 && j<120);
        shared+=int(covered[j]);
        covered[j]=true;
    }
    assert(shared==30);
    for (int i=0;i<120;++i) {
        assert(covered[i]);
        int p=i,depth=0;
        while(p>=0 && p<120 && depth<=120) { p=FullPose::parentSlot(p); ++depth; }
        assert(depth<=120 && p==-1);
    }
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
            FullPose full{};
            Mat4 projected[80];
            std::memcpy(projected,rig,sizeof(rig));
            assert(full.compose(projected,native,arms,active?&s:nullptr));
            assert(!std::memcmp(projected,body,sizeof(body)));
            assert(!std::memcmp(full.bodySkin,body,sizeof(body)));
            for (int i=0;i<70;++i) {
                const auto& src=active && i>=2 && i<28?s.bones[i-2]:original[i];
                assert(!std::memcmp(&src,&full.joints[i],sizeof(Mat4)));
            }
            // A hidden weapon piece can be parked outside the character.
            // It is passed through, never used to solve the arm chain.
            native[69].m[12]=12.f;
            assert(full.compose(projected,native,arms,nullptr));
            assert(full.joints[69].m[12]==12.f);
            std::memcpy(projected,body,sizeof(body));
            native[69].m[12]=std::numeric_limits<float>::infinity();
            assert(!full.compose(projected,native,arms,nullptr));
            assert(!std::memcmp(projected,body,sizeof(body)));
            native[69]=original[69];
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
    // A low 3P signal must clear the lower edge in 1P. Swing the arm
    // around its shoulder, never translate the chain or extend the elbow.
    SupportPose signal{};
    for(int i=0;i<26;++i) {
        signal.bones[i]=rig[0];
        put(signal.bones[i],{-.13f,-.21f-.014f*i,.12f+.10f*i});
    }
    put(signal.bones[5],{0,-.25f,.54f});
    const auto start=signal;
    signal.frameInView(rig[0],0);
    assert(!std::memcmp(&start,&signal,sizeof(start)));
    signal.frameInView(rig[0],.5f);
    const V midway=pos(signal.bones[5]);
    signal=start;
    signal.frameInView(rig[0],1);
    const V lifted=pos(signal.bones[5]);
    assert(lifted.y>midway.y && midway.y>-.25f && lifted.y>-.18f);
    assert(lifted.x<midway.x && midway.x<0);
    assert(!std::memcmp(signal.bones,start.bones,sizeof(Mat4)));
    assert(length(sub(pos(signal.bones[1]),pos(start.bones[1])))<1.e-6f);
    for(int i=2;i<26;++i) {
        const int p=armParent(i+2)-2;
        assert(rigid(signal.bones[i]));
        assert(std::fabs(length(sub(pos(signal.bones[i]),pos(signal.bones[p])))-
                         length(sub(pos(start.bones[i]),pos(start.bones[p]))))<1.e-5f);
    }
    signal=start;
    put(signal.bones[5],{-.18f,-.06f,.55f});
    const auto high=signal;
    signal.frameInView(rig[0],1);
    assert(!std::memcmp(&high,&signal,sizeof(signal)));
    // A bad transform near the end of either chain must not leave the
    // other wrist detached in an otherwise usable hybrid pose.
    auto rejected=[&](const SupportPose* gesture) {
        Mat4 before[80]; std::memcpy(before,body,sizeof(body));
        assert(!join(body,native,arms,gesture));
        assert(!std::memcmp(body,before,sizeof(body)));
    };
    std::memcpy(body,rig,sizeof(body));
    SupportPose broken=start;
    broken.bones[16].m[12]=std::numeric_limits<float>::quiet_NaN();
    rejected(&broken);
    body[44].m[0]=0;
    rejected(nullptr);
    body[44]=rig[44];
    body[71].m[13]=7.95f;
    native[32].m[13]+=1.f;
    rejected(nullptr);
    std::memcpy(body,rig,sizeof(body));
    std::memcpy(native,arms,sizeof(native));
    assert(join(body,native,arms,nullptr));
    // Scaffolding: low, folded, central and far-left radio poses. The
    // shoulder, lengths and wrist roll must survive the view correction.
    for(V hand:{V{-.06f,-.35f,.29f},V{.01f,-.13f,.04f},V{0,-.02f,.42f},
                V{-.33f,-.32f,.37f},V{-.04f,-.30f,.55f}}) {
        signal=start;
        put(signal.bones[1],{-.15f,-.23f,.10f});
        put(signal.bones[3],{-.25f,-.36f,.25f});
        put(signal.bones[5],hand);
        const auto initial=signal;
        signal.frameInView(rig[0],1);
        const V p=pos(signal.bones[5]);
        assert(p.z>.19f && p.x<-.22f*p.z && p.x>-.62f*p.z);
        assert(p.y>-.36f*p.z && p.y<.14f*p.z);
        assert(length(sub(pos(signal.bones[1]),pos(initial.bones[1])))<1.e-6f);
        for(int i=2;i<26;++i) {
            const int parentIndex=armParent(i+2)-2;
            assert(rigid(signal.bones[i]));
            assert(std::fabs(length(sub(pos(signal.bones[i]),pos(signal.bones[parentIndex])))-
                             length(sub(pos(initial.bones[i]),pos(initial.bones[parentIndex]))))<1.e-5f);
        }
        assert(length(sub(axisOf(signal.bones[5],4),axisOf(initial.bones[5],4)))<1.e-5f);
    }
    signal=start;
    // Scaffolding: a folded sign with the palm facing the player, and
    // an extended finger reaching towards the sight from an off-axis wrist.
    for(bool folded:{true,false}) {
        signal=start;
        put(signal.bones[1],{-.15f,-.21f,.14f});
        put(signal.bones[3],folded?V{-.17f,-.37f,.29f}:V{-.13f,-.34f,.33f});
        const V wrist=folded?V{.025f,-.34f,.25f}:V{-.05f,-.42f,.525f};
        const V knuckle=folded?V{.085f,.023f,-.059f}:V{.028f,.087f,.055f};
        const V tip=folded?V{.198f,.042f,-.098f}:V{.122f,.123f,.113f};
        put(signal.bones[5],wrist);
        put(signal.bones[10],add(wrist,knuckle));
        put(signal.bones[13],add(wrist,tip));
        const auto original=signal;
        V previous=wrist;
        for(int i=0;i<=120;++i) {
            signal=original;
            signal.frameInView(rig[0],i/120.f);
            const V now=pos(signal.bones[5]);
            assert(length(sub(now,previous))<.006f);
            assert(length(sub(sub(pos(signal.bones[10]),now),knuckle))<1.e-5f);
            assert(length(sub(sub(pos(signal.bones[13]),now),tip))<1.e-5f);
            previous=now;
        }
        for(int i:{10,13}) {
            const V p=pos(signal.bones[i]);
            assert(p.z>.21f && p.x<-.12f*p.z);
        }
    }
    signal=start;
    put(signal.bones[3],pos(signal.bones[1]));
    const auto collapsed=signal;
    signal.frameInView(rig[0],1);
    assert(!std::memcmp(&collapsed,&signal,sizeof(signal)));
    Mat4 behind=rig[0]; behind.m[14]=1;
    signal=start;
    signal.frameInView(behind,1);
    assert(!std::memcmp(&start,&signal,sizeof(start)));
    l.weight=1; l.mask=Head; assert(!s.solve(arms,arms,rig,l));
    l.mask=geom::body::Support; l.count=6; assert(!s.solve(arms,arms,rig,l));
    l.count=16; l.tracks[4].id=20; assert(!s.solve(arms,arms,rig,l));
    l.tracks[4].id=18; arms[5].m[0]=std::numeric_limits<float>::quiet_NaN();
    assert(!s.solve(arms,arms,rig,l) && !join(body,arms,arms,nullptr));
    std::puts("Unified arms: topology, live grip, 30/60/144/240 Hz, mask and invalid data OK");
}
