// [CHOSEN, not recovered] Ryan1490/OpenBF2#12. Tread selection and load transfer.
#include "../BF2/Geom/GroundPose.h"
#include <cassert>
#include <cstdio>
using namespace dice::hfe;
using namespace ground;

static void resetRig(Mat4* m) {
    for (int i=0;i<13;++i) {
        m[i]={};
        m[i].m[0]=m[i].m[5]=m[i].m[10]=m[i].m[15]=1;
    }
    for (int i:{1,6}) {
        const float side=i==1 ? -.18f : .18f;
        put(m[i],{side,.9f,0}); put(m[i+1],{side,.5f,.1f});
        put(m[i+2],{side,.4f,.075f}); put(m[i+3],{side,.1f,0});
        put(m[i+4],{side,.05f,.12f});
    }
}
int main() {
    const Contact flat{0,0,1,0}, up{.15f,0,1,0}, down{-.12f,0,1,0};
    assert(needsAnkle(flat,{},{}));
    assert(needsAnkle({}, {},down));
    assert(needsAnkle(flat,{},up));
    assert(needsAnkle(flat,up,up));
    assert(!needsAnkle(flat,flat,flat) && !needsAnkle({}, {}, {}));
    assert(!needsAnkle(flat,{},flat));
    assert(confirmsAnkle(down,down) && !confirmsAnkle(down,flat));
    assert(!confirmsAnkle({}, {}) && !confirmsAnkle(flat,{}));
    assert(!confirmsAnkle(flat,{.01f,0,.8f,.6f}));
    assert(anticipation(flat,up)>.04f && anticipation(flat,up)<=.075f);
    assert(!anticipation(up,flat) && !anticipation(flat,{}) &&
           !anticipation(flat,{.1f,0,.8f,.6f}));
    assert(walkingTarget(flat,.075f,1).height==0);
    assert(walkingTarget(flat,.075f,.5f).height>.05f);
    assert(!usable(walkingTarget({},.075f,.5f)));
    assert(stepCurve(0)==0 && stepCurve(1)==1 && stepCurve(.02f)<.001f);
    for (int hz:{30,60,144,165}) {
        const float dt=1.f/hz;
        // After a pivot, a disappearing step releases in height even
        // when there is still horizontal travel to unwind.
        FootCorrection diagonal{};
        diagonal.offset={.075f,.084f,.028f};
        V shift{};
        Contact miss{};
        float twist=0;
        diagonal.update(miss,shift,twist,.08f,.85f,false,false,false,std::exp(-37.f*.08f));
        assert(miss.height>0 && miss.height<.02f);
        Predictor predictor{};
        V next{};
        assert(!predictor.advance({},dt,next));
        assert(!predictor.advance({},dt,next));
        assert(predictor.advance({dt,0,0},dt,next));
        assert(next.x>dt+.07f && next.x<=dt+.20f);
        assert(!predictor.advance({2,0,0},dt,next)); // teleport
        assert(!predictor.advance({2.1f,0,0},0,next));
        Tread tread{};
        assert(tread.filter(down,dt).height==down.height);
        assert(tread.filter(up,dt).height==down.height);
        assert(tread.filter(down,dt).height==down.height);
        for (int j=0;j<20;++j) tread.filter(up,dt);
        assert(tread.filter(up,dt).height==up.height);
        assert(!usable(tread.filter({},dt)));
        assert(tread.filter(down,dt).height==down.height);

        // Dalian hangar. Transient 8.1 mm discrepancy every fifth reading.
        Tread jitter{};
        jitter.filter(flat,dt);
        const Contact pulse{.0081f,0,1,0};
        for (int j=0;j<hz;++j) {
            if (jitter.filter(j%5==0?pulse:flat,dt).height!=0) {
                std::printf("isolated 8.1 mm impulse accepted at %d Hz\n",hz);
                return 1;
            }
        }
        for (int j=0;j<hz/5;++j) jitter.filter(pulse,dt);
        assert(jitter.current.height==pulse.height);
        assert(jitter.filter(flat,dt,false).height==0); // carrier
        assert(jitter.filter({.0081f,0,.98f,.199f},dt).height==pulse.height);

        PlantState plant{};
        Mat4 root{}, rig[13];
        root.m[5]=root.m[15]=1;
        // Keep both boots planted even when the contact measurement
        // differs from the display pose for one tick far from the origin.
        for (int initial=0;initial<5;++initial) {
            PlantState edge{};
            Mat4 body=root;
            body.m[0]=body.m[10]=1;
            body.m[12]=3820; body.m[13]=154.18051f; body.m[14]=-3770;
            for (int j=0;j<hz;++j) {
                resetRig(rig);
                const Contact sample=j%5==initial?pulse:flat;
                const Contact pair[2]={sample,sample};
                float lower=0;
                edge.apply(rig,body,pair,false,1.+double(j)/hz,lower);
                if (j>=hz/2 && (!edge.locked[0] || !edge.locked[1] ||
                    std::fabs(edge.anchor[0].y-body.m[13]-.1f)>.001f)) {
                    std::printf("pulse lock failed %d Hz offset=%d frame=%d\n",hz,initial,j);
                    return 1;
                }
            }
        }
        std::printf("pulse 8.1 mm %d Hz held both 5/5 phases\n",hz);
        // The same impulse appears on both boots next to the Humvee
        // even on a sloped surface, with a stationary display root.
        {
            PlantState bank{};
            Mat4 body=root;
            body.m[0]=body.m[10]=1;
            body.m[13]=153.44212f;
            for (int j=0;j<hz;++j) {
                resetRig(rig);
                const float jump=j%5==4?.0081f:0;
                const Contact pair[]={{.01261f+jump,.14f,.99015f,0},
                                      {-.00582f+jump,.14f,.99015f,0}};
                float lower=0;
                bank.apply(rig,body,pair,false,1.+double(j)/hz,lower);
                if (j>=hz/2) assert(bank.locked[0] && bank.locked[1]);
            }
        }
        // A stationary tread can have oscillating *local* heights when
        // the pawn moves vertically or probes arrive a tick later. The
        // other sole is over an edge.
        for (bool delayed : {false,true}) {
            PlantState edge{};
            Mat4 body=root;
            body.m[0]=body.m[10]=1;
            int fixed=0;
            for (int j=0;j<hz;++j) {
                resetRig(rig);
                const float surface=j%2?-.002f:.005f;
                body.m[13]=delayed?0.f:-surface;
                Contact one[2]={{surface,0,1,0},{}};
                float lower=0;
                edge.apply(rig,body,one,false,1.+double(j)/hz,lower);
                assert(!edge.locked[1]);
                if (edge.locked[0] && j>=hz/2) {
                    ++fixed;
                    assert(std::fabs(worldPoint(body,pos(rig[4])).y-.1f)<(delayed?.006f:.001f));
                }
            }
            std::printf("edge %d Hz async=%d held=%d/%d\n",hz,int(delayed),fixed,hz-hz/2);
            if (fixed!=hz-hz/2) return 1;
        }
        // Both soles on the inclined, parked Humvee. A rising platform
        // or a different carrier must take effect on the first reading.
        {
            PlantState roof{};
            Mat4 body=root;
            body.m[0]=body.m[10]=1;
            body.m[13]=154.82170f;
            Support frame[2]={{17,{5,154,5},0},{17,{5,154,5},0}};
            const Contact rest[2]={{-.01225f,.4146f,.91f,0},{-.13607f,.4146f,.91f,0}};
            const Contact high[2]={{-.00404f,.4146f,.91f,0},{-.12786f,.4146f,.91f,0}};
            float lower=0;
            for (int j=0;j<hz;++j) {
                resetRig(rig);
                roof.apply(rig,body,j%5==4 ? high : rest,false,1.+double(j)/hz,lower,frame);
                if (j>=hz/2) assert(roof.locked[0] && roof.locked[1]);
            }
            frame[0].origin.y+=.00821f;
            frame[1]=frame[0];
            resetRig(rig);
            roof.apply(rig,body,high,false,2.,lower,frame);
            assert(roof.tread[0].current.height==high[0].height);
            frame[1].id=18;
            resetRig(rig);
            roof.apply(rig,body,rest,false,2.+dt,lower,frame);
            assert(roof.tread[1].current.height==rest[1].height);
        }
        float peak=0,drop=0;
        int grounded=0;
        const Contact feet[2]={down,flat};
        const float look[2]={.055f,0};
        for (int j=0;j<3*hz;++j) {
            resetRig(rig);
            const float t=j*dt;
            const float a=t<.5f?0:t<1.6f?(t-.5f)*1.5f:1.65f;
            root.m[0]=root.m[10]=std::cos(a);
            root.m[8]=std::sin(a); root.m[2]=-root.m[8];
            plant.apply(rig,root,feet,false,1.+double(j)/hz,drop,nullptr,look);
            const float side=std::fabs(pos(rig[0]).x);
            assert(side<.036f);
            if (side>peak) peak=side;
            if (plant.locked[0] || plant.locked[1]) ++grounded;
            for (int i:{1,6}) {
                assert(std::fabs(length(sub(pos(rig[i]),pos(rig[i+1])))-std::sqrt(.17f))<.0002f);
                assert(std::fabs(length(sub(pos(rig[i+1]),pos(rig[i+3])))-std::sqrt(.17f))<.0002f);
            }
        }
        assert(peak>.009f && std::fabs(pos(rig[0]).x)<.001f);
        assert(grounded>2*hz && plant.locked[0] && plant.locked[1]);
        // A temporary missing contact snapshot or a stance fade must not
        // drop the entire correction on a single render frame.
        const Contact missing[2]{};
        const V planted=pos(rig[4]);
        assert(plant.releasing(4.));
        assert(!plant.releasing(4.5));
        for (int j=0;j<hz/2;++j) {
            resetRig(rig);
            plant.apply(rig,root,missing,false,4.+double(j)/hz,drop);
            assert(!plant.locked[0] && !plant.locked[1]);
            if (!j) assert(length(sub(pos(rig[4]),planted)) < 1.15f/hz);
        }
        assert(!plant.releasing(4.5));
        assert(std::fabs(pos(rig[4]).y-.1f)<.0006f && drop<.0006f);
        // A tread beyond extension may not hold the opposite step forever.
        const Contact unreachable[2]={{-.239f,0,1,0},flat};
        plant={};
        bool stepped=false;
        for (int j=0;j<2*hz;++j) {
            resetRig(rig);
            const float a=j*dt;
            root.m[0]=root.m[10]=std::cos(a);
            root.m[8]=std::sin(a); root.m[2]=-root.m[8];
            plant.apply(rig,root,unreachable,false,1.+double(j)/hz,drop);
            if (plant.swing==1) stepped=true;
        }
        assert(stepped);
        std::printf("stairs %d Hz peak shift=%.2f mm held=%d/%d unreachable OK\n",
                    hz,peak*1000,grounded,3*hz);
    }
}
