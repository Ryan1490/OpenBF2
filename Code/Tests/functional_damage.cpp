// [CHOSEN, not recovered] Ryan1490/OpenBF2#4
#include "../BF2/Game/Objects/GameLogicComp/FunctionalDamage.h"
#include <cassert>
#include <cstdio>
using namespace dice::hfe::world::functional;
int main(){
    Profile p; Runtime r;
    auto& e=p.rules[Motor]; e.active=true;
    assert(!e.thresholds(.4f,.6f,0));
    assert(!e.thresholds(1,.5f,-1));
    assert(e.thresholds(.75f,.4f,.1f));
    r.advance(p,.5f,0,false);
    assert(r.stages[Motor]==1 && r.factor[Motor]>.65f && r.factor[Elevation]==1);
    p.margin=.02f;
    r.advance(p,.08f,2,false);assert(r.factor[Motor]==0 && r.disabledTime==2);
    r.advance(p,.11f,1,false);assert(r.stages[Motor]==3);
    r.advance(p,.14f,1,false);assert(r.stages[Motor]==2 && !r.disabledTime);
    r.advance(p,1,1,false);assert(r.factor[Motor]==1);
    p.independent=true;e.sensitivity=2;
    r.advance(p,.5f,1,false);assert(r.hp[Motor]==0);
    r.advance(p,.6f,1,true);assert(r.hp[Motor]==0);
    r.advance(p,.9f,1,false);assert(r.hp[Motor]>.29f);
    p.automatic=true;p.delay=5;
    r.advance(p,.9f,3,false);assert(r.hp[Motor]>.35f);
    p.automatic=false;p.independent=false;e.cycle=60;e.cut=10;
    r.advance(p,.2f,1,false,3);
    assert(r.stages[Motor]==2 && r.factor[Motor]==0 && r.disabledTime==0);
    r.advance(p,.2f,1,false,15);
    assert(r.factor[Motor]>0 && r.disabledTime==0);
    std::puts("Functional damage OK: thresholds, interpolation, hysteresis, timeout, repair, independent health");
}
