// [CHOSEN, not recovered] Ryan1490/OpenBF2#12
#include "../BF2/Geom/GroundPose.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace dice::hfe;
using namespace ground;
int main()
{
    // Soldier origin one metre above the sole. Test away from the level
    // origin and rotated 90 degrees, as in the industrial yard capture.
    Mat4 world{};
    world.m[2]=-1; world.m[5]=1; world.m[8]=1;
    put(world,{410,39,-720});
    const V w=worldPoint(world,{.2f,-.9f,.3f});
    assert(std::fabs(w.x-410.3f)<.001f && std::fabs(w.z+720.2f)<.001f);
    const Contact onStep=localContact(world,38.16f,{.342f,.94f,0});
    assert(std::fabs(onStep.height-.16f)<.001f && std::fabs(onStep.z-.342f)<.001f);
    assert(std::fabs(localContact(world,38,{0,1,0}).height)<.0001f);
    assert(supportWeight(-.9f,-.65f,true)==1 && supportWeight(-.65f,-.9f,true)==0);
    assert(supportWeight(-.65f,-.9f,false)==1);
    Mat4 rig[13]{}, saved[13];
    for (auto& m : rig) m.m[0]=m.m[5]=m.m[10]=m.m[15]=1;
    for (int i : {1,6}) {
        put(rig[i], {0,.9f,0}); put(rig[i+1], {0,.5f,.1f});
        put(rig[i+2], {0,.4f,.075f}); put(rig[i+3], {0,.1f,0});
        put(rig[i+4], {0,.05f,.12f});
    }
    std::memcpy(saved,rig,sizeof(rig));
    Contact flat{0,0,1,0}, step{.16f,0,1,0}, slope{.04f,0,.94f,.342f};
    assert(!solve(rig,1,flat));
    assert(!solve(rig,1,{.6f,0,1,0}) && !solve(rig,1,{0,1,0,0}));
    assert(!solve(rig,1,step,{},1.4f));
    assert(!std::memcmp(saved,rig,sizeof(rig)));
    const Contact below{-.125f,0,1,0}, above{.125f,0,1,0}, miss{};
    assert(selectSupport(below,flat,above).height==0);
    assert(selectSupport(below,miss,above).y==0);
    assert(selectSupport(above,below,below).height==below.height);
    assert(selectSupport(above,above,below).height==above.height);
    assert(selectSupport(miss,flat,miss).y==1);
    Mat4 adjusted[13];
    std::memcpy(adjusted,rig,sizeof(rig));
    float drop=0;
    assert(place(adjusted,below,flat,drop)==3);
    assert(drop>.09f && drop<=.12f);
    assert(std::fabs(pos(adjusted[4]).y+.025f)<.001f);
    assert(std::fabs(pos(adjusted[9]).y-.1f)<.001f);
    assert(pos(adjusted[0]).y<0 && pos(adjusted[12]).y>pos(adjusted[0]).y);
    std::memcpy(adjusted,rig,sizeof(rig));
    const Contact tread=selectSupport({-.063f,0,1,0},{-.064f,0,1,0},{.061f,0,1,0});
    assert(place(adjusted,tread,flat,drop)==3);
    assert(std::fabs(pos(adjusted[4]).y-.036f)<.001f);
    std::puts("three samples: lower tread selected, foot error < 1mm on synthetic rig");
    assert(solve(rig,1,step));
    assert(std::fabs(pos(rig[4]).y-.26f)<.0001f);
    for (int i=1;i<=4;++i)
        assert(std::fabs(length(sub(pos(rig[i]),pos(rig[i+1])))-
                         length(sub(pos(saved[i]),pos(saved[i+1]))))<.0001f);
    assert(!std::memcmp(saved+6,rig+6,7*sizeof(Mat4)));
    assert(solve(rig,6,slope) && rig[9].m[6]>.3f);
    assert(!solve(rig,6,{NAN,0,1,0}));
    std::puts("floor step slope rigid-lengths opposite-leg void invalid OK");
    const V toeAxis{0,0,1};
    const auto ramp=sole({-.013f,0,.98f,-.196f},{.007f,0,.98f,-.196f},
                         {.028f,0,.98f,-.196f},toeAxis);
    assert(std::fabs(ramp.height)<.001f && ramp.z<-.19f);
    assert(sole(below,below,flat,toeAxis).height==below.height);
    assert(sole(flat,miss,above,toeAxis).y==0);
    // Dalian: the lower ankle needs more than 12 cm of pelvis travel.
    std::memcpy(adjusted,saved,sizeof(saved));
    const Contact deep{-.166f,0,1,0};
    assert(place(adjusted,deep,above,drop)==3);
    assert(drop>.12f && drop<=.16f && std::fabs(pos(adjusted[4]).y+.066f)<.002f);
    assert(std::fabs(pos(adjusted[9]).y-.225f)<.002f);
    for (int hz : {30,60,144,165}) {
        PlantState plant{};
        Mat4 root{};
        root.m[0]=root.m[5]=root.m[10]=root.m[15]=1;
        put(root,{141,8,90});
        for (int j=1;j<=5;++j) {
            saved[j].m[12]=-.19f;
            saved[j+5].m[12]=.19f;
        }
        const Contact steps[2]={{-.04f,0,1,0},{.084f,0,1,0}};
        int swings=0;
        float error=0;
        for (int i=0;i<=hz*2;++i) {
            const float angle=1.5f*i/hz;
            root.m[0]=root.m[10]=std::cos(angle);
            root.m[8]=std::sin(angle); root.m[2]=-root.m[8];
            std::memcpy(adjusted,saved,sizeof(saved));
            const auto prior=plant;
            plant.apply(adjusted,root,steps,false,1.+double(i)/hz,drop);
            if (plant.swing>=0 && plant.swing!=prior.swing) ++swings;
            for (int k=0;k<2;++k) if (plant.locked[k] && prior.locked[k]) {
                const auto actual=worldPoint(root,pos(adjusted[4+5*k]));
                const float d=length(sub(actual,prior.anchor[k]));
                if (d>error) error=d;
            }
        }
        std::fprintf(stderr,"pivot %d Hz steps=%d max planted drift %.5f m\n",hz,swings,error);
        assert(swings>=3 && error<.002f);
        const Contact gap[2]={steps[0],miss};
        for (int j=0;j<20;++j) {
            std::memcpy(adjusted,saved,sizeof(saved));
            plant.apply(adjusted,root,steps,false,3.01+.02*j,drop);
        }
        std::memcpy(adjusted,saved,sizeof(saved));
        plant.apply(adjusted,root,gap,false,3.41,drop);
        assert(plant.locked[1]);
        std::memcpy(adjusted,saved,sizeof(saved));
        plant.apply(adjusted,root,gap,false,3.49,drop);
        assert(!plant.locked[1]);
        assert(plant.locked[0] && length(sub(worldPoint(root,pos(adjusted[4])),plant.anchor[0]))<.002f);
        // The released correction must decay rather than disappear on
        // the first frame after the 65 ms tolerance.
        const float remaining=pos(adjusted[9]).y-pos(saved[9]).y;
        assert(remaining>0 && remaining<.02f);
        for (int j=1;j<=10;++j) {
            std::memcpy(adjusted,saved,sizeof(saved));
            plant.apply(adjusted,root,gap,false,3.49+.01*j,drop);
        }
        assert(std::fabs(pos(adjusted[9]).y-pos(saved[9]).y)<.002f);
        std::memcpy(adjusted,saved,sizeof(saved));
        plant.apply(adjusted,root,steps,true,3.60,drop);
        assert(!plant.locked[0] && !plant.locked[1]);
        const Contact absent[2]{};
        std::memcpy(adjusted,saved,sizeof(saved));
        assert(!plant.apply(adjusted,root,absent,false,4.,drop));

        PlantState deck{};
        const V origin={141,8,90};
        const Support vehicle={73,origin,0};
        float tracking=0;
        for (int j=0;j<=hz*2;++j) {
            const float a=.5f*j/hz;
            const V shift={.55f*j/hz,.03f*j/hz,.12f*j/hz};
            const Support frame={vehicle.id,add(origin,shift),a};
            const Support deckFrames[2]={frame,frame};
            if (j>0) {
                assert(deck.carried(frame.origin,deckFrames,5.+double(j)/hz));
                assert(!deck.carried(add(frame.origin,{.15f,0,0}),deckFrames,5.+double(j)/hz));
            }
            root.m[0]=root.m[10]=std::cos(a);
            root.m[8]=std::sin(a); root.m[2]=-root.m[8];
            put(root,frame.origin);
            std::memcpy(adjusted,saved,sizeof(saved));
            deck.apply(adjusted,root,steps,false,5.+double(j)/hz,drop,deckFrames);
            if (j>hz/2) for (int i=0;i<2;++i) {
                assert(deck.locked[i] && deck.swing<0);
                const V expected=add(pos(saved[4+5*i]),{0,steps[i].height,0});
                const float deviation=length(sub(pos(adjusted[4+5*i]),expected));
                if (deviation>tracking) tracking=deviation;
            }
        }
        assert(tracking<.002f);
        std::fprintf(stderr,"vehicle %d Hz translated and rotated, max error %.5f m\n",hz,tracking);
        // A despawn or replacement must not move the boots across the map.
        const Support other[2]={{74,{-91,1,8},1.7f},{}};
        std::memcpy(adjusted,saved,sizeof(saved));
        deck.apply(adjusted,root,steps,false,7.02,drop,other);
        assert(length(sub(pos(adjusted[4]),pos(saved[4])))<.05f);
    }
}
